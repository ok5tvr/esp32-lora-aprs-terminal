# Experimental OOK RSSI sampling 2.9.7-dev

> Historical experiment, superseded by [DIO2/GPIO32 edge capture in v2.13.2](HARDWARE_VARIANT_A.md).

Fixed initial threshold -85 dBm (chosen from observed noise -94 to -105 dBm and peaks -72.5 dBm), serial t -80 etc, hysteresis 3 dB. Target 50 us samples; busy capture max 1.5 seconds, idle scheduler gaps excluded, gap during capture resets decoder. New pulse statistics. No real RF validation. RSSI register bandwidth and scheduler still limit decoding; DIO2 direct data is preferred if this fails.
