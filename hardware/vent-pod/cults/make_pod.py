"""Spaja Cults3D pod (cults.stl) s umetkom za zaslon (insert.stl) i izrezuje utor za USB-C (usb.stl).
Koristi manifold3d (robusne booleove operacije nad mrezama)."""
import numpy as np, trimesh, manifold3d as mf

def to_mf(m):
    return mf.Manifold(mf.Mesh(vert_properties=np.asarray(m.vertices, dtype=np.float32),
                               tri_verts=np.asarray(m.faces, dtype=np.uint32)))

orig = trimesh.load('cults.stl')
orig.apply_translation([-2577.96, 1435.36, -36.95])   # os u ishodiste, lice na y = 0
ins = trimesh.load('insert.stl')
usb = trimesh.load('usb.stl')
res = (to_mf(orig) + to_mf(ins)) - to_mf(usb)
mesh = res.to_mesh()
out = trimesh.Trimesh(vertices=mesh.vert_properties[:, :3], faces=mesh.tri_verts)
out.export('tt_cults_display.stl')
print('watertight', out.is_watertight, 'volume cm3', round(out.volume / 1000, 2), 'extents', out.extents.round(2))
