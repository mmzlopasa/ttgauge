#!/usr/bin/env python3
"""
TT Gauge karta: iz OpenStreetMap podataka (Hrvatska) iscrtava pločice 256x256
u vlastitom tamnom "radar" stilu i pakira ih za zaslon.

Format pločice (.tt):
  'T','T', broj boja N (1 B), 0 (1 B), paleta N x RGB565 (LE), zatim RLE parovi
  (duljina 1..255, indeks boje) preko 256*256 piksela redom.
Paket (.pack): zapisi [u16 duljina putanje][putanja "z/x/y.tt"][u32 duljina][podaci].

Podaci © OpenStreetMap contributors (ODbL).
"""
import argparse
import io
import math
import multiprocessing as mp
import os
import struct
import sys
import time

import cairo
import numpy as np
import osmium
import pyogrio.raw
import shapely
from PIL import Image
from shapely.strtree import STRtree

TILE = 256
ZREF = 15
WORLD = TILE * (1 << ZREF)

# Hrvatska (malo šire zbog granice i otoka)
HR_BBOX = (13.30, 42.30, 19.50, 46.60)

# Gradovi s punom detaljnošću (z14-15): ime, lon, lat, polumjer km
CITIES = [
    ("Zagreb", 15.98, 45.81, 16),
    ("Split", 16.45, 43.52, 9),
    ("Rijeka", 14.42, 45.33, 8),
    ("Osijek", 18.69, 45.55, 7),
    ("Zadar", 15.24, 44.12, 7),
    ("Pula", 13.85, 44.87, 6),
    ("Varazdin", 16.34, 46.30, 5),
    ("Karlovac", 15.55, 45.49, 5),
    ("Sibenik", 15.90, 43.73, 5),
    ("Dubrovnik", 18.10, 42.65, 6),
    ("Slavonski Brod", 18.01, 45.16, 5),
    ("Samobor", 15.71, 45.80, 4),
    ("Velika Gorica", 16.07, 45.71, 4),
]

# Stil (vlastiti tamni radar)
C = {
    # siva podloga + bijele ceste (cist navigacijski izgled), voda tamna plavo-siva
    "sea": (0x26, 0x33, 0x40),
    "land": (0x3A, 0x3E, 0x41),
    "urban": (0x40, 0x44, 0x47),
    "green": (0x37, 0x3E, 0x3A),
    "water": (0x26, 0x33, 0x40),
    "minor": (0xC9, 0xCD, 0xD1),
    "tertiary": (0xDD, 0xE0, 0xE3),
    "secondary": (0xEA, 0xEC, 0xEE),
    "primary": (0xF3, 0xF4, 0xF5),
    "trunk": (0xFA, 0xFA, 0xFA),
    "motorway": (0xFF, 0xFF, 0xFF),
}

ROAD_CLASS = {
    "motorway": "motorway", "motorway_link": "motorway",
    "trunk": "trunk", "trunk_link": "trunk",
    "primary": "primary", "primary_link": "primary",
    "secondary": "secondary", "secondary_link": "secondary",
    "tertiary": "tertiary", "tertiary_link": "tertiary",
    "unclassified": "minor", "residential": "minor", "living_street": "minor",
}
ROAD_MINZ = {"motorway": 7, "trunk": 8, "primary": 9, "secondary": 10, "tertiary": 11, "minor": 12}
# širina linije u pikselima po razini (z: širina); između se interpolira
ROAD_W = {
    "motorway": {7: 1.4, 9: 2.0, 11: 3.0, 13: 5.5, 15: 11.0},
    "trunk": {8: 1.3, 11: 2.6, 13: 4.6, 15: 9.0},
    "primary": {9: 1.1, 11: 2.2, 13: 4.0, 15: 7.5},
    "secondary": {10: 1.0, 12: 2.0, 13: 3.2, 15: 6.0},
    "tertiary": {11: 0.9, 13: 2.4, 15: 5.0},
    "minor": {12: 0.8, 13: 1.4, 14: 2.4, 15: 4.0},
}
ROAD_ORDER = ["minor", "tertiary", "secondary", "primary", "trunk", "motorway"]


