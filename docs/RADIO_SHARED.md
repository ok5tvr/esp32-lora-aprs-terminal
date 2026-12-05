# Shared radio 2.9.4-dev
Single HSPI and RadioLib SX1278 instance. Explicit hardware reset and begin/beginFSK on mode entry; register-level FIFO overrides remain necessary for RS41 >255 bytes and experimental OOK. Return to APRS on FSK initialization failure. Short serial diagnostic lines. Receive polling remains in main loop; no concurrent task or RF validation yet.
