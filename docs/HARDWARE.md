# The board: Guition JC1060P470C

The panel is the same board as the solar screen of the family (ARMOR-NODE-SOLAR-HMI). The screen, touch, backlight and radio settings are the ones used there; the
cable, sound and clock follow the maker's documents. This firmware has **not been verified on a board**.

## What is on it

| Part | Detail |
|---|---|
| Chip | ESP32-P4 (images `jc1060-rev3` and `jc1060-rev1`: the revision of the chip, `esptool chip_id` says which), 16 MB flash, 32 MB PSRAM |
| Screen | 7 inch, 1024 x 600, MIPI-DSI, JD9165; the images are for the new panel ("V2" on the label of the case); backlight on GPIO 23 |
| Touch | GT911 on I2C (SDA 7, SCL 8), found at 0x5D or 0x14 |
| Cable network | IP101 on RMII: MDC 31, MDIO 52, reset 51, clock 50 |
| Wi-Fi | ESP32-C6 on SDIO: CLK 18, CMD 19, D0-D3 14-17, reset 54 (`esp_hosted`, `esp_wifi_remote`) |
| Sound | ES8311 on I2S (MCLK 13, BCLK 12, WS 10, out 9, in 48), one microphone, NS4150 amplifier on GPIO 11 |
| Clock | RX8025T at 0x32 on the same I2C bus, with its coin cell |

The pins are in `components/p4_board/include/board_p4_jc1060.h`, and a test checks that none has two functions. The build settings of the screen and the touch are in
`components/p4_board/Kconfig`.

## What this board does not have in this version

* **No Bluetooth set-up.** Set the panel up with the cable, its own access point or Improv over USB.
* **No fuel gauge.** The charge of the battery is only estimated from the voltage of the cell (`power.enabled`, off by default), and the panel cannot tell whether the mains is there.
* **No image for the old panel** (without "V2"): its start-up commands and timing are different.

## Building and writing it

`tools/build_node.sh generic jc1060-rev3` (or `jc1060-rev1`) builds one merged image, written at address 0:

    python -m esptool --chip esp32p4 -p COMx write_flash 0x0 dist/generic-jc1060-rev3.bin

The merged image erases the settings. To update a panel that is already set up, erase the slot record (`erase-region 0x31000 0x2000`) and write only the application at address 0x80000, the first application slot of `partitions.csv` (the file
`build/generic-jc1060-rev3/armor_hmi.bin`) or use the update page of the panel.

## To check on the first power-up

The picture (no bars, no flicker), the four corners of the touch, the backlight dimming, the address on the cable and on Wi-Fi, the speaker and the microphone, and that
the clock keeps the time without power.