def width_for(cls, z):
    pts = sorted(ROAD_W[cls].items())
    if z <= pts[0][0]:
        return pts[0][1]
    if z >= pts[-1][0]:
        return pts[-1][1]
    for (z0, w0), (z1, w1) in zip(pts, pts[1:]):
        if z0 <= z <= z1:
            return w0 + (w1 - w0) * (z - z0) / (z1 - z0)
    return pts[-1][1]


def lonlat_to_ref(coords):
    """N x 2 (lon, lat) -> N x 2 piksela na razini ZREF."""
    lon = coords[:, 0]
    lat = np.clip(coords[:, 1], -85.0, 85.0)
    x = (lon + 180.0) / 360.0 * WORLD
    s = np.sin(np.radians(lat))
    y = (0.5 - np.log((1 + s) / (1 - s)) / (4 * math.pi)) * WORLD
    return np.column_stack([x, y])


def tile_range(bbox, z):
    lon0, lat0, lon1, lat1 = bbox
    n = 1 << z

    def tx(lon):
        return int((lon + 180.0) / 360.0 * n)

    def ty(lat):
        s = math.sin(math.radians(lat))
        return int((0.5 - math.log((1 + s) / (1 - s)) / (4 * math.pi)) * n)

    return tx(lon0), ty(lat1), tx(lon1), ty(lat0)


def city_bbox(lon, lat, km):
    dlat = km / 111.0
    dlon = km / (111.0 * math.cos(math.radians(lat)))
    return (lon - dlon, lat - dlat, lon + dlon, lat + dlat)


# ---------------------------------------------------------------- učitavanje

class Collector(osmium.SimpleHandler):
    def __init__(self):
        super().__init__()
        self.f = osmium.geom.WKBFactory()
        self.roads = {k: [] for k in ROAD_ORDER}
        self.rivers = []
        self.water = []
        self.green = []
        self.urban = []

    def way(self, w):
        hw = w.tags.get("highway")
        if hw in ROAD_CLASS:
            try:
                self.roads[ROAD_CLASS[hw]].append(self.f.create_linestring(w))
            except Exception:
                pass
            return
        ww = w.tags.get("waterway")
        if ww in ("river", "canal"):
            try:
                self.rivers.append(self.f.create_linestring(w))
            except Exception:
                pass

    def area(self, a):
        t = a.tags
        kind = None
        if t.get("natural") == "water" or t.get("waterway") == "riverbank" or t.get("landuse") in ("reservoir", "basin"):
            kind = self.water
        elif t.get("landuse") == "forest" or t.get("natural") == "wood" or t.get("leisure") in ("park", "nature_reserve"):
            kind = self.green
        elif t.get("landuse") in ("residential", "commercial", "industrial", "retail"):
            kind = self.urban
        if kind is None:
            return
        try:
            kind.append(self.f.create_multipolygon(a))
        except Exception:
            pass


def to_geoms(wkbs, simplify=0.0):
    if not wkbs:
        return np.array([], dtype=object)
    g = shapely.from_wkb(wkbs, on_invalid="ignore")
    g = g[~shapely.is_missing(g)]
    g = shapely.transform(g, lonlat_to_ref)
    if simplify > 0:
        g = shapely.simplify(g, simplify, preserve_topology=False)
    g = g[~shapely.is_empty(g)]
    return g


LAYERS = {}


