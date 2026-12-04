# The Ferryman’s Wager

“Beat twenty and the map’s yours.” A player flicks the Questwheel, rolls twenty-one and wins the ferryman’s map. The map’s curled edge catches on the tabletop as he slides it over.

## Render the film

Open [The-Ferrymans-Wager.blend](The-Ferrymans-Wager.blend) in Blender 5.2.2 LTS and choose **Render → Render Animation**. From this directory, run `blender -b The-Ferrymans-Wager.blend -a`. The active **Film • The Ferryman’s Wager** scene writes a 19-second vertical movie with stereo AAC sound under `renders/` (1080 × 1920, 24 fps, frames 1–456). The scene contains its four textures and eight lossless audio files. [English captions](captions.vtt) accompany the cut.

## Direct the scene

Open the Film scene’s picture strip to find the five cameras, brass coins, chart, candle and Questwheel. Rotate **Encoder • animate local Z** to change the flick. Move **Bracken Ferry • wager map** to change the slide. The ring turns from rest near frame 212 and settles at frame 247. The map starts moving around frame 359 and reaches the other side by frame 425. The wick, emissive volume, and Geometry Nodes flame and smoke particles render together in Eevee. The lamps light the set, while soft contact shading in the walnut material follows the dial, candlestick and coins. This avoids the intermittent shadow-map flashes in the earlier render.

The **Sound edit • dialogue and foley** scene contains the five individual voice takes, ring and paper effects, and room ambience. The Film scene uses the mastered stereo mix. Charon voices the ferryman and Aoede voices the player through Gemini.

The selected dice and final result come from the Questwheel guide. The in-between roll is animated from the firmware’s dice artwork and timing. The dice pool is 3d6 + 1d8.
