# Questwheel

Play your fifth-edition D&D character on a **Waveshare ESP32-S3-Knob-Touch-LCD-1.8**. Open your portrait to roll Arcana, cast a spell using your own slots, or drink a potion from your pack. Play offline in English, Italian or Spanish.

![Eldritch Blast on the dial showing the character’s attack bonus, two beams and no slot cost](docs/screens/guide/eldritch-blast.png)

**Getting started.** In Phone setup or USB Setup, import a Questwheel character file or paste a public D&D Beyond character link. The dial needs internet access only for the D&D Beyond import. Once saved, the character plays offline. Inventory and other changes you make at the table stay on your dial.

Questwheel supports selected 2014 and 2024 rules, including characters that use both editions. If you bookmarked the former D&D Companion site, use the Questwheel links below.

- [Current player guide, release highlights and installation](https://colombod.github.io/questwheel/) · [Firmware downloads](https://github.com/colombod/questwheel/releases/latest)
- [Supported rules and features](https://colombod.github.io/questwheel/#rules) · [Request a player feature](https://github.com/colombod/questwheel/issues/new/?template=player-feature.yml)
- [Reference device and where to buy it](https://colombod.github.io/questwheel/#hardware) · [Suggest another device for a port](https://github.com/colombod/questwheel/issues/new/?template=hardware-port.yml)

[Create or edit a character file in the browser](https://colombod.github.io/questwheel/usb/character.html) and save it on your computer or phone. Choose **Your characters → Import character file** in setup to load it onto the dial. [Offline setup and examples](docs/LOCAL-CHARACTERS.md)

## Develop for the dial

Build the firmware and run the proofs and simulated dials with Docker Compose on macOS, Windows or Linux. [Docker development guide](docs/DOCKER.md)

From the root of your Questwheel checkout, install the Waveshare board skill for your coding agent:

```sh
npx skills add colombod/esp32-skills --skill waveshare-esp32-s3-knob-touch-lcd-1-8
```

The skill covers USB-C orientation, round-screen input, flash backups and on-device verification. Then follow the build guide for Questwheel’s firmware toolchain. [Waveshare board skill](https://github.com/colombod/esp32-skills/tree/main/skills/waveshare-esp32-s3-knob-touch-lcd-1-8) · [Build from source](docs/PICKER.md#build)

For firmware design work, also install the embedded design proofs skill.

```sh
npx skills add colombod/esp32-skills --skill embedded-design-proofs
```

For example, when designing the saved-party picker, we use Lean to prove that turning the wheel any number of times preserves the active party until the player confirms a switch. The follow-up dial test is to cut power before and after confirmation and check which party reopens. [Skill and verification workflow](https://github.com/colombod/esp32-skills/tree/main/skills/embedded-design-proofs) · [Runnable Lean example](https://github.com/colombod/esp32-skills/blob/main/skills/embedded-design-proofs/examples/Selection.lean)

Questwheel is an independent fan project. It is not affiliated with or endorsed by Wizards of the Coast. The firmware is MIT licensed.
