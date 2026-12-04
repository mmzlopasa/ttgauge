// TT Gauge - kuciste za Waveshare ESP32-S3-Touch-AMOLED-1.75 u otvoru A3 8V ventilacije
// Zaslon se gurne straga do prednjeg ruba i SKLJOCNE (3 elasticne kvacice), bez vijaka i ljepila.
//
// Dvije varijante:
//   MODE = "pod"   - samostalno kuciste koje ulazi u unutarnji otvor ventilacije (52.5 mm)
//   MODE = "cults" - uzima tvoj Cults3D STL (52 mm pod za 8V) i u njega ureze dzep za zaslon + kvacice
//   MODE = "test"  - samo prednji prsten 4 mm (brzi ispis za provjeru dosjeda, ~10 min)
//
// SVE mjere su parametri ispod. Prije pravog ispisa: isprintaj MODE="test" i provjeri dosjed.

MODE = "pod";
CULTS_STL = "Audi_8V_52mm_pod.stl";   // put do tvog Cults3D modela (za MODE = "cults")
CULTS_FRONT_Z = 0;                     // z prednje plohe Cults modela (ako nije na 0)

/* ---------- Plocica (Waveshare 1.75, mjeri pomicnom mjerkom i ispravi) ---------- */
board_d      = 43.9;    // izmjereno: zaslon je najsiri dio (plocica iza je manja)
board_depth  = 11.8;    // izmjereno: ukupna debljina s GPS modulom
rim_t        = 2.4;     // debljina samog zaslona na rubu (staklo + panel) - iza toga hvataju kvacice; IZMJERI
glass_d      = 43.9;    // izmjereno: promjer kruga zaslona (rub stakla)
view_d       = glass_d - 0.4;  // vidljivi otvor: rub kucista prekrije 0.2 mm ruba stakla
// pravokutni "jezicak" s 8-pinskim konektorom ispod kruga (vidi fotku plocice)
tab_w        = 0;       // nema jezicka (pinovi su na okrugloj plocici)
tab_out      = 0;
tab_z0       = 1.6;     // od koje dubine (od stakla) pocinje jezicak (PCB iza zaslona)
tab_t        = 4.0;     // debljina jezicka s konektorom

// USB-C konektor na rubu plocice (gledano sprijeda je DESNO, kut 0)
usb_angle    = 0;       // kut utora (0 = desno gledano sprijeda)
usb_w        = 12.5;    // sirina utora (utikac s kucistem kabela)
usb_z0       = 2.2;     // od koje dubine iza stakla pocinje utor (otvoren do kraja straga)

/* ---------- Ventilacija A3 8V (tvoje mjere) ---------- */
vent_inner_d = 52.5;    // unutarnji otvor crnog prstena
vent_ring_d  = 62.8;    // vanjski promjer crnog prstena lamela
vent_max_d   = 72.3;    // najsiri dio iza kromiranog ruba

/* ---------- Kuciste ---------- */
clear        = 0.20;    // zracnost plocica <-> kuciste (po radijusu)
wall         = 1.4;     // stijenka
lip_t        = 1.8;     // debljina prednjeg ruba
lip_d        = 56.0;    // prednji rub (nalijeze na crni prsten ventilacije)
press        = 0.10;    // dosjed u ventilaciju (minus po radijusu)
rib_n        = 8;       // rebra za trenje u ventilaciji
rib_h        = 0.35;
back_open_d  = 40.0;    // otvor straga za kabel/USB-C

/* ---------- Kvacice ---------- */
clip_n       = 3;
clip_w       = 7.0;
clip_len     = 8.0;     // duljina elasticnog dijela
clip_hook    = 0.7;     // koliko kvacica ulazi preko ruba plocice
clip_slot    = 0.8;     // prorez uz kvacicu (da se savija)
clip_start   = 60;      // kut prve kvacice (60/180/300 - dalje od USB-C na 0)

$fn = 160;
eps = 0.01;

bore_d  = board_d + 2 * clear;
body_d  = vent_inner_d - 2 * press;
body_len = lip_t + board_depth + 1.2;

module body() {
    // prednji rub
    difference() {
        cylinder(d = lip_d, h = lip_t);
        translate([0, 0, -eps]) cylinder(d1 = view_d, d2 = view_d + 1.2, h = lip_t + 2 * eps); // blagi skos
    }
    // cijev koja ulazi u ventilaciju
    difference() {
        union() {
            translate([0, 0, lip_t - eps]) cylinder(d = body_d, h = body_len - lip_t);
            for (i = [0 : rib_n - 1]) rotate([0, 0, i * 360 / rib_n + 11])
                translate([body_d / 2 - 0.2, -0.6, lip_t + 1]) cube([rib_h + 0.2, 1.2, body_len - lip_t - 2]);
        }
        translate([0, 0, lip_t]) cylinder(d = bore_d, h = body_len);
    }
}

module board_pocket() {
    // zaslon + plocica (ulazi straga)
    translate([0, 0, lip_t - 0.2]) cylinder(d = bore_d, h = board_depth + 5);
    if (tab_w > 0)
        translate([-tab_w / 2 - clear, -(board_d / 2 + tab_out + clear), lip_t + tab_z0 - clear])
            cube([tab_w + 2 * clear, tab_out + board_d / 2, tab_t + 2 * clear + 10]);
    // utor za USB-C kabel kroz stijenku, otvoren prema natrag
    rotate([0, 0, usb_angle]) translate([0, -usb_w / 2, lip_t + usb_z0]) cube([lip_d, usb_w, board_depth + 5]);
    // vidljivi otvor
    translate([0, 0, -1]) cylinder(d = view_d, h = lip_t + 2);
}

module clips() {
    // kvacice: savitljivi jezik u stijenci s kukom iza ruba stakla
    for (i = [0 : clip_n - 1]) rotate([0, 0, clip_start + i * 360 / clip_n]) {
        z_hook = lip_t + rim_t + 0.15;   // plocica ulazi STRAGA do prednjeg ruba, kvacice je drze straga
        translate([bore_d / 2 - clip_hook, -clip_w / 2, z_hook])
            hull() {
                cube([clip_hook + eps, clip_w, 0.01]);
                translate([clip_hook - 0.05, 0, 1.6]) cube([0.05 + eps, clip_w, 0.01]);
            }
    }
}

module clip_slots() {
    for (i = [0 : clip_n - 1]) rotate([0, 0, clip_start + i * 360 / clip_n]) {
        for (s = [-1, 1])
            translate([bore_d / 2 - 1, s * (clip_w / 2 + clip_slot / 2) - clip_slot / 2, lip_t + 0.6])
                cube([body_d / 2 - bore_d / 2 + 2, clip_slot, clip_len]);
    }
}

module pod() {
    difference() {
        union() {
            body();
        }
        board_pocket();
        clip_slots();
        // kvacice moraju ostati: pocket ih ne smije pojesti (dodaju se poslije)
    }
    clips();
}

module cults() {
    difference() {
        translate([0, 0, -CULTS_FRONT_Z]) import(CULTS_STL, convexity = 10);
        board_pocket();
        clip_slots();
        translate([0, 0, -1]) cylinder(d = view_d, h = 5);
    }
    clips();
}

module test_ring() {
    intersection() {
        pod();
        cylinder(d = 80, h = lip_t + 4);
    }
}

if (MODE == "pod") pod();
else if (MODE == "cults") cults();
else test_ring();
