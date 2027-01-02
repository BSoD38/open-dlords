## The page of Steam

Steam shows the moon bridge as a panel in the middle of the screen, over the scene. Its upper half is a book of the
bridges that the player knows: the name of one bridge and its three runes, with an arrow at each side that turns to
another bridge. Its lower half is the dial: the runes that the player knows, a row for the three runes that the player
chooses, and the buttons ACTIVATE, CLEAR and LEAVE. The book only reminds the player of the runes. The player has to
choose them on the dial.

**Source:** the code of Steam that draws the page (`00506c90`) and that runs it (`0050c740`), and the texture of the
page. Nothing here was compared with the running game.

### The art

| Texture of [Steam's table](README.md#what-the-two-versions-have) | File, of `interface_DL2012/` | What the page takes from it |
|---|---|---|
| 29, with an alpha channel, 1,024 × 512 | `MoonBridge_DL2012_GUI_V05_RM.bmp` | The panel and every piece but one |
| 6, with an alpha channel | `CastTime_DL2012_GUI_V2.bmp` | A light blue square, the same one as on [the lock screen](lock-screen.md#in-steam) |

- **The runes** are in two rows of texture 29, from 412 across. Each is 38 × 38, and the next one is 40 further right.
  The upper row, at 28 down, has them on violet. The lower row, at 68 down, has them on black. The rules number the
  runes from 0 to 8, and rune 0 is the leftmost.
- The texture has a tenth rune in each row and two more square frames. The page draws neither.
- Texture 29 is of group 2 of the table, so the game reads it when the page is first drawn.

### The pieces

The panel is 380 × 433 pixels of [the layout](drawing.md#size-on-the-screen) and is centred on it: its top left corner
is at 450, 296. On a wide screen it is in the middle area.

The table lists the pieces in the order in which they are drawn. Places are in pixels of the layout from the top left
corner of the panel. A text stands on the line that is given:

| What | Record | In the texture | Where |
|---|---|---|---|
| The panel | 177 | 380 × 433 at 0, 0 | 0, 0 |
| The title, Moon Bridge (string 5066) | | Atlas font 41 | Centred on 184, on the line at 46 |
| The name of the bridge that the book shows (strings 8900 to 8905) | | Atlas font 35 | Centred on 188, on the line at 156 |
| The three runes of that bridge, in their order | 183 | 38 × 38, of the lower row | 132 and 39 more for each, at 82 down |
| A frame for each chosen rune | 179 | 56 × 56 at 411, 226 | 107 and 54 more for each, at 179 down |
| The chosen rune | 183 | 38 × 38, of the upper row | 8 across and 8 down in its frame |
| The nine places of the dial | 183 | 38 × 38 | 51 and 54 more for each column, 251 and 54 more for each row |
| The square on a rune of the dial | 27, of texture 6 | 50 × 50 at 90, 63 | 6 left of the rune and 6 above it |
| The arrow under the pointer | 181, 182 | 44 × 32 at 60, 457 and at 273, 457 | 60, 134 and 273, 134 |
| The plate of the button under the pointer | 180 | 112 × 26 at 621, 161 | 225, and 288 down with 26 more for each |
| The words of the three buttons (strings 5263 to 5265) | | Atlas font 33, 34 or 49 | Centred on 278, on the line at 304 and 26 more for each |
| The cross under the pointer | 178 | 17 × 17 at 411, 189 | 324, 32 |

- **The arrows, the plates of the buttons and the cross are part of the panel.** The pieces of the table are their lit
  versions, drawn over them while the pointer is there.
- **Every text is drawn in white**, which leaves [an atlas font](../../formats/fonts.md#atlas-fonts) in its own
  colour: the fonts 41, 35 and 34 are white, 33 is gold and 49 is red.
- **The title and the name have a capital at the start of each word** (`004a2210`). **The words of the buttons are in
  capitals** (`004a20f0`): ACTIVATE, CLEAR and LEAVE.
- **The dial has three places in a row.** Rune 0 is at the top left, rune 2 at the top right and rune 8 at the bottom
  right. A place shows its rune only when a bridge that the player knows has that rune. Any other place is empty.
- **A rune of the dial is on black until it is chosen.** A chosen rune is on violet and has the square. The rune under
  the pointer has the square too.
- **ACTIVATE is red**, in font 49, until three runes are chosen. From then on it is gold, in font 33, as CLEAR and
  LEAVE always are. The word of the button under the pointer is white, in font 34.

### What the player does

Only a press of the left mouse button does anything:

| Press on | What happens |
|---|---|
| A rune of the dial that is not chosen | It becomes the next chosen rune. With three runes chosen, nothing happens |
| The left arrow, the right arrow | The book turns to the bridge before or after the one that it shows, among the bridges that the player knows, in the order of the table of the bridges. After the last comes the first |
| ACTIVATE, with three runes chosen | [The travel starts](#what-activate-does) |
| CLEAR | No rune is chosen any more |
| LEAVE, the cross | The page closes, and nothing else happens |

- **A place answers over the rectangle of its piece**, scaled as the piece is, and one pixel further at the right and
  at the bottom (`004b5930`, `004b5aa0`). The places are the runes of the dial that are not chosen, the two arrows,
  the three buttons and the cross. ACTIVATE is no place until three runes are chosen.
- **A chosen rune cannot be chosen again**, and a single rune cannot be taken back: CLEAR takes all of them back.
- **No key does anything.** The loop of the page reads the mouse alone (`004b5b00`, `004b5fb0`).
- **No press makes a sound.**
- **The pointer** is the arrow. The page puts it [150 pixels of the layout to the right of the middle of the
  screen](hud.md#where-the-pointer-appears), as Steam's windows do.
- The action bar and the rest of the screen answer no press while the page is open.

### What ACTIVATE does

1. At the press, the game launches the effect of kind 121 at the bridge where the player stands. The effect goes from
   512 units above [the ground](../monsters-and-items.md#setting-an-object-down) to 1,024 units higher. Cue 63 plays
   at the upper point (`00469120`, called at `0050cad7`).
2. The page stays open for 3,000 ms. It is drawn as before, but nothing is lit and no press is answered, not even on
   LEAVE.
3. In the first frame with less than 1,000 ms left, cue 60 plays at the upper point, as [a sound at a
   place](../audio.md#casts-and-effects) (`0050c94d`).
4. When the time is up, the page closes, and the game looks for the bridge that has the three chosen runes in this
   order (`00506c30`):

| The three runes | What happens |
|---|---|
| Are those of no bridge, or of the bridge where the player stands | Nothing, and no notice |
| Are those of a bridge whose world flag is set | The notice of string 5070, that the destination is blocked |
| Are those of a bridge that the player does not know | The notice of string 5069, which reads the same |
| Are those of another bridge that the player knows | The notice of string 5068 with the name of the bridge, and the player is put at that bridge (`004c0dc0`) |

The world flag is tested first. So a bridge whose flag is set gives string 5070 even when the player stands at it or
does not know it. The notices are [those of Steam](notices.md#what-gives-a-notice-in-steam).

### When it comes and goes

- **It opens** when the rules grant the use of the prop of a bridge (`004c7060`). The main loop then runs the page in
  place of the next frame of play, as page 17 (`00456a9e`, `0050cf00`).
- **As it opens**, the page does what decides which runes are on the dial (`0050c7d7` to `0050c8ba`):
  - the player learns the bridge of the prop. If the prop is none of the six, the page takes the first bridge;
  - a player who carries the item that the record of the sixth bridge names learns that bridge;
  - the player knows these bridges and those that any player of the game has learned (`004c7110`);
  - no rune is chosen, and the book shows the bridge where the player stands.
- **It closes** at LEAVE or the cross, 3,000 ms after ACTIVATE, and when the game is no longer in play or a change of
  segment is under way (`004519e0`). Only the second way leads to a travel.
- **As it closes**, it tells the rules that the bridge is free again (`004c7290`).
- **A saved game keeps nothing of the page.** The chosen runes and the bridge that the book shows are lost when the
  page closes. The bridges that a player has learned are part of the character.

### Behind the page

The loop of the page runs the frame of a page (`005092a0`), as the lock screen does. So [the creatures stand still and
no random encounter starts](message-box.md#what-pauses-while-a-box-or-page-is-open) in a game alone, and everything
else goes on. This is what lets the effect of ACTIVATE play during its three seconds.

That frame draws the scene with its notices, [the player frame](player-frame.md#the-player-frame-of-steam), [the
action bar](quick-slots.md#the-action-bar-of-steam) and the minimap (`0044b010`). Nothing darkens the scene. The
windows and the bags of Steam are not drawn by that frame, so they do not show behind the page: *inferred from the
code*.

### Showing the game of the other version

The rules of the travel are the same in both versions, as far as the loops of the two pages show (1.5C `004ea740`):
what the player learns as the page opens, which bridge three runes name, the two refusals, the effect, the two cues and
the three seconds. The pages differ in how the player gets there:

| | Collector's Edition | Steam version |
|---|---|---|
| The travel starts | With the third rune | With ACTIVATE |
| A rune chosen by mistake | Stays | CLEAR takes all runes back |
| The bridges on the page, in a game of several players | Those that the player has learned | Those that any player has learned |

So the page of Steam can show a game of the Collector's Edition, and the other way round, if the rules take the choice
of a rune, the clearing and the start of the travel as three separate steps.

### What this engine does

`ui::SteamMoonBridgePage` (`engine/ui/steam_moon_bridge_page.h`) draws [the page of Steam](#the-page-of-steam) as
sprites, in the middle area of the screen and scaled as [Steam's layout](drawing.md#size-on-the-screen) is. It draws
from a plain account of what the player has done at the bridge (`SteamMoonBridgePage::State`):

- the name and the three runes of the bridge that the book shows,
- which runes the dial shows,
- the runes that the player has picked, in the order of the picks,
- whether the wait after ACTIVATE is under way.

It has every piece of [the table](#the-pieces), in the order of the game. A rune that the game does not have is left
out.

`SteamMoonBridgePage::pressed` says what a place of the screen is for: a rune of the dial that is shown and not picked,
an arrow, a button or the cross. ACTIVATE answers only with three runes picked, and nothing answers during the wait.
What would answer a press at the place of the pointer is lit. A place answers over the rectangle of its piece in the
layout, without the pixel further at the right and at the bottom that the game gives it.

The game program does not show this part yet.

### Addresses

| What | Steam |
|---|---|
| Draws the page | `00506c90` |
| The loop of the page | `0050c740` |
| Opens a page by its number, here 17 | `0050cf00`, from `00456a9e` |
| Asks for the page when the rules grant the bridge | `004c7060` |
| Which bridge a prop is | `00506b70` |
| The next known bridge, before or after | `00506bc0` |
| Which bridge three runes name | `00506c30` |
| Draws a piece by its record, and by six numbers | `004f7e00`, `004f7a40` |
| The records 177 to 183 | `00789460` |
| Adds a place that answers a press, finds the place under the pointer | `004b5930`, `004b5aa0` |
| Reads the mouse on a page | `004b5b00`, `004b5fb0` |
| What the pointer is over | `007dabb4` |
| The state of the nine runes: bit 0 on the dial, bit 1 chosen | `00be9900` |
| The frame of a page | `005092a0` |
| Whether a page has to close | `004f9480`, `004519e0` |
| Launches the effect, plays cue 60 | `00469120`, `004c0750` |
| Asks for the travel, frees the bridge | `004c0dc0`, `004c7290` |

### Open points

- Whether the player can walk behind the page. [The frame of a page reads the keys of
  play](message-box.md#what-pauses-while-a-box-or-page-is-open), which is an inference.
- How the effect of kind 121 looks at a bridge, and how much of it the panel hides.
- What the tenth rune and the two spare frames of the texture were meant for.
- What the number at `008b85a4` is, which the page sets to 0 as it opens and as it closes.
- What the other players of a network game see of the page.
