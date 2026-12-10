# Experimental OOK FIFO 2.9.8-dev

> Historical experiment, superseded by [DIO2/GPIO32 edge capture in v2.13.2](HARDWARE_VARIANT_A.md).

Default FIFO mode: RegSyncConfig 08, no sync, unconditional fill, unlimited fixed packet; fixed threshold, bit sync enabled. Dedicated worker drains FIFO. Serial fifo/rssi, b 4000/8000/16000, t -95, i polarity. Histogram bins <200,<400,<700,<1000,<1500,<2500,<5500,>=5500 us; raw preview. Hardware bit synchronizer may distort pulses. No hardware validation. No wiring changes. Reference synthetic frame A61008F4D based on observed sensor values, not captured RF.
