# Burnout 3 native 1.5.2 (release notes)

The road reflects the world: **ROAD REFLECTIONS** mirrors the cars, signs and lights in the tarmac, faint on a dry road
and a rippled mirror in the rain. Night mode (still experimental) lights the road as far as its lamps reach, loses its
distant haze, and can give the cars shadows under the street lamps. **PS2 ORIGINAL** comes closer to the console, with the
PS2's own dithered picture, distant textures and car reflection map. The game takes noticeably less work per frame
(about a quarter less on a Windows PC), and plays exactly the same. Traffic shows further down the road, the cars keep
their full detail at any distance, and the race starts smoothly from its first second. The launcher can download the HD
texture pack for you, uninstall mods and show what's new in each release.

## Fixed

- **A file copied into your game folder is found without restarting the launcher.** On a USB stick or SD card
  (FAT32 / exFAT) or a Mac drive, a file copied into the game folder while the launcher was open (an imported language,
  a car pack's file) could stay unseen until the launcher was started again; it now looks again when a file is missing.
- **Two copies of the game on one user folder no longer get in each other's way** when they prepare an imported
  language's text: each writes its own temporary file.
- **Custom cars with modded game files.** When your game files come with a car pack's own car list that is (nearly)
  full, only the first car of each CUSTOM page showed: the others had a "?" instead of their picture and could not be
  raced. Each page now makes room for its own cars while it is shown or raced, and puts the game's list back after.
  **Game Data** says how full the game's car list is.

## New

- **ROAD REFLECTIONS** (SETTINGS > GRAPHICS > WORLD: Off, Low or High; **High** by default, Off in the LOW and PS2
  ORIGINAL presets). The road mirrors the cars, the signs, the scenery and the sky: a faint, soft hint on a dry road, a
  rippled mirror with puddles in the rain, and at night every lamp, lit sign, window, headlight and tail light drawn on
  the road as the long streak of a wet street. An oncoming car's headlights make a streak, not a blinding patch, and
  crash sparks stay out of the reflection. It is drawn only: the game plays the same. It costs about half a millisecond
  a frame on a fast graphics card at 3440 x 1440.
- **The PS2's look, setting by setting** (issue #24). Three new rows, each off by default and each set by the **PS2
  ORIGINAL** preset:
  - **OUTPUT** (SETTINGS > GRAPHICS > IMAGE: PC or PS2): PS2 shows the picture as the console did, in 15-bit colour
    with the game's own rotating dither.
  - **DISTANT TEXTURES** (SETTINGS > GRAPHICS > IMAGE: PC or PS2): PS2 picks the track's texture detail by distance as
    the console's graphics chip does, with the game's own settings for it.
  - **REFLECTION MAP** (SETTINGS > CAR > CAR LOOK: PC or PS2): PS2 draws the cars' reflections from the game's own
    reflection picture, the way the console does.

  They were checked against the console's picture. If you were already on PS2 ORIGINAL, pick it again to take them.
- **Uninstall mods** from the launcher's **Mods** page or **Get Mods**: it asks first, and removes only that mod's own
  folder.
- **What's new** (the launcher): this version's release notes, a newer release's notes when an update is offered, and
  every earlier release's notes below them, newest first. It doesn't open by itself: an orange dot on its entry shows
  there is something new to read.
- **The Blender add-on in a folder of its own** in every package (Windows, Linux and inside the Mac app), with a short
  README: install the zip from Blender's preferences, without unzipping it.

## Changed

- **Traffic further down the road.** **TRAFFIC DISTANCE** (SETTINGS > GRAPHICS > WORLD: Game or Far; **Far** by default):
  the traffic ahead is drawn out to about 500 m, fading in at the far end, instead of appearing at 275 m as in the
  original. Drawn only: the traffic itself is the game's. The LOW, MEDIUM and PS2 ORIGINAL presets keep the game's 275 m.
- **Up to 2000 custom cars** (CUSTOM, CUSTOM 2, ...: 106 pages of 19).
- **Cars at full detail at any distance.** **CAR DETAIL** (SETTINGS > CAR > CAR LOOK) is now **Highest** by default: the
  cars and the traffic no longer switch to simpler models as they get further away. The LOW, MEDIUM and PS2 ORIGINAL
  presets keep the game's. When you update, CAR DETAIL is switched to Highest once (unless you play on the LOW, MEDIUM
  or PS2 ORIGINAL preset); set it back to Game if you prefer, and that choice is kept.

## Night (experimental)