def load(pbf, land_shp, bbox):
    t0 = time.time()
    h = Collector()
    h.apply_file(pbf, locations=True)
    print(f"OSM: ceste {sum(len(v) for v in h.roads.values())}, voda {len(h.water)}, "
          f"zelenilo {len(h.green)}, grad {len(h.urban)}, rijeke {len(h.rivers)} ({time.time()-t0:.0f}s)", flush=True)

    meta, fids, geom, fields = pyogrio.raw.read(land_shp, bbox=bbox, read_geometry=True)
    land = shapely.from_wkb(geom)
    land = shapely.clip_by_rect(land, *bbox)
    land = shapely.transform(land[~shapely.is_empty(land)], lonlat_to_ref)
    print(f"Kopno: {len(land)} poligona", flush=True)

    L = {"land": land,
         "urban": to_geoms(h.urban, 1.0),
         "green": to_geoms(h.green, 1.0),
         "water": to_geoms(h.water, 0.5),
         "rivers": to_geoms(h.rivers, 0.5)}
    for k in ROAD_ORDER:
        L["road_" + k] = to_geoms(h.roads[k], 0.25)
    # pojednostavljene verzije za manje razine (manje točaka = brže)
    L["land_lo"] = shapely.simplify(land, 24.0)
    L["green_lo"] = shapely.simplify(L["green"], 24.0)
    L["water_lo"] = shapely.simplify(L["water"], 16.0)
    for k in ("motorway", "trunk", "primary", "secondary"):
        L["road_lo_" + k] = shapely.simplify(L["road_" + k], 16.0)
    trees = {k: STRtree(v) for k, v in L.items() if len(v)}
    print(f"Učitano za {time.time()-t0:.0f}s", flush=True)
    return L, trees


# ---------------------------------------------------------------- crtanje

def path_geom(ctx, g):
    t = g.geom_type
    if t == "Polygon":
        for ring in [g.exterior, *g.interiors]:
            c = np.asarray(ring.coords)
            if len(c) < 3:
                continue
            ctx.move_to(*c[0])
            for p in c[1:]:
                ctx.line_to(*p)
            ctx.close_path()
    elif t in ("MultiPolygon", "GeometryCollection", "MultiLineString"):
        for part in g.geoms:
            path_geom(ctx, part)
    elif t == "LineString":
        c = np.asarray(g.coords)
        if len(c) < 2:
            return
        ctx.move_to(*c[0])
        for p in c[1:]:
            ctx.line_to(*p)


def render_tile(z, x, y):
    L, T = LAYERS["L"], LAYERS["T"]
    scale = 2.0 ** (z - ZREF)            # ref piksel -> piksel pločice
    size_ref = TILE / scale
    x0, y0 = x * size_ref, y * size_ref
    pad = 12 / scale
    box = shapely.box(x0 - pad, y0 - pad, x0 + size_ref + pad, y0 + size_ref + pad)

    surf = cairo.ImageSurface(cairo.FORMAT_RGB24, TILE, TILE)
    ctx = cairo.Context(surf)
    ctx.set_source_rgb(*[v / 255 for v in C["sea"]])
    ctx.paint()
    ctx.scale(scale, scale)
    ctx.translate(-x0, -y0)
    ctx.set_fill_rule(cairo.FILL_RULE_EVEN_ODD)

    lo = z <= 10

    def fill(layer, color):
        if layer not in T:
            return
        idx = T[layer].query(box)
        if len(idx) == 0:
            return
        ctx.set_source_rgb(*[v / 255 for v in color])
        for g in L[layer][idx]:
            path_geom(ctx, g)
            ctx.fill()

    def stroke(layer, color, w):
        if layer not in T:
            return
        idx = T[layer].query(box)
        if len(idx) == 0:
            return
        ctx.set_source_rgb(*[v / 255 for v in color])
        ctx.set_line_width(w / scale)
        ctx.set_line_cap(cairo.LINE_CAP_ROUND)
        ctx.set_line_join(cairo.LINE_JOIN_ROUND)
        for g in L[layer][idx]:
            path_geom(ctx, g)
        ctx.stroke()

    fill("land_lo" if lo else "land", C["land"])
    if z >= 11:
        fill("urban", C["urban"])
    if z >= 9:
        fill("green_lo" if lo else "green", C["green"])
    if z >= 8:
        fill("water_lo" if lo else "water", C["water"])
    if z >= 11:
        stroke("rivers", C["water"], 1.2 if z < 14 else 2.5)
    for cls in ROAD_ORDER:
        if z < ROAD_MINZ[cls]:
            continue
        layer = ("road_lo_" + cls) if (lo and cls in ("motorway", "trunk", "primary", "secondary")) else ("road_" + cls)
        stroke(layer, C[cls], width_for(cls, z))

    buf = np.ndarray((TILE, TILE, 4), dtype=np.uint8, buffer=surf.get_data())
    rgb = buf[:, :, [2, 1, 0]].copy()
    return rgb


