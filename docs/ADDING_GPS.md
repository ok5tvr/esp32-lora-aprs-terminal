# Adding a NMEA GPS receiver

Version 0.8.0 uses UART2 in receive-only mode. The GPS module sends NMEA data
to the ESP32; the ESP32 does not need to transmit commands back to the module.

| GPS signal | Waveshare ESP32-Touch-LCD-3.5 |
|---|---:|
| TX | J6 pin 8 / GPIO4 (ESP32 UART2 RX) |
| RX / PPS (if present) | not connected |
| GND | J6 pin 3, 4, 29 or 30 (GND) |
| VCC | J6 pin 31 or 32 (3.3 V for ATGM336H in this build) |

The UART signal connected to GPIO4 must be 3.3 V logic. Do not connect a raw
5 V serial output directly to the ESP32 input. The firmware default is 9600
baud, 8 data bits, no parity and one stop bit.

GPIO4 is independent of UART0, so firmware upload and the USB serial monitor
remain available. RA-02 DIO0 uses GPIO2 in the current wiring. GPIO2 is a
boot-strapping pin; add a 10 kOhm pulldown from GPIO2 to GND and keep the
optional onboard I2S audio interface disabled.

The GPS service detects hardware from valid NMEA checksums. The tracker can be
saved with GPS as its source only after the receiver has been detected. It will
then wait for a fresh position fix before sending. The default-position source
can transmit without GPS and uses coordinates saved on the Settings screen.

For this project's ATGM336H use the 3.3 V supply; identify the physical pads by the breakout's printed labels. See the [complete wiring diagram](images/wiring-en.svg) and [Czech wiring guide](../wiki/Hardware-and-Wiring-CZ.md).

Variant A uses RA-02 RESET on E3 and DIO2 on GPIO32; GPS wiring is unchanged. The optional [QMC5883P](COMPASS_QMC5883P.md) shares I2C without affecting GPS operation.
