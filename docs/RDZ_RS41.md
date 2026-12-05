# RDZ RS41 decoder and receiver port

Source: https://github.com/dl9rdz/rdz_ttgo_sonde/tree/c4a8220dbc50dccf6f78858be5af4bc18158f693 (dev2). The original rsc_decode.cpp (Phil Karn, KA9Q / Hannes Schmelzer, OE5HPM, LGPL) is vendored unchanged; the interleaved Reed-Solomon layout is adapted from RS41.cpp, GPL-2.0-or-later, copyright Hansi Reiser DL9RDZ and dxlAPRS contributors. License texts in docs/licenses. Existing N1k0droid GPL-3.0-or-later RS41 descrambler and CRC-checked block parser retained. Combined redistribution must comply with GPL-3.0-or-later and applicable LGPL obligations. No full TTGO application or board-specific UI imported.

Tests synthesize valid short and extended frames with separate existing encoder, test 12 errors in each codeword, inversion, CRC failure with valid ECC, invalid length, decoded GPS and short PTU blocks. These are synthetic data, not RF recordings.
