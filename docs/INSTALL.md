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
2. For the official 0.1.10 build, select **Install 0.1.11**. Keep the cable connected until the installer verifies the restarted dial. The update writes the inactive firmware slot and preserves the character files and Wi-Fi settings.
3. Open **Firmware** from the dial’s top status arc and compare the build ID. Open a character and refresh its sheet to load martial actions. The first martial save uses the launch format.

This is a one-way USB update. An older dial checking over Wi-Fi shows **USB update required**. A factory dial starts directly on 0.1.11. On 0.1.11, a Wi-Fi check reports the current version.

## Restore a USB recovery backup

A full USB recovery image returns this individual dial to the firmware, characters and settings it held when the backup was taken. Later play changes are lost when you restore that snapshot.

For a full recovery, use Espressif’s `esptool` 5 with the same physical dial and its own 16 MiB recovery file. In the commands below, replace `PORT` with the dial’s serial port and `BACKUP.bin` with the saved file. Close the browser’s USB connection first. Run `read-mac` and match the chip address to the one recorded with your backup before writing.

```sh
esptool --chip esp32s3 --port PORT --no-stub read-mac
esptool --chip esp32s3 --port PORT --no-stub --after no-reset write-flash 0x0 BACKUP.bin
esptool --chip esp32s3 --port PORT --no-stub --after hard-reset verify-flash 0x0 BACKUP.bin
```
