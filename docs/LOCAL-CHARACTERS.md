# Create, import and share a local character

Open **Your characters** in Phone setup or desktop USB Setup to create, import, edit or export a character file. You can keep local characters and characters from public D&D Beyond links together on the same dial.

## Make a file before connecting the dial

Open the [web character editor](https://colombod.github.io/questwheel/usb/character.html) in a browser. Fill in the sheet or choose **Open character file** to edit an existing Questwheel JSON file. Choose **Download character file** and keep the `.questwheel.json` file in Downloads or Files. The editor works without a connected dial or a D&D Beyond account. On iPhone, keep a downloaded copy in Files before joining the dial’s network.

![Standalone web editor with Willow Star’s ability scores and the Download character file button.](screens/guide/web-character-editor.webp)

| To load a character onto the dial | In **Your characters** on USB Setup or Phone setup |
| --- | --- |
| Use the file you saved | Choose **Import character file**, open the JSON file, review the values and choose **Save character**. |
| Use a character on D&D Beyond | Connect the dial to table Wi-Fi. Choose **Import from D&D Beyond**, paste the public share link and choose **Add to dial**. |

In the file preview, **Character artwork** lets you select and crop a portrait, a background or both before saving. Choose **Reframe portrait** or **Reframe background** to adjust a picture you just selected. To readjust the saved framing later from either setup screen, expand the character under **Your characters** on the phone or USB. Exporting a character JSON gives you its sheet values. The full player-data backup includes its saved pictures.

## Convert a public sheet for offline use

From a checkout with the pinned ArduinoJson 7.4.2 headers and a C++17 compiler, run:

```sh
python3 tools/convert_beyond.py 'https://www.dndbeyond.com/characters/CHARACTER_ID' copy.questwheel.json --name 'My alternate character'
```

You can also pass a locally saved character-service JSON response as the first argument. The converter uses the firmware’s sheet importer and checks the output with its portable-file validator. It prints entries to review when a roll, action or spell cannot be represented. Import the resulting file in Phone setup or USB Setup. The dial assigns the copy its own identity.

The copy carries base roll totals, supported attacks, spell names and levels, regular slot maximums and representable counters. Pact slots appear as separate manual counters in Pack. Resolve conditional bonuses, spell effects, equipment changes and resource recovery at the table. The sheet starts a fresh play session. To move live HP, inventory changes, Undo and artwork, use the USB player-data backup.

## Play from values on your sheet

On the new setup form, enter a name, level, maximum HP and six ability scores. Open **Check and save totals** to enter a skill, ability check or save as a final modifier. A blank uses the ability modifier. For example, Strength 16 gives +3 on a Strength check. Entering +5 for Athletics makes an Athletics roll use +5.

Use **Attacks** for names, final attack bonuses and damage dice. **Spells** accepts names and levels. Enter your available slot maximums once. In play, casting from a numbered slot spends it and Undo can reverse that transaction. You resolve spell effects at the table. Open **Pack** to spend a named limited-use resource or adjust its count after a rest.

![USB character editor showing the starting values for Mira Fen.](screens/guide/local-character-editor.png)

| In the spellbook | During play |
| --- | --- |
| ![On-dial cast preview for Lantern veil, with four level 1 slots available.](screens/guide/local-character-cast.png) | ![On-dial Health page with 16 of 19 hit points after damage.](screens/guide/local-character-hp.png) |

## Exchange a character file

Export from the character’s row. Open **Import character file** to create a separate character, or open **Edit character → Load character file** to preview a replacement for that local character. Choose **Save character** to commit it. If another setup window saved an edit first, reopen the character before making another change.

The portable JSON describes starting values. The dial assigns the character’s storage ID when adding it. A full USB player-data export also saves current HP, spent slots, inventory changes, Undo, artwork, and device settings. Use that recovery path to move a play session through a firmware upgrade.

| Version 1 field | Accepted value |
| --- | --- |
| `format`, `version` | `"questwheel.character"`, integer `1` |
| `name`, `class`, `level`, `maxHP` | Name, optional class label, level 1–20 and maximum HP 1–9999 |
| `scores` | Six integers 1–30 in STR, DEX, CON, INT, WIS, CHA order |
| `modifiers` | Optional final totals keyed by skill slug, such as `sleight-of-hand`, or ability and roll, such as `wisdom-save` and `strength-check` |
| `attacks` | Up to 12 entries with `name`, integer `toHit`, and one `damage` expression such as `1d8+3` |
| `slots`, `spells` | Up to nine slot counts, starting at level 1. Up to 24 named spells with `level` 0–9 |
| `resources` | Up to ten counters with a stable integer `id` 1–65535, `name`, and starting `uses`. Keep the ID when renaming a counter |
| Optional extensions | Unknown top-level fields travel with the file. The compact JSON budget is 3,500 bytes per character |

[Example martial character](../tools/test_support/local-characters/martial.json) · [Example spellcaster](../tools/test_support/local-characters/caster.json)

## What was tested on the Waveshare dial

Using Chrome on macOS over USB, we switched off the dial’s Wi-Fi, created a fighter in the form and imported a wizard from JSON. The normal development build kept a previously linked character in the same picker. We repeated the create and play flow on a build compiled with `python3 tools/build_picker.py --offline-test`. Its Setup hid the Beyond import action.

On both builds the fighter rolled Athletics and a weapon attack at +5. The wizard rolled a Wisdom save at +3, took 3 damage (19 → 16 HP), and cast a spell (4 → 3 first-level slots). Renaming the wizard and restarting the board preserved the character ID, HP and spent slot. The saved Undo returned the slot after restart.

The browser exported the same JSON values it had imported, including an unknown extension. The dial rejected an invalid HP value and a stale replacement. In **Edit character**, an invalid replacement kept the saved entry and a corrected export could be loaded into the same character. The board also accepted a portable file over 3 KB for validation. These physical checks used desktop USB Setup. On an iPhone, we also imported the Ember Vale fixture from Files through Phone setup. USB readback matched every field. Both original character entries remained after deleting the test character.
