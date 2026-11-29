# Install or update Companion 0.1.11

On the Waveshare ESP32-S3-Knob-Touch-LCD-1.8, tap the top status arc and open **Firmware** to see your version and build ID. The launch build is **fe8370202**.

## First install over USB

A factory dial installs the latest stable player release, even when you open the installer from an older manual. The installer shows the exact version before it writes.

1. Open the [USB installer](https://colombod.github.io/dnd-companion/usb/index.html) in desktop Chrome or Edge and connect a USB data cable. Choose **Choose dial**. With several Espressif devices attached, unplug only the dial and select the port that returns. If the checker sees the other processor, flip the plug **at the dial**.
2. After the checker identifies the Waveshare factory demo, choose **Save recovery backup**. Choose a new file on your computer. The installer saves all 16 MiB and reopens that file to verify it. If your browser uses Downloads instead, select the downloaded file when prompted. Keep the verified backup for recovery.
3. Choose **Install Companion** for the version shown. Keep the cable connected until the installer confirms the same version and its build ID. Open **USB setup** or scan the two phone setup QR codes on the dial to add your character.

![USB cable orientation at the Waveshare dial](screens/guide/usb-check.png)

## Update a Companion 0.1.10 dial

1. Connect the dial and open the [USB installer](https://colombod.github.io/dnd-companion/usb/index.html). Select **Choose dial** and check the reported version and build. Use **Pulse this dial** to identify it if several units are connected.
2. In **Player data**, choose a file password, repeat it, then select **Export player data**. The installer verifies the saved copy and unlocks **Install 0.1.11**. Select it. Keep the cable connected until the installer verifies the restarted dial. The update writes the inactive firmware slot and preserves the character files and Wi-Fi settings.
3. Open **Firmware** from the dial’s top status arc and compare the build ID. Open a character and refresh its sheet to load martial actions. The first martial save uses the launch format.

This is a one-way USB update. An older dial checking over Wi-Fi shows **USB update required**. A factory dial starts directly on 0.1.11. On 0.1.11, a Wi-Fi check reports the current version.

## Export or import player data

Connect the dial to desktop Chrome or Edge and open the [USB installer and data utility](https://colombod.github.io/dnd-companion/usb/index.html#player-data). Choose the dial’s port. **Pulse this dial** helps identify it when several are connected.

![Desktop USB utility showing the password fields, Export player data and the import controls](screens/guide/player-data.png)

1. **Export.** Enter and repeat a password of at least eight characters. Select **Export player data** and choose a new file. Keep the dial connected while two independent USB reads are checked. The browser reopens and verifies the saved copy. If your browser downloads it instead, select that same file when prompted. Keep the password separately. It cannot be reset.
2. **Preview.** For an import, first export the current dial to a separate file. Open **Import a saved export**, enter the original file’s password, choose its `.dialdata` file and select **Preview import**. Check the date, dial identifier, source firmware and destination firmware. An import replaces the full saved state on that dial.
3. **Restore or migrate.** Confirm the replacement or migration. The utility writes the changed data, verifies it, then checks the restarted dial and roster. Open a character and check Pack, artwork and Wi-Fi.

The encrypted file includes cached characters and books, artwork, local inventory, HP, rolls, Undo and device settings including Wi-Fi credentials. It stays on your computer. The firmware stays installed. Exports are bound to the same physical dial. The utility supports restores on the official **0.1.10** and **0.1.11** builds and one-way imports from 0.1.10 onto 0.1.11. On that route the new firmware reads the older session and converts it the next time you save an action.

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
