# Getting Started

This page describes the shortest path from assembled hardware to receiving LoRa APRS packets.

## 1. Required hardware

- Waveshare ESP32-Touch-LCD-3.5, classic ESP32 version
- Ai-Thinker RA-02 / SX1278 433 MHz module
- 433 MHz antenna
- Optional ATGM336H or other NMEA GPS receiver
- Optional QMC5883P (3.3 V I2C)
- Optional FAT32 microSD card
- USB-C cable and a stable 5 V supply
- Optional protected 1-cell Li-Pol/Li-ion battery

See [Hardware and Wiring](Hardware-and-Wiring) / [Hardware a zapojení (CZ)](Hardware-and-Wiring-CZ) before applying power. The RA-02 and the ATGM336H used in this build both use 3.3 V.

> [!IMPORTANT]
> **v2.13.2 requires hardware variant A.** Move RA-02 RESET from GPIO32 to E3/EXIO3 (J6 schematic pin 15) with power off. DIO2 may then be connected to GPIO32 (pin 13) for OOK. For the first USB upgrade, keep DIO2 disconnected until the new firmware has been flashed and power is off. Never boot pre-2.13.0 GPIO32-RESET firmware with DIO2 connected. See [Hardware and Wiring](Hardware-and-Wiring).


## 2. Build and upload

Open the project folder containing `platformio.ini` and run:

```powershell
pio run -e waveshare-esp32-release
pio run -e waveshare-esp32-release -t upload
pio device monitor -b 115200
```

For the first installation of an OTA-capable version, upload the complete project through USB. See [Installation and Build](Installation-and-Build).

## 3. First boot

A normal serial startup contains lines similar to:

```text
[I][APP] LoRa APRS Terminal v2.13.2
[I][DISPLAY] Ready: 320 x 480 on VSPI
[I][POWER] AXP2101 ready
[I][TOUCH] Ready
[I][SD] SDHC card ready
[I][GPS] UART2 listening at 9600 baud on GPIO4
RADIO RESET E3 OK; DIO2 GPIO32 input
[I][RADIO] Receiver active
```

If the device repeatedly restarts or reports a panic, go to [Troubleshooting](Troubleshooting).

## 4. Basic configuration

Open **Settings** and configure:

- operating callsign and SSID
- default latitude and longitude
- interface language
- display brightness and timeout
- LoRa profile

For normal Czech LoRa APRS operation, keep the preset:

```text
433.775 MHz | BW 125 kHz | SF12 | CR 4/5 | TX 17 dBm
```

Press **Save**. Settings are stored in ESP32 NVS and survive reset and power loss.

## 5. Verify reception

Open **LoRa APRS**. Confirm that:

- the radio is online
- RX mode is active
- the selected frequency and modulation are correct
- packet and decode counters increase when traffic is present

Open **Received stations** to inspect decoded stations, objects and items.

## 6. Optional GPS

Connect ATGM336H TXD to GPIO4 (J6 pin 8), VCC to J6 pin 31 or 32 (3.3 V), and GND to common ground. The default input is UART2 at 9600 baud, 8-N-1.

Open **GPS receiver**. A healthy receiver progresses through these states:

1. no traffic
2. bytes received
3. complete NMEA sentences received
4. checksum-valid NMEA packets
5. current position fix

## 7. Test transmission

The onboard BOOT button can send a one-shot position beacon:

- short press: request one manual beacon
- if the display is fully off, the first press only wakes it
- do not hold BOOT during reset or power-on

A manual BOOT beacon uses the saved Tracker source, packet format, APRS symbol, path and comment. The separate **Beacon** page can send a one-shot packet with its own source, path and comment. Ensure that transmitting is legal at your location and that an antenna is connected.

## 8. Optional compass and RF thermometers

The QMC5883P is optional. With no sensor fitted, APRS, RS41, OOK and other services remain available. Navigation uses a valid calibrated magnetic heading, otherwise valid GPS course while moving, otherwise north-up. A sensor electrically blocking the shared I2C bus is a separate fault.

For OOK, connect DIO2 to GPIO32 and press START on RF thermometers. APRS resumes when leaving OOK or RS41.
