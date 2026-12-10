# Hardware a zapojení

**Česky** | [English — Hardware and Wiring](Hardware-and-Wiring)

## Podporovaná deska

Firmware je určen pro klasickou desku Waveshare ESP32-Touch-LCD-3.5 s procesorem ESP32-D0WDR2-V3, 3,5" displejem ST7796 (320 × 480), kapacitním dotykem FT6336, 16 MB Flash, 2 MB PSRAM, microSD, obvodem AXP2101 a RTC PCF85063. **Nejedná se o variantu ESP32-S3.**

Externí moduly: Ai-Thinker RA-02 (SX1278, LoRa/FSK, anténa 433 MHz) a GPS+BDS přijímač ATGM336H. Volitelně QMC5883P. Všechny externí moduly jsou napájeny z **3,3 V**.

> [!IMPORTANT]
> **Od v2.13.2 je nutná varianta A.** Při vypnutém napájení přesuňte RESET RA-02 (pad 4) z GPIO32 na E3/EXIO3 (J6 podle schématu pin 15). Pro příjem OOK připojte DIO2 (pad 7) na GPIO32 (pin 13). RESET a DIO2 nikdy nespojujte. GPIO17 ponechte nezapojený. Po připojení DIO2 nesmí být spuštěn ani nahrán firmware před 2.13.0 s RESET na GPIO32. Při prvním USB upgradu nechte DIO2 odpojený, připojte jej až po nahrání nové verze a vypnutí napájení. Řiďte se označením signálů na desce; čísla J6 jsou podle schématu rev. 1.1.


## Schéma zapojení a pinout

