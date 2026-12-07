# RA-02 wiring - classic Waveshare ESP32-Touch-LCD-3.5

| RA-02 pin | Signal | Waveshare J6 | ESP32 GPIO |
|---:|---|---:|---|
| 12 | SCK | 7 | GPIO14 |
| 13 | MISO | 5 | GPIO13 |
| 14 | MOSI | 9 | GPIO26 |
| 15 | NSS / CS | 11 | GPIO33 |
| 4 | RESET | 13 | GPIO32 |
| 5 | DIO0 | 6 | GPIO2 |
| 3 | 3V3 | 31 or 32 | 3.3 V |
| 1, 2, 9, 16 | GND | 3, 4, 29 or 30 | GND |
| 6, 7, 8, 10, 11 | DIO1–DIO5 | not connected | — |

![Wiring and pinout](images/wiring-en.svg)

[České zapojení](../wiki/Hardware-and-Wiring-CZ.md) · [GPS wiring](ADDING_GPS.md)

The RA-02 is on HSPI. The onboard LCD and microSD stay on VSPI, so LoRa and SD can operate at the same time.

Use 3.3 V only. Do not transmit without a 433 MHz antenna. Add local decoupling close to RA-02: 100 nF + 10 uF + 47-100 uF.

GPIO2 is a boot-strapping pin and is also shared with the optional onboard audio I2S interface. Add a 10 kOhm pulldown from GPIO2 to GND so DIO0 remains low during reset and firmware upload. Do not initialize audio while RA-02 DIO0 uses GPIO2. GPS RX uses GPIO4, so audio must remain disabled for that reason as well.
