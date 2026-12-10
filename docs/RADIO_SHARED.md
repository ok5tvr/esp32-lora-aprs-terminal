# Shared radio 2.9.4-dev
Single HSPI and RadioLib SX1278 instance. Explicit hardware reset and begin/beginFSK on mode entry; register-level FIFO overrides remain necessary for RS41 >255 bytes and experimental OOK. Return to APRS on FSK initialization failure. Short serial diagnostic lines. Receive polling remains in main loop; no concurrent task or RF validation yet.

## Current variant A (2.13.2)

The shared radio resets via TCA9554 E3 (J6 15), with GPIO32 connected to DIO2 for OOK. APRS, RS41 and OOK are exclusive. RS41 capture and OOK decoding each use a dedicated task. OOK uses CHANGE interrupts, not FIFO. See [current wiring](HARDWARE_VARIANT_A.md).
