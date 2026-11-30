# Install or update Questwheel 0.1.15

On the Waveshare ESP32-S3-Knob-Touch-LCD-1.8, tap the top status arc and open **Firmware** to see your version and build ID. The 0.1.15 release build ID is **e7e6b60c3**.

The player guide and USB installer have moved to the [Questwheel site](https://colombod.github.io/questwheel/). Replace bookmarks for the old `/dnd-companion/` Pages site. Existing dials can use their normal Firmware menu.

## First install over USB

A factory dial installs the latest stable player release, even when you open the installer from an older manual. The installer shows the exact version before it writes.

1. Open the [USB installer](https://colombod.github.io/questwheel/usb/index.html) in desktop Chrome or Edge and connect a USB data cable. Choose **Choose dial**. With several Espressif devices attached, unplug only the dial and select the port that returns. If the checker sees the other processor, flip the plug **at the dial**.
2. After the checker identifies the Waveshare factory demo, choose **Save recovery backup**. Choose a new file on your computer. The installer saves all 16 MiB and reopens that file to verify it. If your browser uses Downloads instead, select the downloaded file when prompted. Keep the verified backup for recovery.
3. Choose **Install Questwheel** for the version shown. Keep the cable connected until the installer confirms the same version and its build ID. Open **USB setup** or scan the two phone setup QR codes on the dial to add your character.

![USB cable orientation at the Waveshare dial](screens/guide/usb-check.png)

## Update over Wi-Fi from 0.1.14

1. Connect to your saved Wi-Fi. On the dial, tap the top status arc, open **Firmware**, then tap **Check now**. Read the 0.1.15 offer.
2. Tap **Install update** and keep the dial powered through restart. Open **Firmware** again and check for **0.1.15** and build **e7e6b60c3**.
3. To go back, tap **Previous firmware**, review **0.1.14**, and confirm. Your existing linked characters and settings stay on the dial. To use local file import and the character editor again, return to 0.1.15 with **Check now → Install update**.

![Previous firmware control on the dial after a Wi-Fi installation on an earlier build](screens/guide/previous-firmware.png)

## Update over USB from 0.1.10 through 0.1.14

1. Connect the dial and open the [USB installer](https://colombod.github.io/questwheel/usb/index.html). Select **Choose dial** and check the reported version and build. Use **Pulse this dial** if several units are connected.
2. Under **Player data**, enter and repeat a file password, then select **Export player data**. Once the installer verifies the export, select **Install 0.1.15**. Keep the cable connected until the installer confirms the restarted dial and its build ID.
3. Open your character and its Pack. Saved inventory and coin balances are available immediately when the cached sheet contains them. The USB route preserves player data. Use the Wi-Fi route from 0.1.14 if you want the on-dial **Previous firmware** option.

## Export or import player data

Connect the dial to desktop Chrome or Edge and open the [USB installer and data utility](https://colombod.github.io/questwheel/usb/index.html#player-data). Choose the dial’s port. **Pulse this dial** helps identify it when several are connected.

![Desktop USB utility showing the password fields, Export player data and the import controls](screens/guide/player-data.png)

1. **Export.** Enter and repeat a password of at least eight characters. Select **Export player data** and choose a new file. Keep the dial connected while two independent USB reads are checked. The browser reopens and verifies the saved copy. If your browser downloads it instead, select that same file when prompted. Keep the password separately. It cannot be reset.
2. **Preview.** For an import, first export the current dial to a separate file. Open **Import a saved export**, enter the original file’s password, choose its `.dialdata` file and select **Preview import**. Check the date, dial identifier, source firmware and destination firmware. An import replaces the full saved state on that dial.
3. **Restore or migrate.** Confirm the replacement or migration. The utility writes the changed data, verifies it, then checks the restarted dial and roster. Open a character and check Pack, artwork and Wi-Fi.

The encrypted file includes cached characters and books, artwork, local inventory, HP, rolls, Undo and device settings including Wi-Fi credentials. It stays on your computer. The firmware stays installed. Exports are bound to the same physical dial. The utility supports same-version restores on official builds **0.1.10** through **0.1.15**. An export from any of the first five versions can also be imported onto a later version in this range. When migrating from 0.1.10, the newer firmware converts the older session the next time you save an action.

**Interrupted import.** Keep both exports. Reconnect, choose the dial again and save the current state to a new file. Then retry the original import. If the running app cannot identify itself, open **Cable & browser help → Recover player data**. It verifies the dial and installed firmware before enabling data transfer. If any check fails, keep the backups.

**Inventory stays local.** Beyond receives no updates from the dial. An accepted sheet refresh can remove an item and its local adjustments. [See which quantities survive refresh](MANUAL.md#refresh-and-play-offline).

## Restore a USB recovery backup

A full USB recovery image returns this individual dial to the firmware, characters and settings it held when the backup was taken. Later play changes are lost when you restore that snapshot.

For a full recovery, use Espressif’s `esptool` 5 with the same physical dial and its own 16 MiB recovery file. In the commands below, replace `PORT` with the dial’s serial port and `BACKUP.bin` with the saved file. Close the browser’s USB connection first. Run `read-mac` and match the chip address to the one recorded with your backup before writing.

```sh
esptool --chip esp32s3 --port PORT --no-stub read-mac
esptool --chip esp32s3 --port PORT --no-stub --after no-reset write-flash 0x0 BACKUP.bin
esptool --chip esp32s3 --port PORT --no-stub --after hard-reset verify-flash 0x0 BACKUP.bin
```
