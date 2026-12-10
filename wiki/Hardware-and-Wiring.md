# Hardware and Wiring

[Česky — Hardware a zapojení](Hardware-and-Wiring-CZ) | **English**

## Supported board

The firmware targets the classic Waveshare ESP32-Touch-LCD-3.5 board with:

- ESP32-D0WDR2-V3
- 3.5-inch ST7796 display
- FT6336 capacitive touch controller
- 16 MB Flash
- 2 MB PSRAM
- onboard microSD slot
- AXP2101 power-management IC
- PCF85063 RTC

It is not a drop-in build for the ESP32-S3 edition.

The assembled terminal uses an Ai-Thinker RA-02 (SX1278) and an ATGM336H GPS+BDS receiver. These modules and optional QMC5883P use **3.3 V**.

> [!IMPORTANT]
> **Hardware variant A is required from v2.13.2.** With power off, move RA-02 RESET (pad 4) from GPIO32 to E3/EXIO3 (J6 schematic pin 15). DIO2 (pad 7) connects to GPIO32 (pin 13) for optional OOK reception. Never connect RESET and DIO2 together. Leave GPIO17 disconnected. Do not boot or flash pre-2.13.0 GPIO32-RESET firmware with DIO2 connected. For the first USB upgrade, leave DIO2 disconnected until the new firmware is flashed and power is off. Follow actual board signal labels; J6 numbers refer to the Rev 1.1 schematic.


## Wiring diagram and pinout

![Complete wiring diagram and J6 / RA-02 pinout](https://raw.githubusercontent.com/ok5tvr/esp32-lora-aprs-terminal/main/docs/images/wiring-en.svg)

[Open full-size diagram](https://raw.githubusercontent.com/ok5tvr/esp32-lora-aprs-terminal/main/docs/images/wiring-en.svg). This is a logical wiring diagram, not a physical board view. The pinout follows the board sticker (BAT left, 5V right, 3V3 at bottom). Numbers are from the Rev 1.1 schematic. Verify actual connector labels, not just pin numbers. Pins not used in this project may still be connected to onboard peripherals.

## Onboard VSPI bus

The LCD and microSD share VSPI data lines and use separate chip selects.

| Signal | GPIO |
|---|---:|
| SCK | 18 |
| MISO | 19 |
| MOSI | 23 |
| LCD CS | 5 |
| SD CS | 15 |
| LCD DC | 27 |

Do not move the external LoRa module onto GPIO18, GPIO19 or GPIO23.

## RA-02 / SX1278 wiring

The RA-02 uses independent HSPI.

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

### Required precautions

- Connect a 433 MHz antenna before any transmission.
- Add `100 nF + 10 uF + 47-100 uF` between 3.3 V and GND close to the RA-02.
- Add a 10 kOhm pulldown from GPIO2 to GND so DIO0 stays low during reset and upload.
- Keep the optional onboard I2S audio interface disabled because GPIO2 and GPIO4 are used by LoRa and GPS.

## GPS wiring

The firmware uses UART2 in receive-only mode.

| ATGM336H | Waveshare J6 | ESP32 |
|---|---|---|
| TXD | pin 8 | GPIO4 (UART2 RX) |
| VCC | pin 31 or 32 | 3.3 V |
| GND | pin 3, 4, 29 or 30 | common GND |
| RXD / PPS (if present) | not connected | — |

The ATGM336H in this build is powered by the J6 3.3 V rail. Check the breakout's printed TXD, VCC and GND labels rather than assuming a physical connector order. Other GPS breakouts may have different supply requirements.

The signal entering GPIO4 must use **3.3 V logic**. Do not connect a raw 5 V UART output directly to the ESP32.

Default serial settings:

```text
9600 baud, 8 data bits, no parity, 1 stop bit
```

## I2C devices

The onboard I2C bus uses:

| Signal | GPIO |
|---|---:|
| SDA | 21 |
| SCL | 22 |

The bus is shared by the touch controller, AXP2101 PMIC, RTC and TCA9554 (0x20), which resets RA-02 via E3.

| QMC5883P (optional) | J6 label | Schematic pin |
|---|---|---|
| VCC | 3V3 | 31 or 32 |
| GND | GND | 3, 4, 29 or 30 |
| SDA | SDA / GPIO21 | 27 |
| SCL | SCL / GPIO22 | 25 |

QMC5883P is optional: the terminal starts without it, and APRS, RS41, OOK and other services remain available. On relevant screens an absent device is retried every five seconds. Navigation uses valid calibrated MAG heading, otherwise GPS course while moving (enter at 4 km/h, exit below 2.5 km/h), otherwise north-up. A faulty device holding the shared I2C bus low is a separate electrical fault. DIO2 is optional for APRS/RS41-only use.

[Compass calibration](https://github.com/ok5tvr/esp32-lora-aprs-terminal/blob/main/docs/COMPASS_QMC5883P.md).

## Battery and USB power

The board may be powered from USB-C or a protected single-cell Li-Pol/Li-ion battery.

The firmware reads battery voltage, percentage, charger state, VBUS voltage, system voltage and PMIC temperature. The AXP2101 does **not** provide a reliable live device-current measurement in this implementation.

A 4000 mAh battery may support a higher charge current than 200 mA, but the permitted current must be confirmed from the battery specification. The battery capacity alone does not define the safe charging current.

## microSD card

Use a reputable FAT32-formatted card. It is used for:

- offline map tiles under `/MAP`
- Trail logger files under `/STOPAR`

Insert the card before startup. Avoid removal during active logging or map access.

## References

- [Waveshare ESP32-Touch-LCD-3.5 Rev 1.1 schematic (J6)](https://files.waveshare.com/wiki/ESP32-Touch-LCD-3.5/ESP32-Touch-LCD-3.5_Rev1.1.pdf)
- [Ai-Thinker RA-02 specifications V1.0, pin definitions](https://make.net.za/wp-content/datasheets/Ai%20Thinker%20Ra-02%20Datasheet%20v1%20-%20English.pdf)
- [Firmware GPIO assignments](https://github.com/ok5tvr/esp32-lora-aprs-terminal/blob/main/include/board_pins.h)
