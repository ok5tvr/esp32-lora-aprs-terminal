# RDZ RS41 decoder and receiver port

Source: https://github.com/dl9rdz/rdz_ttgo_sonde/tree/c4a8220dbc50dccf6f78858be5af4bc18158f693 (dev2). The original rsc_decode.cpp (Phil Karn, KA9Q / Hannes Schmelzer, OE5HPM, LGPL) is vendored unchanged; the interleaved Reed-Solomon layout is adapted from RS41.cpp, GPL-2.0-or-later, copyright Hansi Reiser DL9RDZ and dxlAPRS contributors. License texts in docs/licenses. Existing N1k0droid GPL-3.0-or-later RS41 descrambler and CRC-checked block parser retained. Combined redistribution must comply with GPL-3.0-or-later and applicable LGPL obligations. No full TTGO application or board-specific UI imported.

Tests synthesize valid short and extended frames with separate existing encoder, test 12 errors in each codeword, inversion, CRC failure with valid ECC, invalid length, decoded GPS and short PTU blocks. These are synthetic data, not RF recordings.

## Hardware RX

The default matches the upstream standard RS41 path: 4800 bit/s, fractional divisor 0x1A0A + 11/16, ~2.4 kHz deviation, 8-byte sync, preamble detector A8, RxConfig 1E, 312 byte payload, packet config 08/41/38, FSK OP 01/05. Upstream config.txt uses 6300/12500 Hz RX/AFC bandwidth, represented by 6.25/12.5 kHz. RadioLib is still used for shared chip setup/reset and LoRa mode restore. Polling does not use a new GPIO. IRQ must indicate PayloadReady and FIFO must be empty; timeout 1000 ms after start/last byte. Extended mode is our optional adaptation, not upstream default. Default normal polarity, no automatic switching until requested. No hardware verification yet.

Serial while RS41 active: f 401100 (example, actual sonde frequency), w cycle 6.25/12.5/25 kHz RX, i invert, a enable auto polarity, x switch 312/510 bytes, l toggle old LF op bit, e switch old/new ECC, d raw dump. Counters PRE/SYNC/FIFO/PAY/TO/LENERR are cumulative until mode entry. Probe firmware prints raw packets regardless of d. No changes to RF thermometer or APRS features.
