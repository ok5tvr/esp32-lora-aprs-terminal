# LoRa APRS Terminal User Manual

[Český návod k zapojení](Hardware-and-Wiring-CZ) | [Český rychlý návod](https://github.com/ok5tvr/esp32-lora-aprs-terminal/blob/main/README_CZ.md)

Welcome to the English user manual for the **Waveshare ESP32 LoRa APRS Terminal**.

The firmware turns the classic Waveshare ESP32-Touch-LCD-3.5 board into a standalone 433 MHz LoRa APRS terminal with a touch interface, GPS support, APRS messaging, tracker, digipeater, receive-only APRS-IS iGate, offline maps, route logging, power monitoring and browser-based OTA updates.

> [!IMPORTANT]
> This project is for the **classic ESP32-D0WDR2-V3 Waveshare ESP32-Touch-LCD-3.5 board** with 16 MB Flash and 2 MB PSRAM. It is not compatible with the ESP32-S3 version without substantial changes.

## Current release

The main branch currently contains **2.11.3-dev**, including the portrait interface and experimental RS41 receiver, continuous spectrum scan and numeric frequency entry. Earlier version-specific descriptions in this manual remain available as historical references.

The **Europe 300** and **Poland 1200** presets both use 17 dBm by default; the Custom profile keeps its independently saved RF parameters. The SX1278 radio is shared between APRS and radiosonde reception, so the two modes are exclusive.

## Main capabilities

- LoRa APRS reception and transmission using Europe 300 or Poland 1200 presets
- Configurable Custom LoRa profile
- Experimental RS41 reception, manual frequency entry and spectrum scanning (400–406 MHz; reception below the RA-02 specified 410 MHz lower limit is not guaranteed)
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
