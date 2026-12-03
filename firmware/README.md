# TT vent display

Okrugli display za Audi TT 8J u A3 8V difuzoru.
Plocica: Waveshare ESP32-S3-Touch-AMOLED-1.75, ESP-IDF v5.5, LVGL 9.4.

## Build (ESP-IDF terminal u VS Codeu)

    idf.py set-target esp32s3
    idf.py build
    idf.py -p COM3 flash monitor

## Boot slika

Ugradena je u firmware (`main/boot_logo.c`, izvor `assets/boot.png`).
Ako na SD kartici (FAT32) postoji `boot.png` (466x466), ona ima prednost.

Nova ugradena slika: zamijeni `assets/boot.png` i ponovno generiraj `main/boot_logo.c`
LVGL-ovom skriptom `LVGLImage.py --ofmt C --cf RGB565`.
