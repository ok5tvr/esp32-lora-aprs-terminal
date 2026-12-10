# RA-02 wiring - classic Waveshare ESP32-Touch-LCD-3.5

> [!IMPORTANT]
> **Hardware variant A is required from v2.13.2.** With power off, move RA-02 RESET (pad 4) from GPIO32 to E3/EXIO3 (J6 schematic pin 15). DIO2 (pad 7) connects to GPIO32 (pin 13) for optional OOK reception. Never connect RESET and DIO2 together. Leave GPIO17 disconnected. Do not boot or flash pre-2.13.0 GPIO32-RESET firmware with DIO2 connected. For the first USB upgrade, leave DIO2 disconnected until the new firmware is flashed and power is off. Follow actual board signal labels; J6 numbers refer to the Rev 1.1 schematic.

| RA-02 pin | Signal | Waveshare J6 | ESP32 GPIO |
|---:|---|---:|---|
| 12 | SCK | 7 | GPIO14 |
| 13 | MISO | 5 | GPIO13 |
| 14 | MOSI | 9 | GPIO26 |
| 15 | NSS / CS | 11 | GPIO33 |
| 4 | RESET | 15 | E3 / EXIO3 (TCA9554) |
| 7 | DIO2 (OOK DATA) | 13 | GPIO32 |
| 5 | DIO0 | 6 | GPIO2 |
| 3 | 3V3 | 31 or 32 | 3.3 V |
| 1, 2, 9, 16 | GND | 3, 4, 29 or 30 | GND |
| 6, 8, 10, 11 | DIO1, DIO3–DIO5 | not connected | — |

![Wiring and pinout](images/wiring-en.svg)

[České zapojení](../wiki/Hardware-and-Wiring-CZ.md) · [GPS wiring](ADDING_GPS.md)

The RA-02 is on HSPI. The onboard LCD and microSD stay on VSPI, so LoRa and SD can operate at the same time.

Use 3.3 V only. Do not transmit without a 433 MHz antenna. Add local decoupling close to RA-02: 100 nF + 10 uF + 47-100 uF.

GPIO2 is a boot-strapping pin and is also shared with the optional onboard audio I2S interface. Add a 10 kOhm pulldown from GPIO2 to GND so DIO0 remains low during reset and firmware upload. Do not initialize audio while RA-02 DIO0 uses GPIO2. GPS RX uses GPIO4, so audio must remain disabled for that reason as well.

| QMC5883P (optional) | J6 label | Schematic pin |
|---|---|---|
| VCC | 3V3 | 31 or 32 |
| GND | GND | 3, 4, 29 or 30 |
| SDA | SDA / GPIO21 | 27 |
| SCL | SCL / GPIO22 | 25 |

QMC5883P is optional: the terminal starts without it, and APRS, RS41, OOK and other services remain available. On relevant screens an absent device is retried every five seconds. Navigation uses valid calibrated MAG heading, otherwise GPS course while moving (enter at 4 km/h, exit below 2.5 km/h), otherwise north-up. A faulty device holding the shared I2C bus low is a separate electrical fault. DIO2 is optional for APRS/RS41-only use.
