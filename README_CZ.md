# OK5TVR – LoRa APRS & Radiosonde Terminal

**Česky** | [English](README.md)

Multifunkční radioamatérský terminál pro klasickou desku Waveshare ESP32-Touch-LCD-3.5 (ESP32-D0WDR2-V3, nikoliv ESP32-S3), modul Ai-Thinker RA-02/SX1278 a GPS+BDS ATGM336H.

## Funkce hlavní větve

- LoRa APRS příjem a vysílání, tracker SmartBeaconing, APRS zprávy, DIGI a jednosměrná RF → APRS-IS iGate.
- Seznam přijatých stanic, APRS meteostanice, offline mapa, GPS navigace a záznam trasy.
- Experimentální příjem RS41 podle rdzTTGOsonde, ruční ladění, spektrální skener 400–406 MHz s kurzorem a ověřením vybrané frekvence.
- Vertikální dotykové rozhraní 320 × 480 a česká i anglická lokalizace, diagnostika a Web OTA.

Příjem radiosond je ve vývoji; RA-02 má deklarovaný rozsah 410–525 MHz a skutečnou citlivost pod 410 MHz nelze zaručit. LoRa APRS a příjem sond sdílejí jeden rádiový čip a nelze je provozovat současně. Podrobnosti viz [RDZ RS41](docs/RDZ_RS41.md).

## Hardware a zapojení

- Waveshare ESP32-Touch-LCD-3.5: 16 MB Flash, 2 MB PSRAM, ST7796, FT6336, microSD, AXP2101 a PCF85063.
- Ai-Thinker RA-02/SX1278, anténa 433 MHz.
- GPS+BDS ATGM336H, externí anténa GPS.

![Schéma zapojení a pinout](docs/images/wiring-cs.svg)

[Plná velikost](docs/images/wiring-cs.svg) | [Podrobný český návod](wiki/Hardware-and-Wiring-CZ.md) | [English hardware guide](wiki/Hardware-and-Wiring.md)

### RA-02

| RA-02 pin | Signál | Waveshare J6 | ESP32 GPIO |
|---:|---|---:|---|
| 12 | SCK | 7 | GPIO14 |
| 13 | MISO | 5 | GPIO13 |
| 14 | MOSI | 9 | GPIO26 |
| 15 | NSS / CS | 11 | GPIO33 |
| 4 | RESET | 13 | GPIO32 |
| 5 | DIO0 | 6 | GPIO2 |
| 3 | 3V3 | 31 nebo 32 | 3,3 V |
| 1, 2, 9, 16 | GND | 3, 4, 29 nebo 30 | GND |
| 6, 7, 8, 10, 11 | DIO1–DIO5 | nezapojeno | — |

### GPS ATGM336H

| ATGM336H | Waveshare J6 | ESP32 |
|---|---|---|
| TXD | pin 8 | GPIO4 (UART2 RX) |
| VCC | pin 31 nebo 32 | 3,3 V |
| GND | pin 3, 4, 29 nebo 30 | společná GND |
| RXD / PPS (je-li vyveden) | nezapojeno | — |

**Oba moduly jsou napájeny z 3,3 V.** Nepřipojujte 5 V k RA-02. Připojte společnou zem; vývody GPS identifikujte podle potisku nosného modulu. Před vysíláním připojte anténu, u RA-02 doplňte blokovací kondenzátory a podle potřeby pull-down 10 kΩ na GPIO2. I2S audio ponechte vypnuté.

## Instalace

Otevřete složku s `platformio.ini` v PlatformIO a použijte:

```powershell
pio run -e waveshare-esp32-release
pio run -e waveshare-esp32-release -t upload
pio device monitor -b 115200
```

Při přechodu ze staršího projektu pro ESP32-S3 odstraňte složku `.pio`. Při přechodu ze starého jednoslotového rozložení použijte nejprve kompletní USB upload, aby se nahrála také tabulka oddílů.

V Nastavení zadejte volací značku, výchozí polohu a zvolte jazyk. Evropský výchozí profil LoRa APRS: 433,775 MHz, BW 125 kHz, SF12, CR 4/5, výkon 17 dBm. Vysílejte pouze v souladu s oprávněním a místními pravidly.

## Dokumentace

[České zapojení](wiki/Hardware-and-Wiring-CZ.md) · [English user manual](wiki/Home.md) · [Historie změn](CHANGELOG.md)

73 de OK5TVR
