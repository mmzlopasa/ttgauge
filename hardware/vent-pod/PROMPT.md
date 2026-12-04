# Kuciste zaslona za A3 8V ventilaciju - upute za Claude Code

Kopiraj ovo u Claude Code na racunalu gdje su ti datoteke.

---

U mapi imam:
- `tt_vent_pod.scad` (iz repozitorija mmzlopasa/ttgauge, `hardware/vent-pod/`)
- moj kupljeni Cults3D model "Audi 8V A3/S3/RS3 52 mm for boost gauge on air vent" (STL)
- (po mogucnosti) Waveshare 3D model plocice: https://files.waveshare.com/wiki/ESP32-S3-Touch-AMOLED-1.75/ESP32-S3-Touch-AMOLED-1.75-3D.zip

Zadatak: napravi STL za 3D ispis u kojem Waveshare ESP32-S3-Touch-AMOLED-1.75 (-G, s GPS-om)
ulazi u Cults3D pod i **sklocne se** (bez vijaka i ljepila).

1. Instaliraj OpenSCAD (ili koristi Python s manifold3d/trimesh ako OpenSCAD nije moguc).
2. Iz Waveshare 3D modela izmjeri tocno: promjer plocice, debljinu ruba modula (staklo + PCB na obodu),
   ukupnu dubinu, polozaj i dimenzije pravokutnog jezicka s 8-pinskim konektorom, USB-C, IPEX konektora
   za GPS antenu i keramicke antene. Upisi mjere u parametre na vrhu `tt_vent_pod.scad`.
3. Otvori moj Cults3D STL, odredi njegovu prednju plohu i os, postavi `CULTS_STL`, `CULTS_FRONT_Z`
   i po potrebi poravnaj (translate/rotate) tako da je os poda na osi Z, a prednja ploha na z = 0.
4. `MODE = "cults"`: urezi dzep za plocicu (zracnost 0.2 mm po radijusu), vidljivi otvor,
   prolaz za jezicak, USB-C i kabel straga, 3 elasticne kvacice (hvataju rub modula straga).
   Kvacice postavi tako da ne padaju na jezicak ni na konektore.
5. Provjeri: zid nigdje tanji od 1.2 mm, model je "manifold" (bez rupa), ispis bez potpora
   ako je moguce (prednja ploha dolje na podlogu).
6. Izvezi:
   - `tt_pod_test.stl` (`MODE = "test"`, samo prednji prsten, za probu dosjeda)
   - `tt_pod_cults.stl` (finalni)
   - `tt_pod_standalone.stl` (`MODE = "pod"`, rezerva bez Cults modela)
7. Ispis: PETG ili ASA (u autu ljeti je vruce, PLA se deformira), 0.12-0.16 mm sloj,
   4 perimetra, 30 % ispune, prednja ploha na podlogu. Crni filament.

Moje mjere ventilacije (pomicna mjerka): 72.3 mm najsiri dio iza kromiranog ruba,
62.8 mm vanjski promjer crnog prstena lamela, 52.5 mm unutarnji otvor tog prstena.
