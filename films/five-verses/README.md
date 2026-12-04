# Five Verses

A 24-second tabletop comedy for Questwheel. A bard on the floor still finds the breath to correct the number of verses in his song. One healing potion later, he starts another.

## Render the film

Open [Five-Verses.blend](Five-Verses.blend) in Blender 5.2.2 LTS and choose **Render → Render Animation**. The active **Film • Five Verses** scene exports a vertical 1080 × 1920 H.264 movie with stereo AAC sound. Frames 1 through 576 run at 24 fps. From this directory, the equivalent command is `blender -b Five-Verses.blend -a`. Blender writes the movie under `renders/`.

The scene contains its seven textures and four lossless audio tracks. The saved Cycles configuration supports CPU rendering. A configured Cycles GPU can accelerate the picture scene.

## Edit or reuse a shot

| Scene or collection | Contents |
| --- | --- |
| Film • Five Verses | The live camera sequence and mastered stereo sound, with dialogue and action markers. |
| Picture • Five Verses | The five camera setups, screen changes, moving coaster and bard animation. |
| Sound edit • players and table | Separate player, bard and effects tracks for retiming or remixing. |
| Milo Wren • bard miniature | Cloaked musician, feathered cap, shoulder strap, six-string lute and recovery animation. |
| Healing potion • sliding coaster | Glass vial, liquid, cork and turned coaster. The coaster controls travel across the table. |
| Questwheel • potion transaction | The blue encoder, fixed display and five firmware screen states. |

To reuse a prop in another production, choose **File → Append**, open this blend, choose **Collection** and select the named asset. [English captions](captions.vtt) accompany the finished cut.

## Performance and product capture

The opening uses a separate voice for each player. Aoede plays the giver and Puck plays the bard, both synthesized with Gemini through Stories. The lute, tabletop and glass sounds were designed for the shot.

The display images came from executing the [firmware pack flow](../../firmware/Companion/pack_ui.cpp) on a host with a fictional inventory of three healing potions. The player selects **Give to ally**, confirms **Roll & use** and receives **4 HP** with **2 in pack**. The spoken heal matches that receipt. The tabletop, actors’ props and product exterior are Blender animation.
