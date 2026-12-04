# Five Verses

Milo is down. His last healing potion inspired a five-verse tribute to the player who supplied it. She gives him another. He gets back to his feet and sings her the start of a new one.

## Render the film

Open [Five-Verses.blend](Five-Verses.blend) in Blender 5.2.2 LTS and choose **Render → Render Animation**. The active **Film • Five Verses** scene writes a 40-second vertical movie with stereo AAC sound under `renders/` (1080 × 1920, 24 fps, frames 1–960). From this directory, run `blender -b Five-Verses.blend -a`. The file contains its seven textures and four lossless audio tracks. The saved Cycles configuration supports CPU rendering. [English captions](captions.vtt) accompany the cut.

## Direct the scene

**Picture • Five Verses** follows a single animated camera and its point of interest. It starts on the fallen bard, moves to the dial as the player chooses **Give to ally**, follows the sliding potion and settles on Milo for the song and the reply. The receipt appears at 0:16, the coaster arrives at 0:22.5 and the music begins at 0:26. The cork comes loose on “Drink.”

**Sound edit • players and table** holds separate lossless player, bard, and foley/music tracks. The active Film scene plays the finished stereo mix. Aoede voices the player. Puck voices Milo, including his sung couplet. Both performances were synthesized with Gemini through Stories. The lute, cork and tabletop sounds were synthesized for the film.

## Reuse the props

In another Blender file, use **File → Append → Five-Verses.blend → Collection**.

| Asset | Animation |
| --- | --- |
| Milo Wren • bard miniature | Cloaked musician with a shoulder-slung lute. His base rocks onto the felt as he gets up. |
| Healing potion • sliding coaster | The coaster carries the vial. The meniscus, stopper and glass have separate motion. |
| Questwheel • potion transaction | The encoder rotates around a fixed display with five packed firmware screen states. |

The display images came from running the [firmware’s pack flow](../../firmware/Companion/pack_ui.cpp) on a host with three healing potions. The player selects **Give to ally** and confirms **Roll & use**. The receipt shows **4 HP** and **2 in pack**.
