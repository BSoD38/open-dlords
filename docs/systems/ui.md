# The UI: its parts and their skins

The two versions of the game have different interfaces. The Collector's Edition has pages
and bars of the size of their bitmaps. The Steam version has an action bar, windows over the
running game, a minimap and a quest log. The engine shows either, and lets the player take
one part from one version and another part from the other.

Only what the player sees has to match the game: which art, where, at what size, and what a
click does. How the two executables draw it is not followed.

## What the two versions have

| | Collector's Edition | Steam version |
|---|---|---|
| Art | `interface/`, `mainmenu/`, `savegfx/`, `compass/`, `multigfx/`: 1,753 bitmaps, all but one of 24 bits, most of them one widget each | The same five folders, and `interface_DL2012/` with 134 bitmaps: 84 backdrops of the scenes, of 24 bits, and 50 others, 38 of them of 32 bits, most with several widgets each |
| Largest | `CharpageBG.bmp`, 800×600, the size of screen that the game starts with | Whole screens of 1280×1024, and backdrops of 1920×1080 beside those of 1280×1024 (`_ws` and `_ns`) |
| Text | The [bitmap fonts](../formats/fonts.md#bitmap-fonts) | The [atlas fonts](../formats/fonts.md#atlas-fonts) of `Fonts/`, and the bitmap fonts in 17 places |
| Where a widget goes | In the code | In tables of the executable and in the code |

- **A Steam install has the art of both.** Of the 1,753 bitmaps of the Collector's Edition,
  1,751 are in the Steam install under the same name with the same bytes. The two others
  are `interface/inventorypage2H.bmp`, in place of which Steam has `inventorypage2J.bmp`, and
  `mainmenu/DL_MAIN.bmp`, which differs. An install of the Collector's Edition has nothing of
  `interface_DL2012/` and no atlas font.
- **Neither version has a file that says where a widget goes.** The Collector's Edition loads
  each bitmap by its name, the pages at startup (1.5C `00446630`), and draws it at numbers
  that are in the code. The Steam executable does not name the pages of the Collector's Edition any
  more: `INVENTORYPAGE2H`, `TALKPAGE_V3`, `STATPAGE_05` and `MAGICHOTMENU06` are not in it.
- **Steam's table of textures** (steam `007881e8`) has 40 records of 12 bytes: the name of
  a bitmap of `interface_DL2012/`, a kind from 0 to 2, and a group from 0 to 2
  (steam `004f72b0`). Of a group other than 0 only one texture is loaded at a time: loading
  another one releases it.
- **After that table come the records of Steam's pieces**, of six numbers each
  (steam `007883c8`): where the top left corner of a piece goes in the layout, across and
  down, and the rectangle of a texture that the piece is, its left, its top, its width and
  its height. A record does not say which texture: the routine that draws a record
  (steam `004f7e00`) is given the texture and how far to move the piece from its place, and
  another one (steam `004f7a40`) is given the six numbers apart, which is how a bar is cut
  short. Both take the place for the top left corner.

### Which pixels show nothing

Both versions have the same three ways, and the same key:

| Way | Collector's Edition | Steam version |
|---|---|---|
| Nothing is transparent | Bitmaps loaded by `004024e0`, at 53 places | Kind 0, read by `004045f0` |
| The pixels of pure green are: red 0, green 255, blue 0 | Bitmaps loaded by `004027e0`, at 85 places, 82 of which name the green | Kind 1, read by `00404760` |
| Each pixel by its fourth byte | | Kind 2, read by `00404940`, of bitmaps of 32 bits |

The Collector's Edition keeps a bitmap in the 16 bits of its screen, where 0 is a pixel that
shows nothing: a pixel that is not of the key and would be 0 becomes 1. Both of its loaders
brighten the colours by the brightness setting, as [the palettes of the
fonts](../formats/fonts.md#palettes) are. Steam's three loaders leave the colours as they are.

### How large it is on the screen

- **The Collector's Edition draws a texel for a pixel**, whatever the size of the screen
  (1.5C `0048bca0`, which copies every pixel that is not 0). Its interface is smaller on a
  larger screen. A piece is placed from an edge of the screen: the page of a conversation
  has its right and lower edges 8 pixels inside those of the screen (1.5C `0043de40`), and
  the status bar of a player starts at the left edge (1.5C `00438ba0`).
- **Steam's interface grows with the screen.** It is laid out on a screen of 1,280 × 1,024,
  which covers an area of the real screen that is as high as the screen and never wider
  than 4:3: its width is the smaller of the screen's width and four thirds of its height.
  The routine that draws a rectangle of a texture (steam `00477930`) is given the middle of
  the rectangle. It multiplies the height and the vertical position by the height of the
  screen over 1024, the width and the horizontal position by the width of the area over
  1280 (steam `00461030`, `00460ef0`), and rounds each to the nearest pixel. One global
  (steam `007ec410`) places the area at the left of a wider screen, −1, in its middle, 0, or
  at its right, 1. The text is [placed the same
  way](../formats/fonts.md#how-the-game-loads-and-draws-them).
- **So Steam's art is its own shape only on a screen of 5:4.** On a screen of 4:3 or wider,
  everything is a fifteenth wider than its bitmap: at 1,920 × 1,080 a texel is 1.125 pixels
  wide and 1.055 high.

### How Steam blends and filters

A rectangle of a texture (steam `00414a40`, with the states of `00413fc0` and `00411250`)
and the glyphs of a text (steam `004156f0`) are drawn alike:

- the alpha of the texture blends it over what is drawn: the source times its alpha, the
  target times one minus that alpha. Pixels of an alpha of 0 are not drawn at all;
- the colour of the texture is multiplied by the colour of the vertices, which is white for
  a rectangle and the colour of the text for a glyph;
- a rectangle is filtered linearly. A text is, unless [its font is not filtered and it is
  drawn at its own size](../formats/fonts.md#how-the-game-loads-and-draws-them);
- the depth is neither tested nor written.

### The status bar of the Collector's Edition

The Collector's Edition draws this of a player at the top left of the screen (1.5C
`00438ba0`), in this order and in pixels from that corner:

| What | Art, of `interface/` | Where |
|---|---|---|
| The background | `PCStatusBarV2_02_OFF.bmp`, 185 × 78, green where it shows nothing | 0, 0 |
| The portrait | `Portrait/Port_PC%02d.bmp`, 35 × 48, green where it shows nothing | 6, 6 |
| The name, cut to the first characters that fit in 122 pixels (1.5C `00460260`) | The [font of slot 13](../formats/fonts.md#how-the-game-loads-and-draws-the-bitmap-fonts), `DAKFNT12`, in the colours of its palette | Centred on 114, at 6 down |
| The bar of the hit points | One of the 41 bitmaps `Bar_HAnim_v2/Bar_HAnim%04d.bmp`, 128 × 8, numbered from 0 | 47, 26 |
| The bar of the experience | One of the 17 bitmaps `Bar_XPAnim_v2/Bar_XPAnim%04d.bmp`, 128 × 8, numbered from 0 | 47, 39 |
| A drop, while the level of the player's [poison](statuses.md#poison) is above 0 | `StatusIcons/PoisonDrop.bmp`, 15 × 15, green where it shows nothing | 157, 30 |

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

### The player frame of Steam

Steam shows the player character in a frame at the top left of the screen (steam
`00503a90`). Its pieces are records of the texture
`interface_DL2012/CharMap_DL2012_GUI_V07_RM.bmp`, 512 × 512 with an alpha channel, each
moved by 12 across and 16 down from the place of its record. In the order in which they
are drawn, and in pixels of [the layout](#how-large-it-is-on-the-screen), which is kept at
the left of a wider screen:

| What | Record | In the texture | Where |
|---|---|---|---|
| The portrait | | A texture of 128 × 128 that the game renders the model of the player into (steam `00505010`): 67 × 67 from 31, 46, through the round mask of record 78, 67 × 67 at 330, 75 | 23, 46 |
| [The breath](#the-breath-meter-of-steam) | | | Over the portrait |
| The frame | 71 | 275 × 121 at 9, 5 | 12, 16 |
| The bar of the hit points | 72 | 152 × 10 at 328, 41 | 113, 70 |
| The bar of the mana | 73 | 152 × 10 at 328, 55 | 113, 84 |
| The bar of the experience | 143 | 38 × 11 at 328, 158 | 37, 117 |
| A green drop while the player is [poisoned](statuses.md#the-conditions), then a violet skull while it is afraid | 215, 214 | 13 × 18 at 455, 160, and 17 × 17 at 410, 160 | At 73 down, ending at 259 across. When both show, the skull ends 3 pixels before the drop starts |
| The name | | The [atlas font](../formats/fonts.md#atlas-fonts) 31, white, at its own size | Centred on 187, on the line at 61 down |
| The level, as a number | | The atlas font 20, white, at its own size | Centred on 54, on the line at 125 down |
| The icon of a class of the player, at 0.66 of its size | | Texture 10, `interface_DL2012/ClassSkill_DL2012_GUI_V08_RM.bmp`, 1,024 × 768 with an alpha channel: 52 × 52 out of a sheet of 42 icons that are 54 apart, seven in a row, from 612, 320 on | 75, 94 |

- **A bar shows the left of its piece**: its width times what the player has over the most
  that it can have, rounded down, and the whole width at most. A bar of less than a pixel
  is not drawn.
- **The bar of the experience** is filled the same way by how far the experience of the
  player is from the total of its level to the total of the next level, both as [the
  screens show them](character-growth.md) (steam `004fd3b0`) and not as the rules ask for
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

### The breath meter of Steam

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
  in pixels of the screen, and takes it for one of [the layout](#how-large-it-is-on-the-screen).
  On a screen of 1,280 × 1,024 that changes nothing. On any other the blue is not where the
  portrait is, the more so the larger the screen: at 3,840 × 2,160 it is twice as wide and
  as high as the portrait, and reaches far to the right of it and below it.

### The portrait on the player frame

The portrait in [the player frame](#the-player-frame-of-steam) is an image that Steam
takes of the creature itself, as it stands in the scene with what it wears (steam
`00505010`). Lengths are in world units, and angles in units of 1,024 to the full turn.

- **When it is taken.** A routine that runs with every frame (steam `0044b950`) takes the
  portrait of a player that has none yet. The routine that builds the model of a creature
  from what it wears (steam `00498fb0`) marks the portrait of that creature as stale, and
  it is taken again two frames after. So the portrait is a still of the player as it stood
  at that moment, and it changes with the gear. That routine also has the player [stand
  anew](creature-animation.md#a-player-that-is-dressed), so the portrait after a change of
  gear is of a player that has just begun to ease from the pose of its skeleton into
  standing. The portrait of the creature in the second frame is taken whenever that
  creature is another than the last.
- **Where the camera stands** (steam `00504bf0`). From the feet of the creature it is 3,360
  ahead by the heading of the creature, 132 to its left and 1,424 up. The creature is then
  turned to face 60 units to the left of the camera for as long as the portrait takes, and
  has its heading back after. So it is seen from the same side whatever way it faced.
- **What the camera looks at** is the bone `ArrowHead` of the creature's model, or for a
  model without it the bone `HelmBase`, where [a helm](../formats/attachment-table.md)
  goes. For a model with neither it is the point over the feet at 0.925 of the height of
  the creature. The camera does not roll, and it looks no more than 248 units up or down.
- **The camera is as far from every body.** The lengths are constants that no routine
  writes. As that camera sees it, the head of a human is about 223 units across, which
  the frame shows whole on a screen 1,280 wide. The head of an urgoth is about 433 units
  across with its beard, so the frame shows about half of it. The heads of the dwarf, the
  wylvan, the zaur and the thrall are 270 to 300 units across, and each is cut at its
  edges.
- **One light is all that lights the creature**, in place of those that the game chooses
  for [an object](model-drawing.md#the-light) (steam `004a4800`). It is 3,360 ahead of the
  feet by the heading that the creature had, and 2,384 up. Its colour is 255, 240, 224 and
  its range 32 times the radius of the creature's bounding sphere. It is a special light,
  so it gives a specular highlight, and [the sums](model-drawing.md#the-sums) are those of
  the scene under such a light, with the usual factors: those of the player's own
  character.
- **What is drawn.** A square of 128 pixels in the middle of the screen is cleared to
  black, and the creature is drawn there with what it wears and holds: nothing else of the
  scene, and no fog. The view is that of the whole screen, with
  [the zoom](camera.md#the-two-releases) of 1.3. The square is then copied into a texture
  of 128 × 128, and the frame of the game is drawn over it.
- **The wider the screen, the less the portrait shows.** The focal length of the view is
  the larger side of the screen over 1.3, in pixels, and the square is 128 pixels on any
  screen. On a screen 1,280 wide the 67 pixels that the frame shows are 229 units of the
  creature, a head. On one 1,920 wide they are 152 units, and on one 3,840 wide 76.
- **How the frame draws it** (steam `00414f80`): 67 × 67 pixels of the portrait from 31,
  46 on, filtered linearly, with the colours of the portrait and the alpha of the round
  mask, which is 67 × 67 at 330, 75 of the frame's texture. The alpha of the portrait is
  not used. The second frame shows the pixels from 31, 36 on.

### The screen of a lock or a trap

Both versions open a screen over the scene when a player character uses a prop with [a
lock or a trap](scene-logic.md#the-screen-of-a-lock-or-a-trap). What the player does on
it, and what comes of it, is written there. Its loop runs the frame of the game as the loop of
a page does (1.5C `004dbb40`, steam `005092a0`), so in both versions, and here, [the creatures
stand still](ui-menus.md#what-stands-still-meanwhile) behind it, in a game alone. The two screens
are not alike:

| | Collector's Edition | Steam version |
|---|---|---|
| Drawn by | 1.5C `0043f0b0`, each frame of `0043f9c0` | steam `0044cf50`, each frame of `004530d0` |
| Size and place | 350 × 221, centred across, its lower edge 32 pixels above that of the screen | 380 × 433 of [the layout](#how-large-it-is-on-the-screen), from 760 across, centred down on 512: its top is at 296 |
| Art | Eight bitmaps of `interface/` and 18 of `interface/traps/`, read at startup | Texture 24, `interface_DL2012/DisarmTrap_DL2012_GUI_V05_RM.bmp`, 1,024 × 512 with an alpha channel |
| Text | The bitmap fonts of the slots 13, 5 and 11, in capitals | The atlas fonts 41, 33, 34, 31 and 35, white, most of it with a capital at the start of each word |
| The other way than the pointer | The button BASH: the player tries by itself | The button BASH, pressed again and again, and a bar that fills |
| A lockpick | The button INVENTORY opens the page of what is carried, to choose one | Three places on the screen, for the three lockpicks of the game |
| Before the pointer starts | The bitmaps of a 3, a 2 and a 1, then of GO! | "...Start In..." between two numbers, then "...Disarm..." between two "Go" |
| The odds | A number in percent | A word, from Easy to Very Hard, and two numbers in percent |
| To leave | The button LEAVE | The button LEAVE, and a cross at the top right |

What both do alike:

- **The nine symbols are the same images**, in three sets: blue-grey, coloured and golden.
  The Collector's Edition loads the first two as bitmaps of 27 × 27,
  `interface/traps/DEVGD_BW%02d.bmp` and `DEVGD_CLR%02d.bmp` from 00 to 08, and leaves the
  golden `devGD%02d.bmp` of that folder alone. Steam has all three in its texture, 38 × 38
  and 40 apart, from 406 across: the blue-grey at 16 down, the coloured at 56 and the golden
  at 96.
- **A place of the ring has the blue-grey symbol until the pointer reaches it**, and the
  coloured one from then on. The places are 28 apart in the Collector's Edition, the width
  of a bitmap and 1, and 39 apart in Steam.
- **The pointer is the right edge of a red rectangle** over the ring, from its left edge:
  red 224 at an alpha of 128, as high as the ring, 1 pixel wide at the least and no wider
  than the ring, which is 195 in the Collector's Edition and 272 in Steam.
- **Until the player starts, a black rectangle covers the ring**, at an alpha of 255 less
  255 times the second chance over 100. In the three seconds before the pointer starts it
  fades: 255 times the milliseconds left over 3,000 is added and 255 taken off. It is not
  drawn at 0 or less, and not while the pointer runs, but for the attempt that the player
  makes by itself in the Collector's Edition, which keeps it as it was.
- **With one symbol to find, two lines of a hint are beside it**, "^ WHEN DEVICE ACTIVE"
  and "< CLICK DEVICE BUTTON" (strings 5084 and 5085 of `D6STRING.DAT`). Not in the attempt
  that the player makes by itself.
- **The kind** is JAMMED for a lock that is jammed and LOCKED for another lock (strings
  5077 and 5078), and the name of its effect for a trap (string 9800 and the effect).

#### In the Collector's Edition

In pixels from the top left corner of the frame, in the order in which they are drawn. A
text is at its top left corner unless it is centred:

| What | With | Where |
|---|---|---|
| A black rectangle at an alpha of 128, drawn in the scene (1.5C `0040f2c0`) | 308 × 146 | 24, 65 |
| The frame | `DISARMTRAPV3.BMP`, 350 × 221, green where it shows nothing | 0, 0 |
| TRAP, LEVEL and ODDS (strings 5111 to 5113) | Font of slot 5 | 37, 75, then 37, 100, then 143, 100 |
| The title, PICK LOCK or DISARM TRAP (strings 5075 and 5076) | Font of slot 13 | Centred on 175, at 36 down |
| The kind | Font of slot 13 | 86, 75 |
| The level of the record | Font of slot 13 | Centred on 103, at 100 down |
| The odds, a number and `%` | Font of slot 13 | Centred on 209, at 100 down |
| The lockpick that was chosen | The icon of the item on the page of what is carried, or the one of the item when it is worn if it has one | 254, 69 |
| Four buttons | `DISARM_BLANK.BMP`, 81 × 23, and its word in the font of slot 5, centred across, 6 down | 247, and 106 down with 24 more for each |
| The 3, the 2, the 1, then GO! | `DISARM_3.BMP`, `DISARM_2.BMP`, `DISARM_1.BMP`, `DISARM_GO.BMP`, 28 high | Centred on 287, at 127 down |
| The seven places of the ring | 27 × 27, every pixel | 37 and 28 more for each, at 127 down |
| The cover, then the red rectangle | 195 × 27 at the most | 37, 127 |
| A frame for each symbol to find | `DISARM_GREY.BMP` or `DISARM_GOLD.BMP`, 37 × 37 | 32 and 42 more for each, at 164 down |
| The symbol to find | 27 × 27, every pixel | 5 across and 5 down in its frame |
| The hint | Font of slot 11 | 72, 163, then 74, 182 |

- **The buttons** are PICKLOCK for a lock or DISARM for a trap, which starts the three
  seconds; BASH, the attempt that the player makes by itself; INVENTORY; and LEAVE (strings
  5079 to 5083). The first three are drawn only until the player starts, and not for a lock
  that is jammed. The 3, the 2, the 1 and the GO! come where they were, and the GO! stays
  while the pointer runs.
- **INVENTORY opens the page of what is carried** (page 12 of 1.5C `004ecf40`, the loop of
  `004dd550`). A click on an item there shuts the page with that item chosen, and the page
  shut another way chooses none. [What the choice does to the
  chance](scene-logic.md#the-screen-of-a-lock-or-a-trap) is there. The item that was chosen
  has its icon on the screen, whatever its kind: the one that its record has for when it is
  worn if that is not 0, else its icon, and icon 34 for a number outside 0 to 670. The
  icons are bitmaps of `interface/icons/`, green where they show nothing. Their 671 file
  names are a table of the program, and the import has them in
  [`icons.odl`](../formats/icon-table.md). The three lockpicks have a second icon, 66 × 33,
  which ends 4 pixels above the first button. The buttons are drawn after the icon, so until
  the player starts they cover what a higher icon has below its upper 37 pixels.
- **The title and the kind are put in capitals** (1.5C `0048a660`), the letters a to z
  alone. The other words are in capitals in their strings.
- **The odds are not the chance.** For the player's own attempt they are the chance with 10
  added for each symbol to find less than three, and 10 taken off for each one more. For
  the attempt that the player makes by itself they are its chance, multiplied by that
  chance over 100 once for each symbol after the first. Held between 1 and 99.
- **A symbol to find** is blue-grey in a grey frame, and coloured in a gold frame once it
  is found. While the pointer runs, the grey frames answer a click, over the 37 × 37 of the
  gold one.
- The folder has three buttons more with their words painted on, `disarm_leave.bmp`,
  `disarm_picks.bmp` and `disarm_trap.bmp`. The game does not load them.

#### In Steam

In pixels of the layout from the top left corner of the panel, in the order in which they
are drawn. A text stands on the line that is given:

| What | Record | In the texture | Where |
|---|---|---|---|
| The panel | 138 | 380 × 433 at 0, 0 | 0, 0 |
| The title, Pick Lock or Disarm Trap | | Atlas font 41 | Centred on 184, on the line at 46 |
| Lock or Trap, Level, Difficulty and Bash % (strings 5238 or 5111, 5112, 5113, 5228) | | Atlas font 33 | 66 across, on the lines at 90, 108, 126 and 144 |
| The kind, the level of the record, the difficulty | | Atlas font 34 | 159 across, on the lines at 90, 108 and 126 |
| The bar of the Bash | 141 | 155 × 13 at 602, 196 | 156, 134 |
| How far the Bash is, a number and `%` | | Atlas font 34 | Centred on 233, on the line at 144 |
| The words of the three buttons | | Atlas font 34 | Centred on 278, on the line at 351 and 26 more for each |
| The seconds left, or Go (string 5237), twice | | Atlas font 35 | Centred on 91 and on 286, on the line at 188 |
| Trap Devices, ...Start In... or ...Disarm... (strings 5233, 5235, 5236) | | Atlas font 31 | Centred on 184, on the line at 188 |
| Lockpicks (string 5234) | | Atlas font 31 | Centred on 122, on the line at 342 |
| The seven places of the ring | | 38 × 38 | 52 and 39 more for each, at 205 down |
| The cover, then the red rectangle | | 272 × 38 at the most | 52, 205 |
| A frame for each symbol to find | 142 | 56 × 56 at 411, 226 | 52 and 54 more for each, at 259 down |
| The symbol to find | | 38 × 38 | 8 across and 8 down in its frame |
| The three places of the lockpicks | | [The icon of the item](../formats/icon-table.md#the-icons-of-the-items-in-the-steam-edition), 52 × 52 | 44 and 54 more for each, at 352 down |
| The hint | | Atlas font 34 | 126 across, on the lines at 275 and 300 |

- **The words of the buttons** are PICKLOCK or DISARM, BASH and LEAVE, in capitals
  (steam `004a20f0`). The plates of the buttons are part of the panel. The first two answer
  only until the player starts, and not for a lock that is jammed; their words stay.
- **Every other text has a capital at the start of each word**, as [the name of the
  player](#the-player-frame-of-steam) has (steam `004a2210`).
- **What the pointer is over is lit**: a button that answers has the piece of record 140
  over its plate, 112 × 27 from 621, 161, at 225 across and 335 down with 26 more for each;
  the cross has record 139, 17 × 17 from 411, 189, at 324, 32. A symbol to find that can be
  clicked, and a lockpick that can be chosen, have a square of another texture 1 pixel
  across and down from their place: record 27 of texture 6, `CastTime_DL2012_GUI_V2.bmp`,
  50 × 50 from 90, 63. The lockpick that is chosen keeps that square.
- **The difficulty** goes by the chance of the player's own attempt, and 40 more when
  there is one symbol to find, held between 1 and 99: Very Hard below 25, Hard below 50,
  Moderate below 75, Easy from there (strings 5232 down to 5229). After the word come that
  number and the chance of the Bash, as ` (40%/25%)`.
- **The bar of the Bash shows the left of its piece**: its width times how far the Bash
  is, over 100, 1 pixel at the least. Nothing while the Bash is at 0.
- **A symbol to find is coloured**, and golden once it is found. While the pointer runs,
  one that is not found answers a click over the 56 × 56 of its frame.
- **The three places are for Lockpicks, Master Lockpicks and Magic Lockpicks** in that
  order, the items 198, 615 and 230. A place shows its item while the character carries
  it, and answers a click until the player starts: on the one that is chosen it puts the
  lockpick back, on another it chooses that one.
- **A lock that jams while the screen is open** is shown as jammed from then on: the state
  of the player at steam `03412760` is 2.
- The cross and LEAVE do the same.

### The pages of the pack, the worn gear and the character

They have [a page of their own](ui-pages.md).

## What the code here does

The UI is made of **parts**. A part shows one **role**, which is what it is for, in one
**skin**, which is whose look it has.

| Role | In `settings.json` | What it is for |
|---|---|---|
| `Vitals` | `vitals` | The name, the hit points, the mana and the death of the player |
| `Notices` | `notices` | What the player has just received, lost, learned or cannot do |
| `OverheadTexts` | `overhead_texts` | What a character says in passing. The plain part shows it over its head, and the games in [a box](ui-conversation.md#the-box-of-a-remark) |
| `Conversation` | `conversation` | A talk with a character |
| `Loot` | `loot` | What is on a body that the player searches |
| `NewCharacter` | `new_character` | The making of a new character |
| `SavedGames` | `saved_games` | The list of saved games |
| `Quests` | `quests` | The quests |
| `Inventory` | `inventory` | What the player carries and wears |
| `Spells` | `spells` | What the player can cast, mix and learn |
| `Character` | `character` | The attributes and the skills, and raising them |
| `Breath` | `breath` | How much breath the player has left under water |
| `Lock` | `lock` | The lock or the trap that the player is at |
| `Compass` | `compass` | Where the player faces |
| `MessageBox` | `message_box` | A question, or an error that the player is told of |

The skins are `plain`, `collectors`, `steam` and `custom`. A plain part is a window of Dear
ImGui, in English, that takes nothing from the game:
[the windows](player-movement.md#the-windows). A custom part has a look of this engine's
own, which neither game has, made of the art of the install.

`ui_parts` in `game/ui_parts.h` lists the parts that are built:

- a plain part for every role but the compass;
- [the status bar](#the-status-bar) of the Collector's Edition for the vitals, in a game of
  either version;
- [the player frame](#the-player-frame) of Steam for the vitals, in a game of Steam;
- the part of the Collector's Edition for the breath, which shows nothing, as that game
  does, in a game of the Collector's Edition alone;
- the breath meter of Steam, in a game of Steam and on the player frame alone;
- [the compass](#the-compass) of the Collector's Edition, in a game of either version;
- the part of Steam for the compass, which shows nothing, as that game does, in a game of Steam
  alone;
- [the lock screen](#the-lock-screen) of the Collector's Edition for a lock or a trap, in a
  game of either version;
- [the lock screen of Steam](#the-lock-screen-of-steam), in a game of Steam;
- [the character page](ui-pages.md#what-the-code-here-does) of the Collector's Edition, in a game
  of the Collector's Edition alone;
- [the pack](ui-pages.md#what-the-code-here-does) of the Collector's Edition, in a game of the
  Collector's Edition alone;
- [the bags of Steam](ui-pages.md#what-the-code-here-does) for the pack, in a game of Steam;
- the two windows of Steam for the character, in a game of Steam: [the equipment, and the classes and
  the skills](ui-pages.md#what-the-code-here-does);
- [the notices of Steam](#the-notices-of-steam), in a game of Steam;
- [the message box](#the-message-box) of the Collector's Edition, in a game of either version;
- [the message box of Steam](#the-message-box-of-steam), in a game of Steam. It shows the questions. A
  message has the box of the Collector's Edition there too, as in the game;
- [the custom breath meter](#the-custom-breath-meter), in a game of either version.

### Which part shows a role

`ui_skin_of` takes the first of these skins that has a part for the role which can show the
game in play:

1. the skin that the player asks for that role (`ui.parts` of
   [`settings.json`](../formats/configuration.md#what-the-code-here-does));
2. the skin that the player asks for all roles (`ui.skin`);
3. the skin of the version in play;
4. the skin of the other version;
5. the plain window.

A part can show the game in play when one of these holds:

- it has the skin of the version in play;
- it is marked as showing the rules of either version (`UiPart::either_rules`), and its skin
  is not Steam's. The Steam skin is drawn with art that only a Steam install has.

A custom part is shown only to who asks for it, by 1 or 2: it is the skin of no version.

A part that is drawn on another part (`UiPart::on`) is shown only when that one is: the
breath meter of Steam is on the player frame, so a game of Steam that has another part for
the vitals has the plain line for the breath.

A role that no part can show is not shown. A test keeps every role shown in both versions.

`Ui` in `game/ui.cpp` asks for each role and shows its plain window. The windows that open
one at a time (a new character, the saved games, the quests, what is carried, the spells,
the character) are kept by their role, whatever skin shows them. `OpenWindows`
(`game/ui_windows.h`) has which one is open: [what the pages are built
on](ui-pages.md#what-the-code-here-does). It also has [the message
box](ui-menus.md#what-the-code-here-does-with-a-box), which opens over them.

### Which parts can be exchanged

The two versions do not play by the same rules, so a part of one version cannot always show
a game of the other. Each part says so itself, with `UiPart::either_rules`, and that is
settled when the part is built, by reading what it shows in the game. What the code here
has of each role already differs between the versions in these:

| Role | What differs by the rules |
|---|---|
| `Character` | The Collector's Edition has one kind of points and shows the price of each raise. Steam has points for attributes apart from those for skills: [character growth](character-growth.md) |
| `Spells` | Steam has mana. The Collector's Edition mixes potions from reagents: [spells](spells.md#what-a-cast-takes) |
| `Inventory` | Steam learns a spell from a page that is carried |
| `Quests` | Only Steam's texts have the task of a quest |
| `Lock` | Under Steam's rules each press of BASH adds to the Bash, and the screen of the Collector's Edition has no bar for it: [what an attempt is](scene-logic.md#the-screen-of-a-lock-or-a-trap) |

### Drawing

`odl::ui` has what needs no graphics device, and `odl::render::SpriteRenderer` draws it.

- `ui::read_art` reads a bitmap of the interface in one of the three ways above, as
  `ui::Transparency` names them. It gives a texture whose colours are multiplied by their
  alpha, so that a pixel that shows nothing is black and leaves no green at a filtered edge.
  `ui::premultiply_to_add` makes a texture that adds its light to what is under it.
- `ui::Sprite` is a rectangle of a texture, in texels, over a rectangle of the screen, in
  pixels from its top left corner, sampled at the nearest texel or filtered. Its colour
  multiplies each texel, and the alpha of that colour lets what is under it through.
- `SpriteRenderer::draw` draws a list of sprites in its order, after the scene and whatever
  its depth, each blended over what is there. A sprite never takes in the texels beside its
  rectangle, even filtered, since Steam's textures hold several widgets side by side.
- Every texture has its mip levels, and a sprite of `Filter::Trilinear` blends them. That
  is for a sprite that is drawn smaller than its texture, which would flicker as it moves
  otherwise. Such a sprite does take in the texels beside its rectangle, so it is to be a
  whole texture.
- `SpriteRenderer::set_texture` with the number of a texture that is there puts the new
  image in its place, between two frames.
- `ui::pack` (`engine/ui/atlas.h`) puts images side by side in one, each in a cell of a
  grid, and says where each is. A `ui::Region` is such a rectangle of a texture. `Ui` keeps
  the icons of the items so: one texture for all of them, and a region for each icon
  number.

### Text

A line of text is one sprite for each glyph, all of the texture of its font
(`engine/ui/text.h`):

- `ui::font_of` makes a `ui::Font` of either [kind of font](../formats/fonts.md). For a
  bitmap font the texture is `BitmapFont::sheet` without the outline, which the game leaves
  out of nearly all its text. The sheet is in the colours of the drawn row of a palette;
  `FontPalette::replace_drawn` puts there the colours that the import has for a font. For an atlas font it is the atlas, its colours multiplied by
  their alpha with `ui::premultiply`. The spacing, the width of a space and the filtering of
  an atlas font are given by the caller: they are in Steam's program and not in the file,
  and the import has them in [`fonts.odl`](../formats/fonts.md#what-the-programs-give-the-fonts),
  with the slot and the palette of each bitmap font, and the colours that the program
  gives one of them.
- `ui::add_text` adds the sprites of a line, from where the pen starts. The pen is at the
  top of the glyphs of a bitmap font, and each glyph of an atlas font is as far above it as
  its ascent. The pen moves as in the game, and so does `ui::width_of`, which measures a
  line. `ui::count_fitting` tells how many bytes of a text hold the characters that fit in
  a width.
- A scale multiplies the glyphs and the moves of the pen, by one number across and another
  down. The glyphs are filtered when either is not a whole number, or when the font is one
  that Steam filters.
- The sprites have the colour of the text. It shows in a bitmap font of the mask kind and
  in an atlas font; the glyphs of an indexed font have the colours of their palette, so
  their text is white.
- A text is UTF-8, as the texts of a player are. A character up to U+00FF has the glyph of
  that character code of the game: the game's texts are in Windows-1252, and [no font has
  a glyph](../formats/fonts.md#bitmap-fonts) where that differs from Unicode. A text with
  a character that the font has no glyph for is drawn in [the fallback
  font](#the-fallback-font), all of it. In a font without one, a character past U+00FF has
  the glyph of `?`, and so has a byte that starts no character.

### The fallback font

A font of the game has no glyph for a character past U+00FF, nor for
[many of those up to it](../formats/fonts.md#bitmap-fonts). `ui::add_fallback`
(`engine/ui/fallback_font.h`) gives a `ui::Font` the glyphs of Alegreya for every character
that Alegreya has, 1,250 of them: Latin for all of Europe, Vietnamese, Greek and Cyrillic.

- **A text is in one font.** `ui::add_text` draws a text in the font of the game when that
  font has a glyph for each of its characters, and all of it in the fallback font when not:
  a name is never half in one and half in the other. `Font::lacking` has the character
  codes up to U+00FF that the font of the game shows nothing for and Alegreya has, and ÿ
  with them, in whose place the fonts of the game have a second ß. A character that
  neither font has, such as a Chinese one, is the `?` of the fallback font.
  `ui::count_fitting` measures the characters that fit a width in the font that draws them.
- **The glyphs are made to the measure of the font of the game**, which is taken from its
  glyphs: how tall its H is and which row it stands on, how far right of the pen its H
  starts, how far apart its letters are over the whole alphabet, how far the pen moves for
  a space, and the colour of its letters. They are the glyphs of Alegreya SC when the h of
  the font is no taller than its x, as in a font of small capitals, and of Alegreya Bold
  when it is. A font without H, h and x gets no fallback.
- **They look as the glyphs of the font do.** In a bitmap font a pixel shows in full or not
  at all, and so it does in the fallback glyphs of one. Where the letters of the font have
  an edge of dark pixels, as those of the status bar have, the fallback glyphs have one of
  the same colour. Those of an atlas font have soft edges, and colours multiplied by their
  alpha as the atlas has.
- **They are a texture, made once.** The glyphs are drawn at the size of the font into a
  texture 512 wide when the font is loaded, at the start of the game program, and are
  scaled with their part as the glyphs of the game are. For the font of the status bar it
  is 362 rows high, and for that of the player frame 592.
- The two font files are built into the program. They are not in the repository: CMake
  fetches them, and with them stb_truetype, which makes pixels of their outlines
  ([notices](../../THIRD_PARTY_NOTICES.md#alegreya)).

The game program gives a fallback to the font of the name on the status bar and to the font
of the name on the player frame. The font of the level draws digits and has none.

### The status bar

`ui::StatusBar` (`engine/ui/status_bar.h`) is the part of the Collector's Edition for the
vitals: all that [the game's](#the-status-bar-of-the-collectors-edition) has, as sprites,
scaled by the height of the screen over 600. The game program reads their art from the
install at its start, the portraits of all nine body types with it, and draws them after
the scene and before the plain windows (`Ui::draw`). The font of the name is the one that
[`fonts.odl`](../formats/fonts.md#what-the-programs-give-the-fonts) has for slot 13, with
its palette.

It shows a game of Steam too, for who asks for it: an install of Steam has its art, and
Steam's rules have all that it shows. It has no place for the mana of Steam. Of the two
totals that Steam has for a level, the bar of the experience goes by the one that the rules
ask for and not by the one that Steam shows, so it is full when the player levels up.

### The compass

`ui::Compass` (`engine/ui/compass.h`) draws the compass of the Collector's Edition (1.5C
`004332e0`) as two sprites, scaled by the height of the screen over 600: a dial at the top
right corner, and over its middle one of 32 needles, the one nearest to the heading of the
player. Needle 0 points to the N of the dial, for the heading 0 along +Z, and needle 8 to
the E, along +X. The dial does not turn. It is `DLCompassDial_mask.bmp`, whose corners are
pure green: `DLCompassDial.bmp` has them black, and the game does not load it. Both installs
have the art.

It is there in a game of the Collector's Edition while the option
[`compass`](../formats/configuration.md#gameoptdat-collectors-edition) is on, as in the game. A
game of Steam shows nothing unless the settings ask for the skin `collectors`, for the role
`compass` or for all roles, and then goes by the option too. The role has no plain part, so who
asks for that one has the compass of the version in play.

### The message bar

`ui::MessageBar` (`engine/ui/message_bar.h`) draws [the bar of the Collector's
Edition](ui-notices.md#the-bar-of-the-collectors-edition) at the bottom of the screen, scaled by the
height of the screen over 600. It is not plugged into the game yet.

- `push` takes a finished notice, or a `Damage`: the name of the target, the damage, and the hit points
  that are left. The bar makes the word or the number and the colour of the health itself.
- A notice and damage show at once, for 1.5 seconds and for 1. A notice that waits shows after what is
  there. Only one waits: the last that came. A notice that does not wait drops it, and damage does not.
- `advance` passes the time of a frame, behind a page as well.
- `add` is given the name of what is ahead in each frame, and shows it while there is nothing else.

Both installs have the art, so the bar can show a game of Steam too.

### The player frame

`ui::PlayerFrame` (`engine/ui/player_frame.h`) is the part of Steam for the vitals, and
what a game of Steam has unless the settings ask for another. Of
[the game's](#the-player-frame-of-steam) it has the frame, [the portrait](#the-portrait),
the bars of the hit points, of the mana and of the experience, the two icons, the name, the
level, the icon of the class and [the breath](#the-breath-meter-of-steam), which is the
part of Steam for the role `Breath`. The pieces of the two textures are sprites that are
filtered linearly, each side of a rectangle rounded to a pixel by itself as in the game.
The two [texts](#text) are scaled as the pieces and not rounded. The game program reads the
two textures and the two atlas fonts from the install at its start, the fonts with what
[`fonts.odl`](../formats/fonts.md#what-the-programs-give-the-fonts) has for their numbers.
`PlayerFrame::shown_name` changes the case of the letters that the game knows. A character
past U+00FF counts as a letter of its word and keeps its case. So do ß and ÿ, of which the
game makes one the capital of the other: its fonts show ß for both.

### The cast bar of Steam

`ui::SteamCastBar` (`engine/ui/steam_cast_bar.h`) draws the bar that fills while the player
casts (steam `004f8230`): its frame, the part that is over, and the name of the spell in
small letters in the middle. It is in the middle area of a wide screen, and its pieces and
its text are scaled as those of the player frame. `simulation::Casting::progress` gives the
spell and the part, for a cast with [a countdown](spells.md#a-cast-that-is-struck) alone, as
in the game. Damage puts the cast off, and so sets the bar back.

Every game of Steam has the bar. It is of no role: the Collector's Edition shows nothing of a
cast, and its install does not have the art, so there is nothing to choose.

### The action bar of Steam

`ui::SteamActionBar` (`engine/ui/steam_action_bar.h`) draws [the
bar](ui-quick-slots.md#the-action-bar-of-steam) at the lower edge of the screen, and `pressed` says which
slot or button a point is on (steam `004f9f90`). It is not plugged into the game yet.

- It is given plain values for each frame: for a slot its icon, its count, the part of its wait that is
  left and whether it can be used, and for a button whether its window or bag is open. It knows no
  items and no spells.
- The letters on the buttons of the windows are given with its art. The keys of the slots are part of it,
  as no one can change them in the game.
- `State::seconds` can be the time of any clock. The glow of the buttons follows from it.
- The cast bar is [a part of its own](#the-cast-bar-of-steam). The routine of the game draws it under the
  action bar.
- The bar has nothing of the experience, and no place on it but its slots and buttons answers the
  pointer, as in the game.

### The notices of Steam

`ui::SteamNotices` (`engine/ui/steam_notices.h`) shows the short texts that tell the player what
happened, as the game does (steam `0056ab10`). It is the part of Steam for the notices, and what a
game of Steam has unless the settings ask for the plain lines. It takes finished texts, each of a
kind, and `advance` passes the time of a frame. The lines are those of [the
layout](#how-large-it-is-on-the-screen).

| Kind | Atlas font | The text stands on | Shows for | Then nothing for |
|---|---|---|---|---|
| `Everyday` | 28, gold | The line at 888 | 2 seconds, or 1 while more than two are held | 0.2 seconds |
| `Failure` | 29, red | The same | The same | The same |
| `Great` | 27, white | The line at 262 | 3.5 seconds | 0.5 seconds |

The great ones have a queue of their own, and the other two share one. A queue shows one text at a
time, in the order in which they came, and holds ten: what comes while it is full is dropped
(`0056a750`, `0056a7b0`). A text is centred on the middle of the layout and comes and goes at once,
without a fade. A frame ends one text of a queue at the most, however long it is, so after a long
one the texts that wait still show.

`Great` are a new level, its two lines of points and a new spell. `Failure` is the line for a skill
that cannot go above the level of the player. Everything else that [the player is told
of](inventory.md#what-the-code-here-does) is `Everyday`. `Ui::draw` adds the notices first, under every
other part, as the game draws them at the end of its scene.

### The combat text of Steam

`ui::SteamCombatText` (`engine/ui/steam_combat_text.h`) draws [the numbers and the
words](ui-notices.md#the-combat-text-of-steam) that rise over whom an attack hit (steam `0056ab10`). It
is not plugged into the game yet.

- `push` takes what happened, the number of the creature or the player that the text is over, and the
  damage or the healing. The kind gives the text and its atlas font: 28, gold, over a creature; 29, red,
  over the player; 27, white, for a critical hit; 30, pale blue, for healing.
- `add` asks its caller where each creature is on the screen, in each frame: three quarters of the
  height of its cylinder above its feet. A text without a place is not drawn.
- A text goes by its own age, and is gone after the square root of 2 seconds. 32 are held, and what
  comes while there are as many is dropped.

### The lock screen

`ui::LockScreen` (`engine/ui/lock_screen.h`) draws
[the screen of the Collector's Edition](#in-the-collectors-edition) as sprites, scaled by
the height of the screen over 600, from a plain account of an attempt
(`LockScreen::Attempt`) that has what `rules::LockAttempt` says of itself. It has every
piece of the table, in the order of the game: the black rectangle behind it, the frame, the
words, the level and the odds, the icon of the item that was chosen, the buttons, the
countdown, the ring with its cover and its pointer, the symbols to find and the hint. The
rectangles of one colour are a white texel that the colour of the sprite multiplies. A
symbol that the game does not have is left out.

`Ui` reads its art, its three bitmap fonts and its words when the part of the Collector's
Edition shows the role `Lock`, which it does unasked in a game of the Collector's Edition,
and in a game of Steam for who asks: both installs have the files. While the player is at a
lock or a trap, `Ui::draw` adds its sprites from
[the attempt of the game program](scene-logic.md#what-the-code-here-does).

With the part, `Ui` reads every icon of an item that
[`icons.odl`](../formats/icon-table.md) names, into one texture. The icon on the screen is
the one that the game picks for the item (`Ui::lock_screen_icon`), scaled as the screen is.
A game of Steam has [the icons of its atlases](#the-lock-screen-of-steam) instead, 52 × 52,
and the item that was chosen has the icon that Steam's screen gives it.

`LockScreen::pressed` says what a place of the screen is for, as the game gives the screen
its places to press while it draws it (1.5C `0049d5e0`): a button that is drawn, over the
81 × 23 of its bitmap, or a symbol still to find while the pointer runs and the player
plays, over the 37 × 37 of the gold frame. `Ui::handle` asks it at a press of the left mouse
button, with the place of the mouse in pixels of the screen, and does to the attempt what
the answer says. INVENTORY opens [the plain window](player-movement.md#the-windows) of what
the player carries, where each item has a button to choose it for the lock or the trap, and
the one that was chosen a button to put it back. In a game of Steam it opens [the
bags](ui-pages.md#what-the-code-here-does), which choose nothing, unless the settings ask for the
plain window. Esc leaves, as LEAVE does.

In a game of Steam the word for the odds is the one of that install, Difficulty, which is
wider than the 40 pixels that the frame has for it. A word that is too wide for that place
is drawn as narrow as the place.

### The lock screen of Steam

`ui::SteamLockScreen` (`engine/ui/steam_lock_screen.h`) draws [the screen of Steam](#in-steam)
from the same account of an attempt, and is what a game of Steam has unless the settings ask
for another. It has every piece of the table, in the order of the game, and lights what the
mouse is over. `ui::SteamLayout` (`engine/ui/steam_layout.h`) has
[how large the layout is on the screen](#how-large-it-is-on-the-screen), for this part and
for [the player frame](#the-player-frame). The panel is in the middle area of a wide screen,
where the player frame is at the left edge of the screen. As on the player frame, each side
of a piece is rounded to a pixel by itself, and the texts are scaled and not rounded.

`Ui` reads its two textures, its five atlas fonts and its words when the part shows the
role. With it, `Ui` reads the three atlases of the icons of the items, and keeps a region
for each of the 671 icon numbers: `ui::SteamItemIcons` (`engine/ui/item_icons.h`) says
[where an icon is](../formats/icon-table.md#the-icons-of-the-items-in-the-steam-edition).
The item has the icon of its record, never the one for when it is worn, and icon 0 for a
number outside 0 to 670 (steam `0044dc56`).

`SteamLockScreen::pressed` says what a place of the screen is for: a button that answers,
the cross, a symbol still to find while the pointer runs, or the place of a lockpick that
the character carries, until the player starts. `Ui` keeps the place of the mouse. At each
frame it asks what the mouse is over, which is lit, and at a press of the left button it
does what the answer says. A press on the place of a lockpick chooses that lockpick
(`Play::choose_for_lock`), and a press on the one that is chosen puts it back.

### The message box

`ui::MessageBox` (`engine/ui/message_box.h`) draws the box of the Collector's Edition that
says something, with OK (1.5C `0049eed0`), or asks something, with YES and NO (1.5C
`0049f2d0`). [Who opens it, and what closes it](ui-menus.md#what-the-code-here-does-with-a-box).
The layout is 600 high, and the left edge of the box is 166 left of the middle of the screen, its
top at 395. The 320 × 155 of the box and the 35 × 35 of each button are `interface/msgreq00.bmp`,
`msgbuttyes.bmp`, `msgbuttno.bmp` and `msgbuttok.bmp`, where pure green shows nothing.

| What | From the top left corner of the box |
|---|---|
| YES, or OK | 37, 56 |
| NO, or OK a second time | 262, 56 |
| The lines of a question, two at most | 18 and 37 down, in the middle of the screen |
| One or two lines of any other message | 22 and 32 down, in the middle |
| Three lines of it | 14, 24 and 44 down, in the middle |

The text is in the bitmap font of slot 13. A `~` in it starts a new line, and the last line
keeps any that is left over. Each word gets a capital (1.5C `0048a690`), but for a word
after two characters that are no letters, such as a colon and a space. Its other letters
keep their case. The game takes a letter with an accent for the end of a word, which gives a
capital to the letter after it. Here such a letter is inside the word.

`MessageBox::pressed` says what a press at a place of the screen answers: YES and both OK
answer `Yes`, NO answers `No`, and any other place nothing. A button looks the same while
it is pressed, as in the game.

### The message box of Steam

`ui::SteamMessageBox` (`engine/ui/steam_message_box.h`) draws [the question box of
Steam](ui-menus.md#the-question-box-of-steam) (steam `00507c70`) from the same `Message` as
`ui::MessageBox`, and gives the same `Answer`. Nothing in the game program asks a question yet:
the menus will. Its pieces are in `interface_DL2012/PopUp_DL2012_GUI_V01_RM.bmp`, and the
places are in [the layout](#how-large-it-is-on-the-screen), in the middle area of a wide
screen.

| What | Atlas font | Where |
|---|---|---|
| The box, 572 × 242 | | 354, 651 |
| The text | 33 | Centred on 640, on the line at 726 |
| YES, 144 × 52, with its word | 31 | 419, 787, the word on the line at 811 |
| NO, or OK alone, with its word | 31 | 717, 787, the same |

The button under the pointer has another piece, and its word is in atlas font 32.
`SteamMessageBox::pressed` says which one that is, and what a press answers: OK answers
`Yes`. The text keeps its case and has one line: the errors of Steam, which have two, are in
[the box of the Collector's Edition](#the-message-box).

### The menu of the Collector's Edition

`ui::GameMenu` (`engine/ui/game_menu.h`) draws [the menu that lies over the
game](ui-menus.md#the-menu-in-play-of-the-collectors-edition) (1.5C `004e9390`, `0052c0e0`,
`0052c1b0`, `00540a60`) from ten slots, each with a name, a date and a picture or empty, and
the number of the chosen one. The game program does not show it yet. The layout is 600 high,
and the places across are from its left edge where it is 800 wide. On a wider screen they
keep their distance from the middle.

| What | Where |
|---|---|
| SAVE GAME, RESUME PLAY, QUIT PLAYING: `savegfx/sr_save.bmp`, `sr_resume.bmp`, `sr_quit.bmp`, 93 × 23 | 357, at 302, 332 and 362 |
| The word of a button, in the bitmap font of slot 5 | In its middle, 5 below its top |
| The slots, 266 × 66 | Five at 19 and five at 517, the first at 140 and each next one 77 lower |
| In a slot, black at half strength, 189 × 66 | 77, 0 |
| The picture, over 64 × 64 whatever its size | 1, 1 |
| The name and the date, in the bitmap font of slot 1 | 83, at 8 and 24 |
| A white outline of 1 pixel around the chosen slot | 0, 0 |

An empty slot is black where the picture would be: the game copies the picture of a slot
without asking whether it has one, and that of an empty one is all 0. There are no more than
ten slots, and nothing scrolls.

`GameMenu::pressed` says which button or slot a press is on. It does not choose the slot:
that is for who holds the state.

### The naming box

`ui::NameBox` (`engine/ui/name_box.h`) is [the box where the player types the name of a saved
game](ui-menus.md#the-naming-box) (1.5C `004db680`, with the limits that `004e8fb0` gives
it). The game program does not show it yet.

| What | Where, in a layout of 800 × 600 |
|---|---|
| The box, the bitmap of [the message box](#the-message-box) | 234, 223 |
| The title, in the bitmap font of slot 13 | Centred on 400, at 242 |
| The name, in the same font | Centred on 400, at 324 |
| The cursor, the glyph of that font for the character code 3 | 1 to the right of the name |

- The cursor comes and goes every 200 ms, and does not show for the first 200.
- `NameBox::type` adds the characters of a text one by one. One that the font has no glyph
  for, neither its own nor one of [the fallback font](#the-fallback-font), is left out, and so
  is one that would make the name longer than 28 characters or wider than 140 pixels of the
  layout. The game takes the characters of an American keyboard alone.
- `NameBox::State::press` takes the four other keys that the box answers to. Backspace takes
  the last character away, and Clear, which is 5 on the number pad without Num Lock, all of
  them. Enter ends with the name and Escape without.
- The state is a `ui::TypedName` (`engine/ui/typed_name.h`), which [the box of
  Steam](#the-naming-box-of-steam) has too.

### The menu of Steam

`ui::SteamGameMenu` (`engine/ui/steam_game_menu.h`) draws [the menu with the saved
games](ui-menus.md#the-menu-and-the-saved-games-of-steam) (steam `00505f30`, `00505e00`), and with
`State::in_play` false the screen that loads one. The game program does not show it yet. It has the
pieces, the fonts and the places of [the panel](ui-menus.md#the-panel) and of [its
texts](ui-menus.md#the-texts-of-a-row-and-of-the-preview), in the middle area of a wide screen. It
is given finished texts: the rows, and the preview of one game.

- `SteamGameMenu::previewed` says of which row the preview has to be: of that under the pointer, or
  else of the chosen one. Without either it is of the game that would be saved.
- `SteamGameMenu::pressed` says what a press is on, and what the pointer is over. It changes nothing:
  choosing a row is for who holds the state.
- `State::scroll` moves the list, for the wheel, the arrows and the keys, and no further than its
  ends. `State::hold_thumb` puts the top of the thumb at the pointer. The list goes to the row of that
  place, and nothing else is under the pointer until `held_thumb` is empty again.
- A player who joined a network game would have neither Save Game nor Load Game. This is not built.

### The naming box of Steam

`ui::SteamNameBox` (`engine/ui/steam_name_box.h`) is [the box for the tag of a saved
game](ui-menus.md#the-tag) (steam `004f4700`). The game program does not show it yet. The field
around the name is drawn by `ui::add_steam_frame` (`engine/ui/item_frame.h`), as is the frame of a
description.

- It types as [the naming box of the Collector's Edition](#the-naming-box) does, with room for 18
  characters and 240 pixels of the layout.
- `SteamNameBox::takes` says whether a name can be a tag: the letters a to z, digits and spaces. The
  box lets the player type others too, and the game refuses them when it has closed.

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
`scene::figure_in` for [the page of the gear](ui-pages.md#the-worn-gear) and [Steam's equipment
window](ui-pages.md#the-equipment-window). It is drawn into a target of its own, a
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
  a time that [the rules](statuses.md) count.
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

## Not as in the game

- The custom breath meter is in neither game.
- The breath meter of Steam is over the place of the portrait on a screen of any size.
  The game has it there only on a screen of 1,280 × 1,024, and
  [out of place](#the-breath-meter-of-steam) on any other.
- In a game of the Collector's Edition neither the breath nor the death of the player
  shows, as in the game.
- The portrait is of the player standing at ease and upright, whatever it does. The game
  takes the pose of the moment.
- The head takes as much of the ring for every body type and on a screen of any size,
  because the camera stands as far off as the head is large. The game has
  [one distance for all](#the-portrait-on-the-player-frame), which cuts the larger heads,
  and it shows less of any head the wider the screen is. Only the perspective still goes
  by the screen.
- The portrait is taken in the frame after the one in which a window changes what the
  player wears, once the scene has dressed the player, and the game takes it two frames
  after. It is taken again when the size of the screen changes, which was not read for the
  game. A player whose model changes with the same gear on keeps the portrait that it had.
- A player without a class has no icon of one on the player frame. The game draws what is
  beside the sheet.
- In a game of Steam nothing but the empty bar of the hit points says that the player is
  dead.
- A name can hold any character, and the game takes one in its own character codes. A
  name with a letter that the font of the game lacks is drawn in
  [the fallback font](#the-fallback-font), where the game shows a gap for that letter, or ß
  for ÿ.
- The bars of the status bar go on to their next bitmaps every 76 ms by the clock, whatever
  the frames of the screen.
- The brightness setting does not brighten the art of the Collector's Edition.
- A text in a bitmap font is cut at the edge of the screen, in the middle of a glyph. The
  game stops before the first glyph that would pass the right edge.
- A text in an atlas font that Steam does not filter is sampled at the nearest texel at any
  scale that is a whole number. The game does it only at a scale of 1 on a screen of 1,024
  rows.
- Only a sprite that asks for it is drawn from the mip levels of its texture, so Steam's
  art is coarse on a screen less than half as high as the 1024 it is drawn for.

## Decided

- **The custom parts are kept apart from the parts of the two games**: all the code of a
  custom part is in `engine/ui/custom`, in the namespace `odl::ui::custom`, with tests
  named `ui_custom_*`. The game program has no more of it than the lines that load it,
  move it on and draw it.
- **The engine draws the UI with a kit of its own**, in `engine/ui`: a renderer of sprites,
  text in both kinds of font, and a few widgets. Dear ImGui stays for the tools of
  developers and for the plain parts.
- **Where a widget goes is written here**, in the code of each part, from what the game
  shows. It is not imported from an executable. This is what lets a Steam install show the
  pages of the Collector's Edition, which its executable no longer has.
- **The art is always read from the install.** None of it is in the repository.
- **Each part is drawn in the coordinates of its own version**, fixed to a corner, an edge or
  the middle of the screen. This is what lets parts of both versions share a screen of any
  shape. A part of Steam is scaled as in the game: down by the height of the screen over
  1024, and across by the width of the 4:3 area over 1280, which makes it a fifteenth wider
  than its bitmaps on a screen of 4:3 or wider. A part of the Collector's Edition is scaled
  by the height of the screen over 600, the height of the screen that the game starts with,
  and filtered when that is not a whole number. The game itself never enlarges it, which
  leaves it too small to use on a large screen.
- **The fallback font is Alegreya**, with Alegreya SC where the font of the game is one of
  small capitals. Both are under the SIL Open Font License and have Latin for all of Europe,
  Vietnamese, Greek and Cyrillic. Chinese, Japanese and Korean are left for later. Its
  glyphs are a texture at the size of the font of the game, scaled as that font is; drawing
  them from their outlines, sharp at any size, is a later improvement.
- **A text is in the fallback font as a whole or not at all**, and never one glyph of it
  among those of the game.
- **Either [screen of a lock or a trap](#the-screen-of-a-lock-or-a-trap) works under the
  rules of either version.** Its button BASH does what the rules of the game say: the
  player tries by itself under those of the Collector's Edition, and each press adds to the
  Bash under Steam's. The bar of Steam's screen stays empty under the rules of the
  Collector's Edition.

## Not there yet

- The widgets, and every part that is not a plain one, but for the status bar, the player
  frame, the compass, the two lock screens, the two message boxes, the pack and the character page
  of the Collector's Edition, the bags, the two windows of the character, the cast bar and the
  notices of Steam, and the custom breath meter.
- The rest of the player frame of Steam: the frame of another creature and the entries of
  the other players.
- A custom part as a mod by itself, written against an API for scripts, in Lua or the
  like. Until the engine has one, a custom part is code of the engine.
- Settings for how the UI is scaled: stretched across as in Steam's game, or not.
- Of [the fallback font](#the-fallback-font): Chinese, Japanese and Korean, which Alegreya
  does not have, and glyphs drawn from their outlines, sharp at any size. It has one weight
  for each of its two styles, whatever the weight of the font of the game.
- The plain windows are drawn by Dear ImGui in a font of its own, without the fallback
  font: the box where a name is typed does not show the letters that this font lacks. The
  name itself keeps them.
- Roles that are still to come: the quick actions (the hot menu, the action bar), the
  minimap, the map, the shop, the text of an item, the main menu, the options and the keys.
- `Inventory` is one role for what is carried and what is worn, and `Character` one role for
  the attributes and the skills. Both versions have a page for each.
- The art of the Steam skin for a game of the Collector's Edition, from a second install.

## Open points

- The colour of the three places where the Collector's Edition's loader is given a key that
  is not written beside the call.
- Where each piece of the Collector's Edition goes. It is read with the part that shows it.
- Whether Steam's program still draws the status bar of the Collector's Edition.
