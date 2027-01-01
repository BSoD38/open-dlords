# The screen of a lock or a trap

Part of [the UI](README.md), which lists the other pages on the subject.

Both versions open a screen over the scene when a player character uses a prop with
[a lock or a trap](../scene-logic.md#the-screen-of-a-lock-or-a-trap). That page says what the player does on the screen,
and what comes of it. The loop of the screen runs the frame of the game as the loop of a page does (1.5C `004dbb40`,
steam `005092a0`). So in both versions, and here,
[the creatures stand still](message-box.md#what-pauses-while-a-box-or-page-is-open) behind the screen, in a game alone. The two
screens are not alike:

| | Collector's Edition | Steam version |
|---|---|---|
| Drawn by | 1.5C `0043f0b0`, each frame of `0043f9c0` | steam `0044cf50`, each frame of `004530d0` |
| Size and place | 350 × 221, centred across, its lower edge 32 pixels above that of the screen | 380 × 433 of [the layout](drawing.md#size-on-the-screen), from 760 across, centred down on 512: its top is at 296 |
| Art | Eight bitmaps of `interface/` and 18 of `interface/traps/`, read at startup | Texture 24, `interface_DL2012/DisarmTrap_DL2012_GUI_V05_RM.bmp`, 1,024 × 512 with an alpha channel |
| Text | The bitmap fonts of the slots 13, 5 and 11, in capitals | The atlas fonts 41, 33, 34, 31 and 35, white, most of it with a capital at the start of each word |
| The other way than the pointer | The button BASH: the player makes an attempt without the pointer | The button BASH, pressed again and again, and a bar that fills |
| A lockpick | The button INVENTORY opens the page of what is carried, to choose one | Three places on the screen, for the three lockpicks of the game |
| Before the pointer starts | The bitmaps of a 3, a 2 and a 1, then of GO! | "...Start In..." between two numbers, then "...Disarm..." between two "Go" |
| The odds | A number in percent | A word, from Easy to Very Hard, and two numbers in percent |
| To leave | The button LEAVE | The button LEAVE, and a cross at the top right |

What both do alike:

- **The nine symbols are the same images**, in three sets: blue-grey, coloured and golden.
  - The Collector's Edition loads the first two sets as bitmaps of 27 × 27, `interface/traps/DEVGD_BW%02d.bmp` and
    `DEVGD_CLR%02d.bmp` from 00 to 08. It does not use the golden `devGD%02d.bmp` of that folder.
  - Steam has all three sets in its texture, 38 × 38 and 40 apart, from 406 across: the blue-grey at 16 down, the
    coloured at 56 and the golden at 96.
- **A place of the ring has the blue-grey symbol until the pointer reaches it**, and the coloured symbol from then on.
  The places are 28 apart in the Collector's Edition, which is the width of a bitmap and 1, and 39 apart in Steam.
- **The pointer is the right edge of a red rectangle** over the ring, which starts at the ring's left edge. The
  rectangle is red 224 at an alpha of 128, as high as the ring, at least 1 pixel wide and no wider than the ring. The
  ring is 195 wide in the Collector's Edition and 272 in Steam.
- **Until the player starts, a black rectangle covers the ring**, at an alpha of 255 less 255 times the second chance
  over 100.
  - In the three seconds before the pointer starts, the rectangle fades: 255 times the milliseconds left over 3,000 is
    added to that alpha and 255 taken off.
  - It is not drawn at 0 or less.
  - It is not drawn while the pointer runs, except in the attempt that the player makes without the pointer in the
    Collector's Edition, which keeps the rectangle as it was.
- **With one symbol to find, a hint of two lines is beside it**, "^ WHEN DEVICE ACTIVE" and "< CLICK DEVICE BUTTON"
  (strings 5084 and 5085 of `D6STRING.DAT`). There is no hint in the attempt that the player makes without the pointer.
- **The kind** is JAMMED for a lock that is jammed and LOCKED for any other lock (strings 5077 and 5078). For a trap it
  is the name of the trap's effect (string 9800 plus the effect).

## In the Collector's Edition

The table lists the pieces in the order in which they are drawn. Places are in pixels from the top left corner of the
frame. A text is placed by its top left corner unless it is centred:

| What | With | Where |
|---|---|---|
| A black rectangle at an alpha of 128, drawn in the scene (1.5C `0040f2c0`) | 308 × 146 | 24, 65 |
| The frame | `DISARMTRAPV3.BMP`, 350 × 221, green where it shows nothing | 0, 0 |
| TRAP, LEVEL and ODDS (strings 5111 to 5113) | Font of slot 5 | 37, 75, then 37, 100, then 143, 100 |
| The title, PICK LOCK or DISARM TRAP (strings 5075 and 5076) | Font of slot 13 | Centred on 175, at 36 down |
| The kind | Font of slot 13 | 86, 75 |
| The level of the record | Font of slot 13 | Centred on 103, at 100 down |
| The odds, a number and `%` | Font of slot 13 | Centred on 209, at 100 down |
| The lockpick that was chosen | The icon of the item on the page of what is carried, or the item's icon for when it is worn if it has one | 254, 69 |
| Four buttons | `DISARM_BLANK.BMP`, 81 × 23, and the button's word in the font of slot 5, centred across, 6 down | 247, and 106 down with 24 more for each |
| The 3, the 2, the 1, then GO! | `DISARM_3.BMP`, `DISARM_2.BMP`, `DISARM_1.BMP`, `DISARM_GO.BMP`, 28 high | Centred on 287, at 127 down |
| The seven places of the ring | 27 × 27, every pixel | 37 and 28 more for each, at 127 down |
| The cover, then the red rectangle | 195 × 27 at the most | 37, 127 |
| A frame for each symbol to find | `DISARM_GREY.BMP` or `DISARM_GOLD.BMP`, 37 × 37 | 32 and 42 more for each, at 164 down |
| The symbol to find | 27 × 27, every pixel | 5 across and 5 down in its frame |
| The hint | Font of slot 11 | 72, 163, then 74, 182 |

- **The buttons** are:
  - PICKLOCK for a lock or DISARM for a trap, which starts the three seconds;
  - BASH, the attempt that the player makes without the pointer;
  - INVENTORY;
  - LEAVE (strings 5079 to 5083).

  The first three are drawn only until the player starts, and not for a lock that is jammed. The 3, the 2, the 1 and the
  GO! appear where those three buttons were, and the GO! stays while the pointer runs.
- **INVENTORY opens the page of what is carried** (page 12 of 1.5C `004ecf40`, the loop of `004dd550`). It lists
  the lockpicks alone. A click on one shuts the page with that lockpick chosen. If the page is shut in another way, none
  is chosen. The page about the lock says
  [what the choice does to the chance](../scene-logic.md#the-screen-of-a-lock-or-a-trap).
  - The screen shows the icon of the chosen lockpick. It is the icon that the item's record has for when it is worn if
    that is not 0, or else the item's icon, and icon 34 for a number outside 0 to 670.
  - The icons are bitmaps of `interface/icons/`, green where they show nothing. Their 671 file names are a table of the
    program, and the import has them in [`icons.odl`](../../formats/tables/icon-table.md).
  - The three lockpicks have a second icon, 66 × 33, which ends 4 pixels above the first button.
  - The buttons are drawn after the icon. So until the player starts, they cover the part of a higher icon that is below
    its upper 37 pixels.
- **The title and the kind are put in capitals** (1.5C `0048a660`), which only changes the letters a to z. The other
  words are already in capitals in their strings.
- **The odds are not the chance.** They are held between 1 and 99.
  - For the attempt with the pointer, they are the chance, with 10 added for each symbol less than three that there is
    to find, and 10 taken off for each symbol more.
  - For the attempt without the pointer, they are that attempt's chance, multiplied by that chance over 100 once for
    each symbol after the first.
- **A symbol to find** is blue-grey in a grey frame, and coloured in a gold frame once it is found. While the pointer
  runs, the grey frames answer a click, over the 37 × 37 of the gold frame.
- The folder has three more buttons with their words painted on, `disarm_leave.bmp`, `disarm_picks.bmp` and
  `disarm_trap.bmp`. The game does not load them.

## In Steam

The table lists the pieces in the order in which they are drawn. Places are in pixels of the layout from the top left
corner of the panel. A text stands on the line that is given:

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
| The three places of the lockpicks | | [The icon of the item](../../formats/tables/icon-table.md#item-icons-in-steam), 52 × 52 | 44 and 54 more for each, at 352 down |
| The hint | | Atlas font 34 | 126 across, on the lines at 275 and 300 |

- **The words of the buttons** are PICKLOCK or DISARM, BASH and LEAVE, in capitals (steam `004a20f0`). The plates of the
  buttons are part of the panel. The first two buttons only answer until the player starts, and not for a lock that is
  jammed. Their words stay.
- **Every other text has a capital at the start of each word**, as
  [the name of the player](player-frame.md#the-player-frame-of-steam) does (steam `004a2210`).
- **What the pointer is over is lit:**
  - A button that answers has the piece of record 140 over its plate, 112 × 27 from 621, 161, at 225 across and 335 down
    with 26 more for each.
  - The cross has record 139, 17 × 17 from 411, 189, at 324, 32.
  - A symbol to find that can be clicked, and a lockpick that can be chosen, have a square of another texture 1 pixel
    across and down from their place. The square is record 27 of texture 6, `CastTime_DL2012_GUI_V2.bmp`, 50 × 50 from
    90, 63.
  - The chosen lockpick keeps that square.
- **The difficulty** goes by the chance of the attempt with the pointer, plus 40 when there is one symbol to find, held
  between 1 and 99: Very Hard below 25, Hard below 50, Moderate below 75, Easy from there (strings 5232 down to 5229).
  After the word come that number and the chance of the Bash, as ` (40%/25%)`.
- **The bar of the Bash shows the left part of its piece**: the width of the piece times how far the Bash is, over 100,
  and at least 1 pixel. It shows nothing while the Bash is at 0.
- **A symbol to find is coloured**, and golden once it is found. While the pointer runs, a symbol that is not found
  answers a click over the 56 × 56 of its frame.
- **The three places are for Lockpicks, Master Lockpicks and Magic Lockpicks** in that order, the items 198, 615
  and 230. A place shows its item while the character carries it, and answers a click until the player starts. A click
  on the chosen lockpick puts it back, and a click on another chooses that one.
- **A lock that jams while the screen is open** is shown as jammed from then on. The state of the player at steam
  `03412760` is then 2.
- The cross and LEAVE do the same.

## What this engine does

### The lock screen

`ui::LockScreen` (`engine/ui/lock_screen.h`) draws [the screen of the Collector's Edition](#in-the-collectors-edition)
as sprites, scaled by the height of the screen over 600. It draws from a plain account of an attempt
(`LockScreen::Attempt`), which holds what `rules::LockAttempt` says of itself. It has every piece of the table, in the
order of the game:

- the black rectangle behind the screen and the frame,
- the words, the level and the odds,
- the icon of the lockpick that was chosen,
- the buttons and the countdown,
- the ring with its cover and its pointer,
- the symbols to find and the hint.

The rectangles of one colour are a white texel that the colour of the sprite multiplies. A symbol that the game does not
have is left out.

`Ui` reads the art, the three bitmap fonts and the words of the screen when the part of the Collector's Edition shows
the role `Lock`. The part does that unasked in a game of the Collector's Edition, and in a game of Steam when somebody
asks for it, because both installs have the files. While the player is at a lock or a trap, `Ui::draw` adds the sprites
of the screen from [the attempt of the game program](../scene-logic.md#what-this-engine-does).

With the part, `Ui` reads every icon of an item that [`icons.odl`](../../formats/tables/icon-table.md) names, into one
texture. The icon on the screen is the one that the game picks for the item (`Ui::lock_screen_icon`), scaled as the
screen is. A game of Steam instead has [the icons of its atlases](#the-lock-screen-of-steam), 52 × 52, and the chosen
item has the icon that Steam's screen gives it.

`LockScreen::pressed` says what a place of the screen is for, in the way that the game gives the screen its places to
press while it draws it (1.5C `0049d5e0`). Such a place is a button that is drawn, over the 81 × 23 of its bitmap, or,
while the pointer runs and the player plays, a symbol still to find, over the 37 × 37 of the gold frame. `Ui::handle`
calls it at a press of the left mouse button, with the place of the mouse in pixels of the screen, and does to the
attempt what the answer says.

INVENTORY opens [the pack](pages-collectors.md) with the lockpicks alone. A click on one chooses it and closes the pack.
In a game of Steam, INVENTORY opens [the bags](pages.md#what-this-engine-does), which choose nothing. If the settings
ask for [the plain window](../../playing.md#the-windows) of what the player carries, each lockpick there has a button to
choose it, and the chosen one has a button to put it back. Esc leaves, as LEAVE does.

In a game of Steam the label of the odds is the word of that install, Difficulty, which is wider than the 40 pixels that
the frame has for it. A word that is too wide for that place is drawn as narrow as the place.

### The lock screen of Steam

`ui::SteamLockScreen` (`engine/ui/steam_lock_screen.h`) draws [the screen of Steam](#in-steam) from the same account of
an attempt. A game of Steam has this screen unless the settings ask for another. A game of the Collector's Edition can
have it with [the folders of both versions](../rulesets.md#giving-the-game-both-folders). It has every piece of the table, in the
order of the game, and lights what the mouse is over.

`ui::SteamLayout` (`engine/ui/steam_layout.h`) has
[how large the layout is on the screen](drawing.md#size-on-the-screen), for this part and for
[the player frame](player-frame.md#the-player-frame). On a wide screen the panel is in the middle area, while the player
frame is at the left edge of the screen. As on the player frame, each side of a piece is rounded to a pixel by itself,
and the texts are scaled and not rounded.

`Ui` reads the two textures, the five atlas fonts and the words of the screen when the part shows the role. With them,
`Ui` reads the three atlases of the icons of the items, and keeps a region for each of the 671 icon numbers:
`ui::SteamItemIcons` (`engine/ui/item_icons.h`) says
[where an icon is](../../formats/tables/icon-table.md#item-icons-in-steam). An item has the icon
of its record, never the one for when it is worn, and icon 0 for a number outside 0 to 670 (steam `0044dc56`).

`SteamLockScreen::pressed` says what a place of the screen is for:

- a button that answers,
- the cross,
- a symbol still to find, while the pointer runs,
- the place of a lockpick that the character carries, until the player starts.

`Ui` keeps the place of the mouse. At each frame it asks what the mouse is over, and that is lit. At a press of the left
button it does what the answer says. A press on the place of a lockpick chooses that lockpick (`Play::choose_for_lock`),
and a press on the chosen one puts it back.
