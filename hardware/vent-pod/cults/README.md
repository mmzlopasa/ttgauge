# Zaslon u Cults3D "Audi 8V 52 mm" pod

Kupljeni model (s352mmptk.stl) NIJE u repozitoriju (placeni model). Stavi ga ovdje kao `cults.stl`, pa:

    openscad -D 'PART="insert"' -o insert.stl tt_cults_display.scad
    openscad -D 'PART="usb"' -o usb.stl tt_cults_display.scad
    pip install manifold3d trimesh
    python3 make_pod.py      # -> tt_cults_display.stl

(OpenSCAD 2023+ moze i izravno: `openscad -o tt_cults_display.stl tt_cults_display.scad`.)

Mjere originala (izmjereno iz STL-a): lice y = 0, udubljenje 64 mm do 9 mm, otvor za mjerac 53 mm do 20.2 mm,
iza toga 3 paoka. Zaslon 43.9 x 11.8 mm lezi na paocima, lice zaslona 8.4 mm iza lica poda.
