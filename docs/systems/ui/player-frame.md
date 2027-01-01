# The status bar, the player frame and the breath meter

Where each version shows the player's name, hit points, mana, portrait and breath.

Part of [the UI](README.md), which lists the other pages on the subject.

## The status bar of the Collector's Edition

The Collector's Edition draws this of a player at the top left of the screen (1.5C
`00438ba0`), in this order and in pixels from that corner:

| What | Art, of `interface/` | Where |
|---|---|---|
| The background | `PCStatusBarV2_02_OFF.bmp`, 185 × 78, green where it shows nothing | 0, 0 |
| The portrait | `Portrait/Port_PC%02d.bmp`, 35 × 48, green where it shows nothing | 6, 6 |
| The name, cut to the first characters that fit in 122 pixels (1.5C `00460260`) | The [font of slot 13](../../formats/fonts.md#how-the-game-loads-and-draws-the-bitmap-fonts), `DAKFNT12`, in the colours of its palette | Centred on 114, at 6 down |
| The bar of the hit points | One of the 41 bitmaps `Bar_HAnim_v2/Bar_HAnim%04d.bmp`, 128 × 8, numbered from 0 | 47, 26 |
| The bar of the experience | One of the 17 bitmaps `Bar_XPAnim_v2/Bar_XPAnim%04d.bmp`, 128 × 8, numbered from 0 | 47, 39 |
| A drop, while the level of the player's [poison](../statuses.md#poison) is above 0 | `StatusIcons/PoisonDrop.bmp`, 15 × 15, green where it shows nothing | 157, 30 |

- **The portrait has the number of the body type** that the player got when it was made
  (1.5C `004d7e90`): there is one bitmap for each race and sex of the player, nine in all.
- **The name starts at 114 less half of its width**, the half rounded down (1.5C `00460220`,
  `004603f0`). The game asks for colour 15 of the text, which changes nothing in a font
  whose glyphs have colours of their own.
- **A bar shows the left of its bitmap**, as many columns as it is filled and two more. The
  bar of the hit points is filled by the hit points times 124 over the most that the player
  can have, rounded down and 124 at most. A bar that is filled by nothing is not drawn at
  all, so the least that shows is 3 columns.
- **The bar of the experience** is filled the same way by how far the experience of the
  player is from the total of its level to the total of the next level (1.5C `004eaf20`).
  The level of a player rises only when the page of the character opens, so the bar stays
  full until then.
- **Both bars are animations.** Every 76 ms, and not before the frame of the screen is over,
  each goes on to its next bitmap, and to the first after the last.
- **Before all that the game clears the rectangle of the background** (1.5C `0048b850`), unless a
  page is open (the global at 1.5C `0077b488`), and records the rectangle (1.5C `0040fd60`). It
  fills it with colour 0x74 of its palette, a violet of 171, 0, 255 in `deep6.pal`, which the copy to
  the screen skips (1.5C `0040f840`).
- A Steam install has all of this art.
- **The Collector's Edition shows neither the breath nor the death of a player** on its
  interface. No routine that draws reads the breath of a creature.

## The player frame of Steam

Steam shows the player character in a frame at the top left of the screen (steam
`00503a90`). Its pieces are records of the texture
`interface_DL2012/CharMap_DL2012_GUI_V07_RM.bmp`, 512 × 512 with an alpha channel, each
moved by 12 across and 16 down from the place of its record. In the order in which they
are drawn, and in pixels of [the layout](drawing.md#how-large-it-is-on-the-screen), which is kept at
the left of a wider screen:

| What | Record | In the texture | Where |
|---|---|---|---|
| The portrait | | A texture of 128 × 128 that the game renders the model of the player into (steam `00505010`): 67 × 67 from 31, 46, through the round mask of record 78, 67 × 67 at 330, 75 | 23, 46 |
| [The breath](#the-breath-meter-of-steam) | | | Over the portrait |
| The frame | 71 | 275 × 121 at 9, 5 | 12, 16 |
| The bar of the hit points | 72 | 152 × 10 at 328, 41 | 113, 70 |
| The bar of the mana | 73 | 152 × 10 at 328, 55 | 113, 84 |
| The bar of the experience | 143 | 38 × 11 at 328, 158 | 37, 117 |
| A green drop while the player is [poisoned](../statuses.md#the-conditions), then a violet skull while it is afraid | 215, 214 | 13 × 18 at 455, 160, and 17 × 17 at 410, 160 | At 73 down, ending at 259 across. When both show, the skull ends 3 pixels before the drop starts |
| The name | | The [atlas font](../../formats/fonts.md#atlas-fonts) 31, white, at its own size | Centred on 187, on the line at 61 down |
| The level, as a number | | The atlas font 20, white, at its own size | Centred on 54, on the line at 125 down |
| The icon of a class of the player, at 0.66 of its size | | Texture 10, `interface_DL2012/ClassSkill_DL2012_GUI_V08_RM.bmp`, 1,024 × 768 with an alpha channel: 52 × 52 out of a sheet of 42 icons that are 54 apart, seven in a row, from 612, 320 on | 75, 94 |

- **A bar shows the left of its piece**: its width times what the player has over the most
  that it can have, rounded down, and the whole width at most. A bar of less than a pixel
  is not drawn.
- **The bar of the experience** is filled the same way by how far the experience of the
  player is from the total of its level to the total of the next level, both as [the
  screens show them](../character-growth.md) (steam `004fd3b0`) and not as the rules ask for
  them.
- **The two icons go by the conditions 6 and 1 of the creature**, each while its number is
  above 0. They are over the right ends of the bars of the hit points and of the mana.
- **The name has a capital at the start of each word and small letters after it**, whatever
  the player gave it (steam `004a2210`). The letters are A to Z, a to z and the codes from
  0xC0 on, of which those up to 0xDF are the capitals; a small letter is its capital
  plus 0x20. Anything else ends a word, but for an apostrophe inside one.
- **A text starts at its middle less half of its width**, the half rounded down
  (steam `00461680` measures it). Its glyphs stand on the line that is given: the top of
  each is above it by the ascent of the glyph. The name is not cut to the frame.
- **The level is over the bar of the experience**, in the small plate under the portrait.
- **The icon is that of the first class of the player**, unless the player has a third, a
  fourth or a fifth one: the third comes before the fourth, and the fifth before all. A
  class counts when its number is above 0. Class 1 has the first icon of the sheet. The
  game does not check that the player has a class.
- **A piece that is drawn at a part of its size** (steam `004f7b30`) has its place and its
  size rounded as every piece, and that size is then multiplied and cut to a whole number.
  So the icon is 34 pixels square on a screen of 1,280 × 1,024.
- **The frame has a hole where the portrait is**, and the portrait is drawn before it.
- The same routine draws a second frame for another creature, with the records 74 to 77,
  moved by 303 across in place of 12, and a small entry for each other player down the
  left edge, 72 pixels apart, at three quarters of the size.

## The breath meter of Steam

Steam shows the breath of a player character over its portrait in [the player
frame](#the-player-frame-of-steam), after the portrait and before the frame (steam
`00503890`): three rectangles of one colour, a blue of 0, 128, 255 that lets half of what
is under it through. Nothing is drawn while the breath is whole.

- **The routine is given the rectangle of the portrait and an inset**, 8 for the frame of
  the player and 6 for that of another creature.
- **What is spent is counted in whole rows**: the height of the rectangle less what is
  left of the breath times that height over the most, rounded down.
- **The middle rectangle** is narrower than the portrait by the inset on each side, and as
  high as what is spent, from the lower edge up.
- **The two at the sides** are as wide as the inset, at the left and at the right edge.
  They end as far above the lower edge as the inset, and go up as far as the middle one,
  but no nearer to the upper edge than the inset. They are not drawn while the middle one
  is no higher than the inset. So the three fill a rectangle without its corners, which
  the round hole of the frame hides.
- **The routine scales what is scaled already.** It is given the rectangle of the portrait
  in pixels of the screen, and takes it for one of [the layout](drawing.md#how-large-it-is-on-the-screen).
  On a screen of 1,280 × 1,024 that changes nothing. On any other the blue is not where the
  portrait is, the more so the larger the screen: at 3,840 × 2,160 it is twice as wide and
  as high as the portrait, and reaches far to the right of it and below it.

## The portrait on the player frame

The portrait in [the player frame](#the-player-frame-of-steam) is an image that Steam
takes of the creature itself, as it stands in the scene with what it wears (steam
`00505010`). Lengths are in world units, and angles in units of 1,024 to the full turn.

- **When it is taken.** A routine that runs with every frame (steam `0044b950`) takes the
  portrait of a player that has none yet. The routine that builds the model of a creature
  from what it wears (steam `00498fb0`) marks the portrait of that creature as stale, and
  it is taken again two frames after. So the portrait is a still of the player as it stood
  at that moment, and it changes with the gear. That routine also has the player [stand
  anew](../creature-animation.md#a-player-that-is-dressed), so the portrait after a change of
  gear is of a player that has just begun to ease from the pose of its skeleton into
  standing. The portrait of the creature in the second frame is taken whenever that
  creature is another than the last.
- **Where the camera stands** (steam `00504bf0`). From the feet of the creature it is 3,360
  ahead by the heading of the creature, 132 to its left and 1,424 up. The creature is then
  turned to face 60 units to the left of the camera for as long as the portrait takes, and
  has its heading back after. So it is seen from the same side whatever way it faced.
- **What the camera looks at** is the bone `ArrowHead` of the creature's model, or for a
  model without it the bone `HelmBase`, where [a helm](../../formats/tables/attachment-table.md)
  goes. For a model with neither it is the point over the feet at 0.925 of the height of
  the creature. The camera does not roll, and it looks no more than 248 units up or down.
- **The camera is as far from every body.** The lengths are constants that no routine
  writes. As that camera sees it, the head of a human is about 223 units across, which
  the frame shows whole on a screen 1,280 wide. The head of an urgoth is about 433 units
  across with its beard, so the frame shows about half of it. The heads of the dwarf, the
  wylvan, the zaur and the thrall are 270 to 300 units across, and each is cut at its
  edges.
- **One light is all that lights the creature**, in place of those that the game chooses
  for [an object](../model-drawing.md#the-light) (steam `004a4800`). It is 3,360 ahead of the
  feet by the heading that the creature had, and 2,384 up. Its colour is 255, 240, 224 and
  its range 32 times the radius of the creature's bounding sphere. It is a special light,
  so it gives a specular highlight, and [the sums](../model-drawing.md#the-sums) are those of
  the scene under such a light, with the usual factors: those of the player's own
  character.
- **What is drawn.** A square of 128 pixels in the middle of the screen is cleared to
  black, and the creature is drawn there with what it wears and holds: nothing else of the
  scene, and no fog. The view is that of the whole screen, with
  [the zoom](../camera.md#the-two-releases) of 1.3. The square is then copied into a texture
  of 128 × 128, and the frame of the game is drawn over it.
- **The wider the screen, the less the portrait shows.** The focal length of the view is
  the larger side of the screen over 1.3, in pixels, and the square is 128 pixels on any
  screen. On a screen 1,280 wide the 67 pixels that the frame shows are 229 units of the
  creature, a head. On one 1,920 wide they are 152 units, and on one 3,840 wide 76.
- **How the frame draws it** (steam `00414f80`): 67 × 67 pixels of the portrait from 31,
  46 on, filtered linearly, with the colours of the portrait and the alpha of the round
  mask, which is 67 × 67 at 330, 75 of the frame's texture. The alpha of the portrait is
  not used. The second frame shows the pixels from 31, 36 on.

## What the code here does

### The status bar

`ui::StatusBar` (`engine/ui/status_bar.h`) is the part of the Collector's Edition for the
vitals: all that [the game's](#the-status-bar-of-the-collectors-edition) has, as sprites,
scaled by the height of the screen over 600. The game program reads their art from the
install at its start, the portraits of all nine body types with it, and draws them after
the scene and before the plain windows (`Ui::draw`). The font of the name is the one that
[`fonts.odl`](../../formats/fonts.md#what-the-programs-give-the-fonts) has for slot 13, with
its palette.

It shows a game of Steam too, for who asks for it: an install of Steam has its art, and
Steam's rules have all that it shows. It has no place for the mana of Steam. Of the two
totals that Steam has for a level, the bar of the experience goes by the one that the rules
ask for and not by the one that Steam shows, so it is full when the player levels up.

### The player frame

`ui::PlayerFrame` (`engine/ui/player_frame.h`) is the part of Steam for the vitals, and
what a game of Steam has unless the settings ask for another. Of
[the game's](#the-player-frame-of-steam) it has the frame, [the portrait](#the-portrait),
the bars of the hit points, of the mana and of the experience, the two icons, the name, the
level, the icon of the class and [the breath](#the-breath-meter-of-steam), which is the
part of Steam for the role `Breath`. The pieces of the two textures are sprites that are
filtered linearly, each side of a rectangle rounded to a pixel by itself as in the game.
The two [texts](drawing.md#text) are scaled as the pieces and not rounded. The game program reads the
two textures and the two atlas fonts from the install at its start, the fonts with what
[`fonts.odl`](../../formats/fonts.md#what-the-programs-give-the-fonts) has for their numbers.
`PlayerFrame::shown_name` changes the case of the letters that the game knows. A character
past U+00FF counts as a letter of its word and keeps its case. So do ß and ÿ, of which the
game makes one the capital of the other: its fonts show ß for both.

### The portrait

`scene::portrait_of` (`engine/scene/portrait.h`) works out [the
shot](#the-portrait-on-the-player-frame) for a creature: the creature turned and upright,
the camera with its view, and the light as the sums of `level::lighting_by` leave it.
`scene::portrait_pose` gives the pose for the portrait, which is not the pose that the
creature has in the scene: the start of the animation in which it stands at ease, or the
rest pose of a model without that animation.

The camera goes by the head itself. The head is the vertices of the body that the bone
`Bip01 Head`, or a bone under it, moves more than any other bone does, in that pose. What
the body wears is not counted, so a helm does not change the shot. The camera looks from
the side that the game's camera is on, from as far as makes the larger of the head's width
and height half as wide as the portrait, which is about what the game shows of a human on
a screen 1,280 wide. It aims over the middle of the head by as much as puts that middle in
the middle of the 67 × 67 pixels that the frame shows. All nine body types of a player
have that bone. A body without it, or with no vertex on it, gets the game's shot.

`draw_portrait` of `scene::LevelScene` and of `scene::OverworldScene` draws the player alone
by a shot that it is given, with what it wears and holds: `scene::portrait_on` for the player
frame on a screen of a size, with the field of view that the game has on it, and
`scene::figure_in` for [the page of the gear](pages-collectors.md#the-worn-gear) and [Steam's equipment
window](pages-steam.md#the-equipment-window). It is drawn into a target of its own, a
`render::OffscreenTarget` with the colour format of the frames, which gives it back as an image.

`Ui::prepare` of the game program takes each of the two images that a part shows, before the
render pass of a frame: when there is none, when what the scene draws the player dressed by
(`Play::shown_dress`) is no longer what the image was taken of, and when the size of the
screen is another. `PlayerFrame::shown_portrait` cuts the 67 × 67 pixels that the
frame shows out of the portrait and gives each the alpha of the round mask. That is a
texture of its own, which the frame draws as any of its pieces, before them all.

### The custom breath meter

`ui::custom::BreathMeter` (`engine/ui/custom/breath_meter.h`) is a part of this engine's
own, for who asks for it in a game of either version:

```json
"ui": { "parts": { "breath": "custom" } }
```

It is a plate of the Collector's Edition (`interface/HitDamageBarV2.bmp`) at the top of the
screen, in its middle, crowded with bubbles. A bubble has the shape of the one that a
player lets out under water (`efxgfx/bubble.al8`, its alpha alone), in a pale blue. An
install of either version has both files.

- **One bubble for each half second of breath**, 200 at the most and 10 at the least, and
  the plate is as long as its bubbles ask for, 1.5 pixels each: its two ends, and between
  them as much of its middle as is needed, more than once over where the bitmap is too
  short. A player with more than 100 seconds of breath has 200 bubbles that each last
  longer. The longest plate is 318 pixels, which leaves the status bar free on a screen of
  4:3.
- **The bubbles** rest all along the hollow of the plate, each at a height and of a size of
  its own, between 6 and 8.6 pixels. Each floats about its place in a way of its own, up to
  3 pixels along the plate and 1.4 across it, without leaving the hollow.
- **A bubble bursts for each bubble's share of the breath that is spent**, not on the beat
  but at a moment of its own within that share (`BreathMeter::bubbles_left`). The one that
  bursts is the bubble farthest to the right at that moment, wherever it has floated from,
  so none is left at the right of one that bursts. The last one bursts with the last of the
  breath. What bursts is a ring that widens and fades in 0.35 seconds, where the bubble
  floats.
- The breath is taken as it runs, to the fraction of a second, and not in the 4 seconds at
  a time that [the rules](../statuses.md) count.
- **It pulses in red when the breath runs low**: the plate and the bubbles, three times in
  two seconds from 10 seconds on, or from half of the breath of a player that has less
  than 20. Twice as fast once the breath is spent.
- **It comes down** in a fifth of a second when the player goes under water. With the head
  out again the bubbles come back from the left in a third of a second, small at first, and
  the meter fades in 0.6 seconds. Of a player that has drowned it fades as it is, empty.
- It is laid out in the pixels of a screen 600 high and scaled by the height of the screen,
  as the status bar is.

The game program reads the two files and gives them to `BreathMeter::loaded`. `Ui::advance`
tells the meter the breath of the player and the time of each frame, and `Ui::draw` adds
its sprites.