![Kompletní schéma zapojení a pinout J6 a RA-02](https://raw.githubusercontent.com/ok5tvr/esp32-lora-aprs-terminal/main/docs/images/wiring-cs.svg)

[Otevřít schéma v plné velikosti](https://raw.githubusercontent.com/ok5tvr/esp32-lora-aprs-terminal/main/docs/images/wiring-cs.svg). Jde o logické schéma; rozmístění vývodů není fyzickým pohledem na desku. Pinout odpovídá štítku desky (BAT vlevo, 5V vpravo, 3V3 dole); číslování dle schématu rev. 1.1. Skutečnou orientaci ověřte podle označení signálů. Nepoužité vývody nemusejí být volné, protože mohou být připojeny k vestavěným periferiím.

## RA-02 / SX1278

RA-02 používá nezávislou sběrnici HSPI.

| RA-02 pin | Signál | Waveshare J6 | ESP32 GPIO |
|---:|---|---:|---|
| 12 | SCK | 7 | GPIO14 |
| 13 | MISO | 5 | GPIO13 |
| 14 | MOSI | 9 | GPIO26 |
| 15 | NSS / CS | 11 | GPIO33 |
| 4 | RESET | 15 | E3 / EXIO3 (TCA9554) |
| 7 | DIO2 (OOK DATA) | 13 | GPIO32 |
| 5 | DIO0 | 6 | GPIO2 |
| 3 | 3V3 | 31 nebo 32 | 3,3 V |
| 1, 2, 9, 16 | GND | 3, 4, 29 nebo 30 | GND |
| 6, 8, 10, 11 | DIO1, DIO3–DIO5 | nezapojeno | — |

### Důležité poznámky

- RA-02 napájejte výhradně z 3,3 V. Nikdy nepřipojujte 5 V.
- Připojte vhodnou anténu 433 MHz před vysíláním.
- Doporučené blokovací kondenzátory u RA-02: 100 nF, 10 µF a 47–100 µF paralelně mezi 3V3 a GND, co nejblíže modulu.
- GPIO2 ovlivňuje start ESP32. Pro spolehlivý start a nahrávání firmwaru doporučujeme pull-down 10 kΩ mezi GPIO2 a GND.
- Vestavěné I2S audio musí zůstat vypnuté, GPIO2 a GPIO4 jsou využity pro RA-02 a GPS.
- DIO1 a DIO3–DIO5 zůstávají nezapojeny.

## GPS ATGM336H

GPS je připojena pouze pro příjem NMEA na UART2, rychlost 9600 baud, 8-N-1.

| ATGM336H | Waveshare J6 | ESP32 |
|---|---|---|
| TXD | pin 8 | GPIO4 (UART2 RX) |
| VCC | pin 31 nebo 32 | 3,3 V |
| GND | pin 3, 4, 29 nebo 30 | společná GND |
| RXD / PPS (je-li vyveden) | nezapojeno | — |

VCC tohoto konkrétního modulu je připojeno na 3,3 V. Vývody určete podle potisku konkrétní nosné desky; pořadí pinů se u různých variant může lišit. Jiné GPS moduly mohou vyžadovat jiné napájení, ale vstup ESP32 GPIO4 musí vždy používat logiku 3,3 V.

## Vestavěná sběrnice VSPI

Displej a microSD sdílejí SPI datové vodiče a mají samostatné CS.

| Signál | GPIO |
|---|---:|
| SCK | 18 |
| MISO | 19 |
| MOSI | 23 |
| LCD CS | 5 |
| SD CS | 15 |
| LCD DC | 27 |

Na tyto datové vodiče nepřepojujte externí RA-02.

## Volitelný magnetometr QMC5883P (I²C 0x2C)

| QMC5883P (volitelný) | Označení J6 | Pin dle schématu |
|---|---|---|
| VCC | 3V3 | 31 nebo 32 |
| GND | GND | 3, 4, 29 nebo 30 |
| SDA | SDA / GPIO21 | 27 |
| SCL | SCL / GPIO22 | 25 |

QMC5883P je volitelný: terminál startuje i bez něj, APRS, RS41, OOK a ostatní služby zůstávají dostupné. Na příslušných obrazovkách se chybějící senzor zkouší detekovat každých 5 sekund. Navigace používá platný kalibrovaný MAG kurz, jinak platný GPS kurz za pohybu (od 4 km/h, přepnutí zpět pod 2,5 km/h), jinak sever nahoře. Zkrat nebo blokování společné I²C vadným modulem je samostatná elektrická závada. DIO2 je volitelný při použití pouze APRS/RS41.

[Kalibrace kompasu](https://github.com/ok5tvr/esp32-lora-aprs-terminal/blob/main/docs/COMPASS_QMC5883P.md).

## I2C, napájení a microSD

I2C využívá SDA GPIO21 a SCL GPIO22; sběrnici sdílí dotykový řadič, PMIC, RTC a další vestavěné obvody. Desku lze napájet USB-C nebo chráněným jednočlánkovým Li-Pol/Li-ion akumulátorem. Nabíjecí proud zvolte podle specifikace akumulátoru; jeho kapacita sama o sobě neurčuje přípustný nabíjecí proud. Implementace AXP2101 nezajišťuje spolehlivé živé měření odběru zařízení.

MicroSD formátujte na FAT32. Obsahuje offline mapy v `/MAP` a záznamy Stopaře v `/STOPAR`. Kartu nevysunujte během zápisu nebo čtení map.

## Odkazy

- [Schéma výrobce Waveshare rev. 1.1, konektor J6](https://files.waveshare.com/wiki/ESP32-Touch-LCD-3.5/ESP32-Touch-LCD-3.5_Rev1.1.pdf)
- [Katalogový list Ai-Thinker RA-02 V1.0](https://make.net.za/wp-content/datasheets/Ai%20Thinker%20Ra-02%20Datasheet%20v1%20-%20English.pdf)
- [Definice GPIO ve firmwaru](https://github.com/ok5tvr/esp32-lora-aprs-terminal/blob/main/include/board_pins.h)
- [Český rychlý návod](https://github.com/ok5tvr/esp32-lora-aprs-terminal/blob/main/README_CZ.md)
- [Anglická příručka](Home)