- **Street-lamp light as far as the lamps reach.** The pools of light under distant street lamps no longer fill in as
  you get close: they are drawn out to 700 m (fading in from 450 m), up to 384 lamps at once on HIGH, and the other
  cars' headlight beams reach 250 m. Being fixed since 1.5.0's known limits.
- **No haze in the distance at night.** The night sky's glow near the horizon no longer greys out the far scenery.
- **LAMP SHADOWS** (SETTINGS > GRAPHICS > LIGHTING, shown with EXTRAS > NIGHT: Off, Low or High; Off by default): the
  cars cast shadows in the street lamps' pools, one for each lamp, and with PROP SHADOWS on the lamp posts, signs and
  barriers do too. Drawn only.
- **HEADLIGHT BEAMS** (SETTINGS > GRAPHICS > LIGHTING, shown with EXTRAS > NIGHT: Classic or Shaped; **Classic** by
  default): **Shaped** gives the headlights a real low beam's shape: a level top edge, a bright patch on the road well
  ahead and a wide, soft spread over the lanes and the kerbs, reaching further down the road than the round Classic pool.
  Drawn only.
- **LAMP HAZE** (SETTINGS > GRAPHICS > LIGHTING, shown with EXTRAS > NIGHT: Off, Low or High; **Off** by default): the air
  glows softly round the street lamps at night, a halo round each lamp and, in the rain, a cone of light down to the
  road. Drawn only.

## Performance

The game's own work per frame is about a quarter lower than in 1.5.1, and the game plays exactly the same: every change
below was checked to give bit-for-bit the same results. (Issue #15.) Measured on a Windows desktop PC, 1.5.1 and 1.5.2 in
turn, the same race four times each: the game's work per frame went from 4.4 ms to 3.2 ms on average (26 % less) and
from 7.4 ms to 5.6 ms in its slowest moments (the slowest 1 % of frames, 24 % less). Held to 4 processor threads, as on a
slower PC (one run each), it went from 4.0 ms to 2.8 ms (30 % less).

- **Windows:** about a tenth less work per frame, much of it time the game spent in Windows itself (memory
  allocations, waits and copies), now done by the port's own code.
- **The game's vector programs** (the PS2's vector unit, which the game uses for collisions and for drawing the track,
  the cars and the traffic) take about a third less time, on PCs and on Macs with Apple silicon.
- **On PCs with 4 or fewer processor threads**, the game's sound is mixed on a thread of its own. The game plays exactly
  the same; the sound comes out one frame (a sixtieth of a second) later.
- **A smoother race start.** With FRAMES IN FLIGHT on Auto (the default), a race no longer starts with a few seconds of
  a lower frame rate on a busy screen: Auto now decides within the race's first second, and the next race starts where
  the last one ended up.

## Launcher

- **Get the HD pack from the launcher.** **HD Textures > Get the HD pack > Download and install** downloads Panda_Venom's
  HD texture pack (about 950 MB, from github.com/u0rhs/burnout3-hd-pack), checks it, unpacks it and picks it as your HD
  texture pack. A stopped download continues where it left off; **Change folder...** picks where the pack goes.

## Known limits

- **Night and rain are experimental:** still being finished, so expect bugs: it isn't perfect yet. Feedback,
  suggestions and help with night mode are very welcome.
- **The Signature Takedown's flash** is still being looked into. (Issue #17.)
- **Races with 6 or 7 rivals:** the 6th and 7th rival drive the same cars as two of the others, in another paint, and
  start behind the grid. Single Event Race only.
- **DRIVER LABELS:** on the US disc the rivals are named DRIVER1 to DRIVER5, as the game names them.
- **Manual gears:** first and reverse still come by themselves from neutral, and the game picks the gear when your car
  is put back on the road.
- **Windows, TRIGGER RUMBLE:** it changes how the game reads controllers. If a controller behaves differently with it
  on, turn it off and tell us.

## Coming in a later update

- **Night and rain**, finished and faster.
- **Online play.**

## Thanks

1.5.1's custom car pack import fixes and its credit to Zezacle (the mods made for this port and a video about the
project) are part of this release too: see [notes-1.5.1.md](notes-1.5.1.md). The README's Acknowledgements and the
launcher's Credits name everyone whose work and ideas the port builds on.

## Issues closed

- **#24** Closer to the PS2's look: the console's dithered picture, distant textures and car reflection map.

Improved: **#15** Frame rate and stutter with lots on screen (less work per frame on every PC).
