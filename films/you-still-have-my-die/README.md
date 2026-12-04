# You Still Have My Die

Milo recognizes the nine on Orphen’s death save. The table falls quiet. His bardic die is still on Orphen’s sheet.

![Orphen’s dial on Milo’s table](opening.jpg)

Open [You-Still-Have-My-Die.blend](You-Still-Have-My-Die.blend) in Blender 5.2.2 LTS and choose **Render → Render Animation**. From this directory, `blender -b You-Still-Have-My-Die.blend -a` renders the 27-second portrait film under `renders/` with stereo AAC sound. The film runs at 1080 × 1920, 24 fps, frames 1–648. [English captions](captions.vtt) accompany the cut.

## Direct the scene

**Film • You Still Have My Die** contains the finished camera edit and the mastered stereo mix. The markers include the held nine, the two pips, the eleven and the recorded save. **Table • Orphen’s death save** contains the milled encoder, Milo’s miniature from *Five Verses*, the six-sided die with its individual pip inlays, and four cameras. The ring, die and cameras have editable keyframes. **Sound edit • The last death save** separates the three performances and tabletop effects. Mira uses Charon, Orphen’s player uses Orus, and Milo reprises Puck from *Five Verses*. Speech was synthesized with Gemini via Stories. The images and audio are packed.

| Time | Picture and sound |
| --- | --- |
| 0:00 | Two successes, two failures. Mira calls Orphen’s turn. |
| 0:06.17 | The d20 settles on nine. Leave room after the player says it. |
| 0:10.38 | Milo speaks over the held result. Reveal the saved d6 after his line. |
| 0:13.34 | Follow the amber die until its two pips settle. |
| 0:16.28 | The dial shows **9 +2 = 11** and **Success**. |
| 0:18.94 | Record the roll. The dial reports **Stable**, then **0 / 32 HP**. |
| 0:22.45 | Return to Milo for the player’s answer and the lute. |

The on-dial images are native host captures of the [v0.1.17 health interface](https://github.com/colombod/questwheel/blob/v0.1.17/firmware/Companion/health_ui.cpp). The fixture uses a previously received 2024 Bardic Inspiration d6 and supplies the two scripted dice outcomes. The firmware spends the effect, calculates the total, and records the third success. Orphen stays unconscious at zero. The physical amber die visualizes Milo’s gift. [Released player guide](https://colombod.github.io/questwheel/guide/v0.1.17/index.html#received-roll-effects)
