# Hardware variant A / Varianta A – 2.13.0-dev

**This firmware branch now expects the modified wiring below. Do NOT upload older firmware that drives GPIO32 as RESET after connecting DIO2 to GPIO32.** The previous main branch remains for the old wiring. Verify the labels on the actual classic ESP32-Touch-LCD-3.5, not the ESP32-S3 drawing. The J6 pin numbers below follow the Rev 1.1 electrical schematic; use the signal names if a drawing is mirrored.

| Module | Signal | J6 label | Schematic pin |
|---|---|---|---|
| RA-02 | RESET (pad 4) | E3 / EXIO3 | 15 |
| RA-02 | DIO2 (pad 7) | GPIO32 | 13 |
| RA-02 | DIO0 (pad 5) | GPIO2 | 6 |
| RA-02 | NSS, SCK, MOSI, MISO | GPIO33, 14, 26, 13 | unchanged |
| RA-02 / ATGM336H / QMC5883P | VCC | 3V3 | 31 or 32 |
| All modules | GND | GND | common |
| ATGM336H | TX | GPIO4 | 8 |
| QMC5883P | SDA | SDA / GPIO21 | 27 |
| QMC5883P | SCL | SCL / GPIO22 | 25 |

GPIO17 and RA-02 DIO1 remain disconnected. TCA9554 E3 resets the radio with an active-low pulse and high-impedance release; only its direction and output-latch bit are changed. Semtech specifies >100 us low and >5 ms after release; the firmware uses 2 ms and 6 ms. If E3 does not read back correctly the radio initialization fails safely. Ensure the RA-02 reset connection is not still connected to GPIO32.

## Cesky

1. Vypnete napajeni a zkontrolujte nove propojeni. GPIO32 je nyni pouze vstup DIO2, RESET je pouze na E3.
2. Nahrajte verzi 2.13.0-dev z teto vyvojove vetve: `pio run -e waveshare-esp32-release -t upload`. V monitoru 115200 baud hledejte `RADIO RESET E3 OK; DIO2 GPIO32 input`, `Receiver active`.
3. Otestujte APRS prijem, pak RS41, pak navrat do APRS.
4. V menu Kompas overte X/Y/Z QMC5883P na I2C 0x2C a kalibrujte vodorovne v hotove krabicce. Viz [navod](COMPASS_QMC5883P.md).
5. V menu RF teplomery stisknete SPUSTIT nebo OK. Radio se prepne na 433.920 MHz OOK a hardware RMT meri impulzy z GPIO32. Pri prijmu Nexus TH se objevi ID, kanal, teplota, vlhkost, baterie a stari. Poslednich 24 senzoru je uchovano v RAM. Kdyz neni prijem, vyzkousejte vysilani vlastniho teplomeru pobliz a poslete seriovy vypis OOK RMT. Hodnotu registru prahoveho sliceru lze experimentálně menit +/- (neni to dBm).
6. Pri odchodu z RF teplomeru nebo po ZASTAVIT se obnovi APRS. Prijem APRS, RS41 a OOK nemuze bezet soucasne.

## English

The OOK receiver uses RadioLib continuous receive mode, DIO2 DATA, disabled bit synchronization, peak OOK slicer and 1 us RMT timing. A separate task processes captures independently of screen drawing and restarts a stalled capture after 1.5 s. The classic ESP32 RMT has limited memory; strong continuous noise can cause missed bursts. RX diagnostics show RSSI, captures, pulse count, recovered timeouts and decoded frames. Slicer floor is the raw register value, not dBm. Nexus/Rubicson use repeat validation and Rubicson CRC discrimination; Prologue uses four repeats. Actual RF compatibility and sensitivity are unverified. POCSAG is not included yet.

The compass remains optional and uses the existing I2C bus, 3.3 V, address 0x2C. See [QMC5883P instructions](COMPASS_QMC5883P.md). The radio, display and shared I2C reset must be tested on physical hardware before treating this as a stable release.