def encode_tt(rgb):
    img = Image.fromarray(rgb, "RGB")
    q = img.quantize(colors=32, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    pal = q.getpalette()[: 3 * 32]
    idx = np.asarray(q, dtype=np.uint8).ravel()
    n = int(idx.max()) + 1
    out = bytearray(b"TT")
    out += bytes([n, 0])
    for i in range(n):
        r, g, b = pal[3 * i: 3 * i + 3]
        v = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        out += struct.pack("<H", v)
    # RLE
    change = np.flatnonzero(np.diff(idx)) + 1
    starts = np.concatenate([[0], change])
    ends = np.concatenate([change, [idx.size]])
    for s, e in zip(starts, ends):
        run = e - s
        c = idx[s]
        while run > 0:
            r = min(run, 255)
            out += bytes([r, c])
            run -= r
    return bytes(out)


def worker(args):
    part, tiles, outdir = args
    path = os.path.join(outdir, f"part{part}.bin")
    n = 0
    with open(path, "wb") as f:
        for (z, x, y) in tiles:
            data = encode_tt(render_tile(z, x, y))
            name = f"{z}/{x}/{y}.tt".encode()
            f.write(struct.pack("<H", len(name)) + name + struct.pack("<I", len(data)) + data)
            n += 1
    return path, n


def tiles_for(zooms, bboxes):
    seen = set()
    for z in zooms:
        for bb in bboxes:
            x0, y0, x1, y1 = tile_range(bb, z)
            for x in range(x0, x1 + 1):
                for y in range(y0, y1 + 1):
                    seen.add((z, x, y))
    return sorted(seen)


def build_pack(name, tiles, outdir, procs):
    t0 = time.time()
    chunks = [tiles[i::procs] for i in range(procs)]
    with mp.get_context("fork").Pool(procs) as pool:
        res = pool.map(worker, [(f"{name}_{i}", c, outdir) for i, c in enumerate(chunks)])
    out = os.path.join(outdir, f"ttmap-hr-{name}.pack")
    total = 0
    with open(out, "wb") as f:
        for p, n in res:
            with open(p, "rb") as src:
                f.write(src.read())
            os.remove(p)
            total += n
    size = os.path.getsize(out)
    print(f"{name}: {total} pločica, {size/1e6:.1f} MB, {time.time()-t0:.0f}s", flush=True)
    return out, total, size


PREVIEW_DIR = "out/preview"


def build_archive(packs, out_path):
    """Spaja .pack datoteke u JEDNU datoteku s indeksom (za SD karticu).
    Format: "TTMAP1\\0\\0", u32 broj plocica, indeks (16 B po plocici, sortiran po z,x,y):
      u8 z, u8 0, u16 x, u16 y, u16 0, u32 pomak (od pocetka podataka), u32 duljina
    pa podaci. Zaslon trazi plocicu binarnim pretrazivanjem indeksa."""
    index = []
    tmp = out_path + ".data"
    off = 0
    with open(tmp, "wb") as dst:
        for p in packs:
            with open(p, "rb") as f:
                while True:
                    h = f.read(2)
                    if len(h) < 2:
                        break
                    (nl,) = struct.unpack("<H", h)
                    name = f.read(nl).decode()
                    (dl,) = struct.unpack("<I", f.read(4))
                    data = f.read(dl)
                    z, x, y = name[:-3].split("/")
                    index.append((int(z), int(x), int(y), off, dl))
                    dst.write(data)
                    off += dl
    index.sort()
    with open(out_path, "wb") as f:
        f.write(b"TTMAP1\0\0" + struct.pack("<I", len(index)))
        for z, x, y, o, l in index:
            f.write(struct.pack("<BBHHHII", z, 0, x, y, 0, o, l))
        with open(tmp, "rb") as src:
            while True:
                b = src.read(1 << 20)
                if not b:
                    break
                f.write(b)
    os.remove(tmp)
    size = os.path.getsize(out_path)
    print(f"ARHIVA {os.path.basename(out_path)}: {len(index)} plocica, {size/1e6:.1f} MB", flush=True)
    return size


def preview(z, lon, lat, label):
    n = 1 << z
    x = int((lon + 180) / 360 * n)
    s = math.sin(math.radians(lat))
    y = int((0.5 - math.log((1 + s) / (1 - s)) / (4 * math.pi)) * n)
    rgb = render_tile(z, x, y)
    data = encode_tt(rgb)
    b = io.BytesIO()
    Image.fromarray(rgb).save(b, "PNG")
    import base64
    os.makedirs(PREVIEW_DIR, exist_ok=True)
    fn = os.path.join(PREVIEW_DIR, f"{label.replace(' ', '_')}_z{z}.png")
    with open(fn, "wb") as f:
        f.write(b.getvalue())
    print(f"pregled: {fn} (tt {len(data)} B)", flush=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pbf", required=True)
    ap.add_argument("--land", required=True)
    ap.add_argument("--out", default="out")
    ap.add_argument("--mode", default="full", choices=["full", "test"])
    ap.add_argument("--procs", type=int, default=os.cpu_count())
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)

    L, T = load(a.pbf, a.land, HR_BBOX)
    LAYERS["L"], LAYERS["T"] = L, T

    preview(13, 15.977, 45.813, "Zagreb centar")
    preview(15, 15.977, 45.813, "Zagreb centar")
    preview(11, 16.44, 43.51, "Split obala")
    preview(9, 15.6, 44.6, "Hrvatska")

    if a.mode == "test":
        tiles = tiles_for([12, 13, 14, 15], [city_bbox(15.98, 45.81, 3)])
        path, _, _ = build_pack("test", tiles, a.out, a.procs)
        size = build_archive([path], os.path.join(a.out, "ttmap-test.bin"))
        with open(os.path.join(PREVIEW_DIR, "stats.txt"), "w") as f:
            f.write(f"test Zagreb 3 km z12-15: {len(tiles)} plocica, {size} B\n")
        return

    manifest = []
    for name, zooms, bbs in [
        ("pregled", range(7, 13), [HR_BBOX]),
        ("ulice", [13], [HR_BBOX]),
        ("gradovi", [14, 15], [city_bbox(lo, la, km) for _, lo, la, km in CITIES]),
    ]:
        tiles = tiles_for(list(zooms), bbs)
        path, n, size = build_pack(name, tiles, a.out, a.procs)
        manifest.append(f"{os.path.basename(path)} {n} {size}")
    with open(os.path.join(a.out, "ttmap-hr.txt"), "w") as f:
        f.write("\n".join(manifest) + "\n")
    packs = [os.path.join(a.out, f"ttmap-hr-{n}.pack") for n in ("pregled", "ulice", "gradovi")]
    build_archive(packs, os.path.join(a.out, "ttmap-hr.bin"))
    for p in packs:
        os.remove(p)


if __name__ == "__main__":
    sys.exit(main())
