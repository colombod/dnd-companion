# Install or update Companion 0.1.10

On the Waveshare ESP32-S3-Knob-Touch-LCD-1.8, tap the top status arc and open **Firmware** to see your version and build ID. The public 0.1.10 build is **2cfdf2195**.

## First install over USB

A factory dial installs the latest stable player release, even when you open the installer from an older manual. The installer shows the exact version before it writes.

1. Open the [USB installer](https://colombod.github.io/dnd-companion/usb/index.html) in desktop Chrome or Edge and connect a USB data cable. Choose **Choose dial**. With several Espressif devices attached, unplug only the dial and select the port that returns. If the checker sees the other processor, flip the plug **at the dial**.
2. After the checker identifies the Waveshare factory demo, choose **Save recovery backup**. Choose a new file on your computer. The installer saves all 16 MiB and reopens that file to verify it. If your browser uses Downloads instead, select the downloaded file when prompted. Keep the verified backup for recovery.
3. Choose **Install Companion** for the version shown. Keep the cable connected until the installer confirms the same version and its build ID. Open **USB setup** or scan the two phone setup QR codes on the dial to add your character.

![USB cable orientation at the Waveshare dial](screens/guide/usb-check.png)

## Wi-Fi update and restore

1. Connect to your saved Wi-Fi. Open **Firmware → Check now**. The offer shows **v0.1.10** and **2.53 MiB**. Swipe right to leave, or tap **Install update** to download it.
2. Keep the dial powered until it restarts. Open **Firmware** and check for **v0.1.10 · 2cfdf2195**. Both the new dice tray and each character’s saved dice pool are available on the sheet.
3. To return, tap **Previous firmware**. Check the version shown, then tap **Restore now**. The dial starts its previous app with your saved characters, play state, artwork and networks. A dial that started on 0.1.9 build `c03f52337` returns to that build. **Check now** lets you install 0.1.10 again.

| Decide whether to update | Confirm a return to 0.1.9 |
| --- | --- |
| ![Update available, v0.1.10, 2.53 MiB and Install update on the dial](screens/guide/offer-v010.png) | ![Restore firmware confirmation showing v0.1.9, Keep characters and Wi-Fi, and Restore now](screens/guide/restore-v019.png) |

## Restore a USB recovery backup

**Previous firmware** is the usual way to undo a Wi-Fi update. A full USB recovery image instead returns the entire dial to the moment the backup was taken, including the settings and characters it held then.

For a full recovery, use Espressif’s `esptool` 5 with the same physical dial and its own 16 MiB recovery file. In the commands below, replace `PORT` with the dial’s serial port and `BACKUP.bin` with the saved file. Close the browser’s USB connection first. Run `read-mac` and match the chip address to the one recorded with your backup before writing.

```sh
esptool --chip esp32s3 --port PORT --no-stub read-mac
esptool --chip esp32s3 --port PORT --no-stub --after no-reset write-flash 0x0 BACKUP.bin
esptool --chip esp32s3 --port PORT --no-stub --after hard-reset verify-flash 0x0 BACKUP.bin
```
