# TT Gauge — Bluetooth i WiFi protokol

## Bluetooth Low Energy

Naziv uređaja: `TT Gauge`
Usluga: `7a1f0001-5c3e-4b8a-9d2f-1e6b3c8a9000`

| Karakteristika | UUID | Svojstva | Sadržaj |
|---|---|---|---|
| LIVE | `7a1f0002-…` | read, notify | binarni paket (dolje), 10× u sekundi |
| CONFIG | `7a1f0003-…` | read, write | JSON `{"day":60,"night":15,"demo":true,"order":[0,1,2]}` |
| CMD | `7a1f0004-…` | write | tekst: `wifi:on`, `wifi:off`, `page:N`, `best:reset`, `reboot`, `time:<unix UTC>` (sat + RTC, app salje pri spajanju) |
| INFO | `7a1f0005-…` | read | JSON `{"fw":"1.0.12","name":"TT Gauge","pages":[…],"wifi":{"on":false,"ssid":"TTGauge-AB12","pass":"…","ip":"192.168.4.1"},"boot_custom":false}` |

Mobitel prvo traži MTU 247.

### LIVE paket (26 B, little endian)

| Pomak | Tip | Vrijednost |
|---|---|---|
| 0 | u16 | okretaji (rpm) |
| 2 | u16 | brzina × 10 (km/h) |
| 4 | i8 | stupanj prijenosa (0 = N) |
| 5 | u8 | ID trenutnog ekrana |
| 6 | i16 | voda × 10 (°C) |
| 8 | i16 | ulje × 10 (°C) |
| 10 | i16 | usis × 10 (°C) |
| 12 | u16 | tlak usisne grane × 10 (kPa) |
| 14 | u8 | opterećenje (%) |
| 15 | u8 | zaklopka (%) |
| 16 | u16 | lambda × 1000 |
| 18 | u16 | napon akumulatora (mV) |
| 20 | i16 | paljenje × 10 (°) |
| 22 | i16 | moment (Nm) |
| 24 | u8 | zastavice: bit0 demo, bit1 WiFi uključen |
| 25 | u8 | trenutna svjetlina (%) |

### ID-evi ekrana

0 Clock, 1 Engine, 2 Temps, 3 Intake, 4 Live data, 5 Fuel, 6 Knock, 7 0-100, 8 G-force

## WiFi (pristupna točka na zahtjev)

Nakon `wifi:on` ploča otvara mrežu iz INFO (`ssid`/`pass`), adresa `192.168.4.1`.

| Zahtjev | Opis |
|---|---|
| `GET /info` | `{"fw":"…","boot_custom":true}` |
| `POST /boot` | PNG 466×466 (do 1,5 MB), sprema se kao boot slika |
| `DELETE /boot` | vraća ugrađeni logo |
| `POST /ota` | firmware `.bin`; nakon uspjeha ploča se ponovno pokreće |

## Vlastiti ekrani (karakteristika SCREEN `7a1f0006-…`, read/write)

Pisanje (JSON, najviše 512 B):

- `{"op":"set","slot":0,"def":{…}}` — napravi ili zamijeni ekran u utoru 0–7 (ID ekrana = 16 + utor)
- `{"op":"del","slot":0}` — obriši ekran
- `{"op":"sel","slot":0}` — odaberi utor za čitanje

Čitanje vraća opis odabranog utora ili `{}`. INFO sadrži `"custom":[{"s":0,"t":"Naslov"}]`.

Opis ekrana:

```json
{"t":"BOOST","ic":16,"tp":"gauge","w":[
  {"s":"map","l":"KPA","mn":20,"mx":105,"wr":100,"d":0},
  {"s":"load","l":"LOAD","mn":0,"mx":100,"wr":0,"d":0},
  {"s":"thr","l":"THROTTLE","mn":0,"mx":100,"wr":0,"d":0}]}
```

- `tp` (predložak): `gauge` (luk + velika vrijednost + 2 podatka), `number` (velika vrijednost + 2), `quad` (4 podatka), `bars` (3 trake)
- `s` (izvor): rpm, speed, gear, water, oil, intake, map, vac, load, thr, pedal, ign, maf, batt, lambda, afr, stft, ltft, torque, power
- `l` natpis, `mn`/`mx` raspon, `wr` granica upozorenja (crveno; 0 = bez), `d` decimale
- `ic` ikona 0–18: car, temp, oil, water, bolt, speed, flag, trophy, air, battery, fire, chart, timer, target, fuel, eq, press, tune, waves


## Prijenos datoteka preko Bluetootha (XFER `7a1f0007-…`)

Bez WiFi-ja (WiFi treba ~45 kB interne RAM koje nema dok rade zaslon i Bluetooth).

1. CMD `xfer:fw:<bajtova>` (firmware) ili `xfer:boot:<bajtova>` (PNG boot slika)
2. Pisanja na XFER bez potvrde: `[pomak u32 LE][podaci]`, pomaci redom bez rupa
3. Povremeno citanje XFER: `{"st":"rx|ok|err|idle","off":N,"size":N,"err":"..."}`
4. CMD `xfer:end` - provjera; firmware se postavlja i zaslon se ponovno pokrece nakon 1,5 s
5. CMD `xfer:abort` prekida; CMD `boot:del` brise boot sliku

INFO sadrzi `"xfer":1` ako firmware ovo podrzava.

## LIVE prosirenje (bajtovi 26-69, firmware 1.0.x+)

| bajt | tip | podatak |
|---|---|---|
| 26 | u8 | papucica % |
| 27 | u8 | bit0 GPS modul, bit1 GPS fix, bit2 potez u tijeku |
| 28 / 30 | i16 x10 | STFT / LTFT % |
| 32 | u16 x10 | MAF g/s |
| 34 | i16 | katalizator C |
| 36-41 | i8 x10 | povuceno paljenje po cilindru |
| 42 / 44 | i16 x100 | bocni / uzduzni g |
| 46 / 48 | u16 x10 | GPS brzina km/h / smjer |
| 50 | u8 | sateliti |
| 52 / 56 | i32 x1e7 | sirina / duzina |
| 60 | i16 | visina m |
| 62 | u16 | snaga KS (procjena) |
| 64 | u32 | Ghost bodovi |
| 68 | u16 x1000 | ciljana lambda |

STATS `7a1f0008-…` (citanje): top pulls, 0-100 / 100-200 rekordi, Ghost (JSON).
