# Validation 2.7.12

## Scope

Version 2.7.12 validates the Europe 300, Poland 1200 and Custom LoRa profiles and the maximum default TX power.

## Expected fixed presets

| Preset | Frequency | BW | SF | CR | TX |
|---|---:|---:|---:|---:|---:|
| Europe 300 | 433.775 MHz | 125 kHz | 12 | 4/5 | 17 dBm |
| Poland 1200 | 434.855 MHz | 125 kHz | 9 | 4/7 | 17 dBm |

## Upgrade compatibility

The numeric NVS value of the old Custom preset remains `1`. Poland 1200 uses value `2`, so a Custom profile stored by firmware 2.7.11 must remain Custom after the upgrade.

## Device validation

1. Open Settings and select Europe 300. Verify all RF fields are locked and show 433.775/BW125/SF12/CR4-5/17 dBm.
2. Save and verify the LoRa page shows `EU300` and RX becomes active again.
3. Verify the old RSSI history is cleared after the profile is applied.
4. Select Poland 1200. Verify 434.855/BW125/SF9/CR4-7/17 dBm and `PL1200` on the LoRa page.
5. Transmit a test or Tracker packet and confirm it is decoded by a receiver configured for the same Polish profile.
6. Select Custom, enter a lower power, save and reboot. Verify the saved Custom power is retained.
7. Switch from Custom back to either fixed preset and verify power returns to 17 dBm.
8. While a packet is transmitting, request a profile change. Verify the change is applied only after TX completes and no new TX starts while the radio is being reconfigured.
