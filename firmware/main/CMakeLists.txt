idf_component_register(
    SRCS "main.c" "rtc_pcf85063.c" "gps.c" "vdata.c" "bright.c" "disp.c" "settings.c" "theme.c" "ble.c" "wifi_srv.c" "xfer.c"
         "ui_boot.c" "ui_nav.c" "ui_common.c" "ui_custom.c"
         "ui_clock.c" "ui_gauge.c" "ui_temps.c" "ui_intake.c" "ui_edata.c"
         "ui_fuel.c" "ui_cyl.c" "ui_perf.c" "ui_gforce.c" "ui_ghost.c" "bot_img.c" "ui_gps.c" "obd.c" "power.c" "ui_outro.c" "ui_map.c" "pulls.c" "ui_dyno.c" "ui_toppulls.c" "ui_exhaust.c"
         "font_num_xl.c" "font_num_l.c" "font_num_m.c" "font_txt.c" "font_txt_b.c" "font_logo.c"
         "ui_intro.c"
    INCLUDE_DIRS ".")
