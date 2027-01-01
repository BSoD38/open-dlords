# The screen of a lock or a trap

Part of [the UI](README.md), which lists the other pages on the subject.

Both versions open a screen over the scene when a player character uses a prop with [a
lock or a trap](../scene-logic.md#the-screen-of-a-lock-or-a-trap). What the player does on
it, and what comes of it, is written there. Its loop runs the frame of the game as the loop of
a page does (1.5C `004dbb40`, steam `005092a0`), so in both versions, and here, [the creatures
stand still](message-box.md#what-stands-still-meanwhile) behind it, in a game alone. The two screens
are not alike:

| | Collector's Edition | Steam version |
|---|---|---|
| Drawn by | 1.5C `0043f0b0`, each frame of `0043f9c0` | steam `0044cf50`, each frame of `004530d0` |
| Size and place | 350 × 221, centred across, its lower edge 32 pixels above that of the screen | 380 × 433 of [the layout](drawing.md#how-large-it-is-on-the-screen), from 760 across, centred down on 512: its top is at 296 |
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

## In the Collector's Edition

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
  chance](../scene-logic.md#the-screen-of-a-lock-or-a-trap) is there. The item that was chosen
  has its icon on the screen, whatever its kind: the one that its record has for when it is
  worn if that is not 0, else its icon, and icon 34 for a number outside 0 to 670. The
  icons are bitmaps of `interface/icons/`, green where they show nothing. Their 671 file
  names are a table of the program, and the import has them in
  [`icons.odl`](../../formats/tables/icon-table.md). The three lockpicks have a second icon, 66 × 33,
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

## In Steam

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
| The three places of the lockpicks | | [The icon of the item](../../formats/tables/icon-table.md#the-icons-of-the-items-in-the-steam-edition), 52 × 52 | 44 and 54 more for each, at 352 down |
| The hint | | Atlas font 34 | 126 across, on the lines at 275 and 300 |

- **The words of the buttons** are PICKLOCK or DISARM, BASH and LEAVE, in capitals
  (steam `004a20f0`). The plates of the buttons are part of the panel. The first two answer
  only until the player starts, and not for a lock that is jammed; their words stay.
- **Every other text has a capital at the start of each word**, as [the name of the
  player](player-frame.md#the-player-frame-of-steam) has (steam `004a2210`).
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

## What the code here does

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
[the attempt of the game program](../scene-logic.md#what-the-code-here-does).

With the part, `Ui` reads every icon of an item that
[`icons.odl`](../../formats/tables/icon-table.md) names, into one texture. The icon on the screen is
the one that the game picks for the item (`Ui::lock_screen_icon`), scaled as the screen is.
A game of Steam has [the icons of its atlases](#the-lock-screen-of-steam) instead, 52 × 52,
and the item that was chosen has the icon that Steam's screen gives it.

`LockScreen::pressed` says what a place of the screen is for, as the game gives the screen
its places to press while it draws it (1.5C `0049d5e0`): a button that is drawn, over the
81 × 23 of its bitmap, or a symbol still to find while the pointer runs and the player
plays, over the 37 × 37 of the gold frame. `Ui::handle` asks it at a press of the left mouse
button, with the place of the mouse in pixels of the screen, and does to the attempt what
the answer says. INVENTORY opens [the plain window](../../playing.md#the-windows) of what
the player carries, where each item has a button to choose it for the lock or the trap, and
the one that was chosen a button to put it back. In a game of Steam it opens [the
bags](pages.md#what-the-code-here-does), which choose nothing, unless the settings ask for the
plain window. Esc leaves, as LEAVE does.

In a game of Steam the word for the odds is the one of that install, Difficulty, which is
wider than the 40 pixels that the frame has for it. A word that is too wide for that place
is drawn as narrow as the place.

### The lock screen of Steam

`ui::SteamLockScreen` (`engine/ui/steam_lock_screen.h`) draws [the screen of Steam](#in-steam)
from the same account of an attempt, and is what a game of Steam has unless the settings ask
for another. It has every piece of the table, in the order of the game, and lights what the
mouse is over. `ui::SteamLayout` (`engine/ui/steam_layout.h`) has
[how large the layout is on the screen](drawing.md#how-large-it-is-on-the-screen), for this part and
for [the player frame](player-frame.md#the-player-frame). The panel is in the middle area of a wide screen,
where the player frame is at the left edge of the screen. As on the player frame, each side
of a piece is rounded to a pixel by itself, and the texts are scaled and not rounded.

`Ui` reads its two textures, its five atlas fonts and its words when the part shows the
role. With it, `Ui` reads the three atlases of the icons of the items, and keeps a region
for each of the 671 icon numbers: `ui::SteamItemIcons` (`engine/ui/item_icons.h`) says
[where an icon is](../../formats/tables/icon-table.md#the-icons-of-the-items-in-the-steam-edition).
The item has the icon of its record, never the one for when it is worn, and icon 0 for a
number outside 0 to 670 (steam `0044dc56`).

`SteamLockScreen::pressed` says what a place of the screen is for: a button that answers,
the cross, a symbol still to find while the pointer runs, or the place of a lockpick that
the character carries, until the player starts. `Ui` keeps the place of the mouse. At each
frame it asks what the mouse is over, which is lit, and at a press of the left button it
does what the answer says. A press on the place of a lockpick chooses that lockpick
(`Play::choose_for_lock`), and a press on the one that is chosen puts it back.
