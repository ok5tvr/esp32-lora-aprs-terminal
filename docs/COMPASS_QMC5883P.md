# QMC5883P / Magneticky kompas

Hardware variant A: [updated RA-02 wiring and OOK receiver](HARDWARE_VARIANT_A.md). The QMC5883P connections remain unchanged.

[Module / modul](https://dratek.cz/arduino-platforma/230286-modul-kompasu-qmc5883p-3osy-magnetometr.html) · [QST datasheet Rev E](https://www.qstcorp.com/upload/pdf/202512/13-52-19%20QMC5883P%20Datasheet%20Rev.E.pdf)

Optional extension for the classic Waveshare ESP32-Touch-LCD-3.5 (not S3). The QMC5883P differs from QMC5883L. Use 3.3 V only.

| QMC5883P | J6 | ESP32 |
|---|---|---|
| VCC | 31 / 32 | 3V3 |
| GND | 29 / 30 | GND |
| SDA | 27 | GPIO21 |
| SCL (SLC) | 25 | GPIO22 |

## Cesky

Kompas je volitelny, adresa 0x2C a ID 0x80. Sdili existujici I2C s dotykem, RTC a AXP2101; nepoustejte do nej 5 V. GPS zapojeni se nemeni; RA-02 podle aktualni varianty A. Senzor umistete dal od reproduktoru, magnetu, oceli a proudovych vodicu. Dalsi silne pull-up rezistory nepouzdivejte bez kontroly stavajici sbernice.

1. V hlavnim menu otevrite Kompas. Po detekci uvidite X/Y/Z.
2. Polozte kompletni terminal displejem nahoru na nemagneticky vodorovny povrch. Stisknete KALIBROVAT, pomalu jej otocite alespon dvakrat o 360 stupnu a stisknete DOKONCIT. Minimalni pocet vzorku a rozpeti os se kontroluje; samotny pocet vzorku nezarucuje kvalitni kalibraci.
3. Na znamem smeru upravte Montaz (-/+ 5 stupnu). Pokud se kurz meni opacne, prepnete SMER. Overte smer N/E/S/W pri otaceni.
4. Nastavte mistni magnetickou deklinaci podle aktualniho modelu WMM (vychodni kladna, zapadni zaporna, krok 0.5 stupne). Vychozi hodnota 0 neni automaticka korekce pro CR. Stisknete ULOZIT.
5. Navigace k RS41 a APRS pouziva kalibrovany kompas, jinak GPS kurz za pohybu, jinak sever nahore. V navigaci sond lze OK vynutit sever nahore.

QMC5883P nema akcelerometr: naklon nelze kompenzovat ani spolehlive detekovat. Drzte terminal vodorovne. Korekce je 2D (offset a skalovani os X/Y), nikoli 3D elipsoid. Overte ruseni pri zapnutem displeji, nabijeni a vysilani. Mereni je pozastaveno pri LoRa TX a 300 ms po nem; silne odchylky horizontalniho pole jsou odmitnuty, ale ne vsechna magneticka ruseni lze poznat. Kalibrace a ulozene nastaveni preziji restart.

## English

The driver identifies address 0x2C / chip ID 0x80 and configures QST's axis-sign register 0x29, +/-8 G range, set/reset enabled and normal 50 Hz mode. It uses the existing Wire instance, without reinitializing or changing bus speed. Samples are polled at 10 Hz only on compass/RS41/APRS navigation screens; absent devices are retried every five seconds when needed. A fresh calibrated heading takes priority over GPS course or north-up. TX and the following 300 ms suppress samples.

Open Compass, place the assembled unit face-up on a level nonmagnetic surface, tap CALIBRATE and rotate slowly through two full turns. Tap FINISH. Verify all four cardinal directions; adjust mount correction in 5-degree steps and reverse heading sense if needed. Set local east-positive magnetic declination in 0.5-degree steps (default zero is not a location-specific correction), then SAVE. A versioned NVS record stores calibration and settings. Calibration is a planar min/max offset and axis-scale correction, not a 3D ellipsoid fit. Without an accelerometer there is no tilt compensation or reliable tilt detection. Keep the device level and check accuracy against known headings in its final enclosure. Invalid/unavailable readings fall back gracefully. Do not mount near speakers, steel, magnets, or high-current wires. The maintainer reported successful operation of 2.13.2-dev. Accuracy in every enclosure and the physical absent-sensor case are not independently validated.

## Optional device / Volitelný senzor

QMC5883P is optional: the terminal starts without it, and APRS, RS41, OOK and other services remain available. On relevant screens an absent device is retried every five seconds. Navigation uses valid calibrated MAG heading, otherwise GPS course while moving (enter at 4 km/h, exit below 2.5 km/h), otherwise north-up. A faulty device holding the shared I2C bus low is a separate electrical fault. DIO2 is optional for APRS/RS41-only use.

QMC5883P je volitelný: terminál startuje i bez něj, APRS, RS41, OOK a ostatní služby zůstávají dostupné. Na příslušných obrazovkách se chybějící senzor zkouší detekovat každých 5 sekund. Navigace používá platný kalibrovaný MAG kurz, jinak platný GPS kurz za pohybu (od 4 km/h, přepnutí zpět pod 2,5 km/h), jinak sever nahoře. Zkrat nebo blokování společné I²C vadným modulem je samostatná elektrická závada. DIO2 je volitelný při použití pouze APRS/RS41.
