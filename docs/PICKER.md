# Character picker on macOS

The picker opens characters saved on the dial. To add one from D&D Beyond, use its individual share link. The link must open while signed out.
For player setup and privacy settings, see the [player manual](MANUAL.md).

Use the main ESP32-S3 USB connection. On this Waveshare the orientation of the USB-C plug **at the dial** selects the processor. The S3 enumerates as Espressif USB Serial/JTAG. Identify it with `esptool --chip esp32s3 --port PORT flash-id`. This board has 16 MiB flash and 8 MiB OPI PSRAM.

## Build

```mermaid
flowchart TD
    usb["Connect the dial to the Mac by USB"] --> chip{"flash-id identifies the ESP32-S3?"}
    chip -->|Other processor| flip["Turn the USB-C plug over at the dial and identify the port again"]
    flip --> chip
    chip -->|Yes| backup["Back up and verify the original flash"]
    backup --> flash["Write the built firmware"]
    flash --> pair["Open Phone setup on the picker"]
```

Install Arduino IDE 2 and install **esp32 by Espressif Systems 4.0.0** in Boards Manager. Use Python 3.10 or later. From a fresh checkout on macOS:

```sh
git clone --branch v0.1.11 https://github.com/colombod/questwheel.git
cd questwheel
python3 -m venv .build/venv
.build/venv/bin/python -m pip install -r tools/requirements-build.txt
.build/venv/bin/python tools/check_device_art.py
.build/venv/bin/python tools/build_picker.py
```

The firmware image is `.build/bin/Companion.ino.bin`. The four round illustrations in `docs/screens/art/` and the seven-die atlas in `docs/screens/dice-tokens.png` are build inputs. The build generates the numbered d20 from `tools/spin_art.py` and the seven tray animations from `tools/pool_art.py`, the localized screen text and phone pages from `locales/` and `firmware/phone/`, and accent glyphs from the Montserrat font in the pinned Waveshare archive. The images in `docs/screens/guide/` illustrate the manual and use no flash on the dial.

The first build downloads and verifies the pinned drivers and libraries. It uses LVGL 8.4.0, SensorLib 0.3.1, ArduinoJson 7.4.2 and the Arduino CLI included in the IDE. A new device starts with an empty library. Add accessible character links from desktop USB setup or **Phone setup**. In either form, expand a character to replace or reframe their portrait and background or restore their linked icon. To preload your own character summaries, optionally run `.build/venv/bin/python tools/seed_picker.py 'https://www.dndbeyond.com/characters/YOUR_ID'` before building. Private seeds and recovery images live in the ignored `.local/` directory.

For a factory dial, follow the [first USB installation on macOS](INSTALL.md#first-installation-on-macos). It verifies a full backup, prepares the released app with the matching boot files and checks the bootloader’s health confirmation. The stock selector in the Arduino build directory leaves the running slot unconfirmed on this board.

## Play

![First boot with an empty character library and Phone setup at six o’clock](screens/guide/picker-empty.png)

On a fresh dial, tap **Phone setup** on the lower rim to add the first character. Follow the [phone and dial pictures in the manual](MANUAL.md#set-up-at-the-table).

- **Choose a character.** Turn the ring or swipe sideways to browse. Tap the portrait to open. Swipe up on the sheet to return. Swipe sideways to switch control pairs. Tap **Dice** to roll from the sheet. A committed selection gives a short pulse. Opening a linked character makes it the active sheet across restarts.
- **Pair a phone.** Tap the curved **Phone setup** label along the lower rim on the picker. Scan the QR code with the phone camera and join the dial. Once the phone joins, scan the second code to open the setup page in your browser. Tapping the code switches between the two. Tap **Done** to close setup. Pairing also expires after ten minutes.
- **Connect table Wi-Fi and add links.** Scan and select a 2.4 GHz network in either setup page. Under **Your characters**, paste one D&D Beyond link per line. The dial queues links and fetches them when online. Successful imports survive restarts. Unfinished import requests are kept in RAM. The library holds 12 characters. D&D Beyond imports use one public link per character. The player manual covers editing, removal, custom images and saved networks. Under **Dial preferences**, select **Background + icon**, **Icon only**, or **Background only**.
- **Refresh.** Open a linked character and tap **Refresh sheet**. The S3 validates HTTPS and fetches directly from the unofficial D&D Beyond character service. It checks the returned character ID, name and class levels before offering a changed summary for review. Browsing another character during the download is supported. Failed requests leave the cached entry available. The download includes the summary, checks and saves, spellbook and actions. A 360 × 360 phone crop supplies the optional background. Phone setup also caches the separate 128 × 128 linked icon.
- **Diagnostics.** The USB console supports `STATUS`, `LIST`, `PICK`, `OPEN <numeric-id>`, `REFRESH` and `HAPTIC`. Status reports panel transfers, touch samples, wheel detents and haptic commands. Use finger input to verify mapping, look at the full circle and feel the pulse. The console's `--watch 30` option observes the actual touch and wheel events.

## Verify the importer on the Mac

```sh
clang++ -std=c++17 -I.build/libraries/ArduinoJson/src tools/check_sheet.cpp -o .build/check_sheet
.build/check_sheet
```

The check uses the firmware parser. It also accepts a private downloaded service response and expected numeric character ID as arguments.

The portable math tests and Lean proofs are described in [Rules](RULES.md).
