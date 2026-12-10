# LoRa APRS Terminal User Manual

[Český návod k zapojení](Hardware-and-Wiring-CZ) | [Český rychlý návod](https://github.com/ok5tvr/esp32-lora-aprs-terminal/blob/main/README_CZ.md)

Welcome to the English user manual for the **Waveshare ESP32 LoRa APRS Terminal**.

The firmware turns the classic Waveshare ESP32-Touch-LCD-3.5 board into a standalone 433 MHz LoRa APRS terminal with a touch interface, GPS support, APRS messaging, tracker, digipeater, receive-only APRS-IS iGate, offline maps, route logging, power monitoring and browser-based OTA updates.

> [!IMPORTANT]
> This project is for the **classic ESP32-D0WDR2-V3 Waveshare ESP32-Touch-LCD-3.5 board** with 16 MB Flash and 2 MB PSRAM. It is not compatible with the ESP32-S3 version without substantial changes.

## Current release

The main branch contains **2.13.2**, with the portrait interface, RS41 scanning/history/navigation, RF thermometers and optional QMC5883P. Earlier version-specific descriptions remain available as historical references.

> [!IMPORTANT]
> **v2.13.2 requires hardware variant A.** Move RA-02 RESET from GPIO32 to E3/EXIO3 (J6 schematic pin 15) with power off. DIO2 may then be connected to GPIO32 (pin 13) for OOK. For the first USB upgrade, keep DIO2 disconnected until the new firmware has been flashed and power is off. Never boot pre-2.13.0 GPIO32-RESET firmware with DIO2 connected. See [Hardware and Wiring](Hardware-and-Wiring).


The **Europe 300** and **Poland 1200** presets both use 17 dBm by default; the Custom profile keeps its independently saved RF parameters. The SX1278 is shared between APRS, RS41 and OOK; these RF modes are exclusive.

## Main capabilities

- LoRa APRS reception and transmission using Europe 300 or Poland 1200 presets
- Configurable Custom LoRa profile
- Experimental RS41 reception, manual frequency entry and spectrum scanning (400–406 MHz; reception below the RA-02 specified 410 MHz lower limit is not guaranteed)
- 433.920 MHz OOK RF thermometers (DIO2/GPIO32), separate from APRS weather stations
- Optional QMC5883P compass and GPS/north-up fallback
- APRS station, object, item and weather decoding
- D/1-9+/I/? route badges and full DIRECT / VIA DIGI / Internet route analysis
- APRS text messaging with ACK and retry handling
- GPS tracker with fixed interval or SmartBeacon scheduling
- WIDE1/WIDE2 digipeater
- Receive-only RF-to-APRS-IS iGate
- Offline map from microSD tiles
- Independent GPS trail logger
- Persistent battery history and power telemetry
- Live heap, PSRAM, stack, uptime and reset diagnostics
- Czech and English interface
- Validated A/B Web OTA update with progress and safe abort at `192.168.4.1`

## Start here

1. [Getting Started](Getting-Started)
2. [Hardware and Wiring](Hardware-and-Wiring) / [Hardware a zapojení (CZ)](Hardware-and-Wiring-CZ)
3. [Installation and Build](Installation-and-Build)
4. [Settings Reference](Settings-Reference)
5. [User Interface](User-Interface)

## APRS functions

- [APRS Reception and Route Analysis](APRS-Reception-and-Route-Analysis)
- [APRS Messages](APRS-Messages)
- [LoRa Radio and Diagnostics](LoRa-Radio-and-Diagnostics)
- [GPS and Time](GPS-and-Time)
- [Weather and Astronomy](Weather-and-Astronomy)
- [APRS Beacon](APRS-Beacon)
- [Tracker and Trail Logger](Tracker-and-Trail-Logger)
- [DIGI and iGate](DIGI-and-iGate)
- [Offline Map](Offline-Map)

## Maintenance

- [Power Management](Power-Management)
- [Web OTA Update](Web-OTA-Update)
- [Troubleshooting](Troubleshooting)
- [Development and Architecture](Development-and-Architecture)
- [Release History](Release-History)

## Safety notes

- Always connect a suitable **433 MHz antenna before transmitting**.
- Power the RA-02 from **3.3 V only**.
- Add local decoupling capacitors near the RA-02.
- Do not hold the BOOT button while powering or resetting the ESP32.
- Use only a protected Li-Pol/Li-ion battery whose charging specification is known.
- Do not remove the microSD card while the Trail logger is recording.
