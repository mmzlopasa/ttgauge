// Cults3D "Audi 8V 52 mm" pod (s352mmptk.stl) prilagoden za Waveshare ESP32-S3-Touch-AMOLED-1.75 (-G)
// Original se NE mijenja izvana (dio koji ide u ventilaciju ostaje isti). Unutra:
//  - rukavac koji 53 mm otvor za mjerac suzi na zaslon 43.9 mm
//  - prednji okvir koji ispuni udubljenje 64 mm
//  - 3 elasticne kvacice: zaslon se gurne SPRIJEDA do paoka i SKLJOCNE
//  - utor za USB-C kabel (desno gledano sprijeda)
// Os poda je Y, prednja ploha y = 0, "gore" je +Z (ispupcenje na vrhu prstena).

disp_d    = 43.9;    // promjer zaslona (izmjereno)
disp_t    = 11.8;    // debljina zaslona s GPS-om (izmjereno)
clear     = 0.30;    // zracnost po radijusu
stop_y    = 20.2;    // dubina na kojoj su paoci (zaslon lezi na njima)
bore_d    = 53.0;    // originalni otvor za mjerac
recess_d  = 64.0;    // originalno prednje udubljenje
recess_y  = 9.0;     // dubina udubljenja
front_y   = stop_y - disp_t;        // prednja ploha zaslona (8.5 mm iza lica poda)

hook      = 0.65;    // koliko kvacica prelazi preko ruba stakla
tab_w     = 7.0;     // sirina kvacice
tab_t     = 1.4;     // debljina kvacice (savija se)
tab_gap   = 1.4;     // prostor iza kvacice za savijanje
slot      = 0.8;     // bocni prorezi
clip_ang  = [-90, 30, 150];         // gore + 2 dolje (lokalni kut, 0 = desno)
usb_w     = 12.5;    // utor za USB-C utikac
usb_ang   = 0;       // desno gledano sprijeda

$fn = 180;
e = 0.01;
id = disp_d + 2 * clear;

module original() {
    // postavi original: os u ishodiste, prednja ploha na y = 0
    translate([-2577.96, 1435.36, -36.95]) import("cults.stl", convexity = 10);
}

// sve nase u lokalnom sustavu s osi Z, pa se zakrene na os Y
module axisY() { rotate([-90, 0, 0]) children(); }

module insert() {
    difference() {
        union() {
            // rukavac u otvoru za mjerac
            translate([0, 0, recess_y - 0.6]) cylinder(d = bore_d + 0.4, h = stop_y - recess_y + 0.6);
            // prednji okvir u udubljenju
            translate([0, 0, 0]) cylinder(d = recess_d + 0.4, h = recess_y);
        }
        // provrt za zaslon + skos na licu
        translate([0, 0, -1]) cylinder(d = id, h = stop_y + 2);
        translate([0, 0, -e]) cylinder(d1 = id + 2.4, d2 = id, h = 1.2);
        // prostor iza kvacica i bocni prorezi (kvacica je pricvrscena naprijed, slobodna straga)
        for (a = clip_ang) rotate([0, 0, a]) {
            translate([id / 2 + tab_t, -tab_w / 2 - slot, 2]) cube([tab_gap, tab_w + 2 * slot, front_y - 2 + e]);
            for (s = [-1, 1]) translate([id / 2 - 1, s > 0 ? tab_w / 2 : -tab_w / 2 - slot, 2])
                cube([tab_t + 1 + e, slot, front_y - 2 + e]);
        }
    }
    // kuke: kosina sprijeda (zaslon ih razmakne), ravna ploha straga drzi staklo
    for (a = clip_ang) rotate([0, 0, a])
        translate([id / 2 + e, -tab_w / 2, 0])
            hull() {
                translate([0, 0, front_y - 3.2]) cube([0.01, tab_w, 0.01]);
                translate([-hook, 0, front_y - 0.9]) cube([hook, tab_w, 0.01]);
                translate([-hook, 0, front_y - 0.1]) cube([hook, tab_w, 0.01]);
                translate([0, 0, front_y - 0.1]) cube([0.01, tab_w, 0.01]);
            }
}

module usb_cut() {
    // radijalni utor kroz rukavac i stijenku, u visini plocice iza zaslona
    rotate([0, 0, usb_ang]) translate([id / 2 - 2, -usb_w / 2, front_y + 1.2]) cube([30, usb_w, stop_y - front_y - 1.2 + 0.3]);
}

PART = "all";   // "insert" / "usb" za izvoz dijelova (spaja ih make_pod.py), "all" za OpenSCAD 2023+
if (PART == "insert") axisY() insert();
else if (PART == "usb") axisY() usb_cut();
else difference() {
    union() {
        original();
        axisY() insert();
    }
    axisY() usb_cut();
}
