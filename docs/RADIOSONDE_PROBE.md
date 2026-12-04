# Experimental radiosonde RX probe (2.8.0 development)
This is a separate serial-only diagnostic build, not the APRS application. It never transmits. The normal release environment is unchanged. No decoder, GPS navigation, UI or live switching yet. The probe tests the RA-02 below its nominal module band and the SX1278 FSK FIFO without DIO1. The actual RF performance must be measured.
Build: `pio run -e waveshare-esp32-sonde-probe`.
Upload over USB: `pio run -e waveshare-esp32-sonde-probe -t upload`.
Monitor: `pio device monitor -b 115200`. Use a serial terminal that sends newline; type `f 403500` for frequency in kHz or `i` to invert polarity. Default 403500 kHz is a test value, not a confirmed local launch frequency.
Use a suitable 400–406 MHz antenna and a known active RS41 or bench signal. The probe reports RSSI, candidate frames and drops; candidate frames are not CRC/ECC validated. A 312-byte payload captures the standard RS41 frame after its 8-byte sync; extended frames are not supported. No decoding or reliable identification is claimed. Restore APRS with the normal release USB upload.
Reference for RS41 modulation and sync: https://github.com/N1k0droid/t-deck-sonde-tracker (GPL-3.0-or-later). This probe uses protocol parameters and an independently written SX1278 register driver; it does not include that project's decoder source.
Host checks: `g++ -std=c++17 -Wall -Wextra -Werror -Iinclude tools/test_sonde_capture.cpp -o /tmp/test-sonde && /tmp/test-sonde`.
