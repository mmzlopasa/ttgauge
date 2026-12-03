# TT Gauge

Okrugli zaslon za Audi TT 8J (3.2 V6, BUB) u A3 8V ventilaciji: Waveshare ESP32-S3-Touch-AMOLED-1.75.

- `firmware/` — program za zaslon (ESP-IDF 5.5.6)
- `android/` — aplikacija za mobitel (Bluetooth + WiFi)
- `docs/PROTOCOL.md` — kako mobitel i zaslon razgovaraju

## Preuzimanje

Sve se gradi automatski na GitHubu nakon svake promjene:

- **Aplikacija:** https://github.com/mmzlopasa/ttgauge/releases/latest/download/ttgauge.apk
- **Firmware:** aplikacija ga sama preuzima i šalje na zaslon (Sustav → Nadogradi zaslon)

## Prvo snimanje na pločicu (samo jednom, bez instaliranja programa)

1. Na računalu otvori Chrome ili Edge: https://espressif.github.io/esptool-js/
2. Spoji pločicu USB kabelom, klikni **Connect** i odaberi njen COM port.
3. Flash Address `0x0`, datoteka **ttgauge-full.bin** s https://github.com/mmzlopasa/ttgauge/releases/latest
4. Klikni **Program**. Nakon toga sve ide preko aplikacije.
