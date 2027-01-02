# The page of the Moon Bridge

A Moon Bridge takes a player to another Moon Bridge. The player says where to go by clicking three runes, in the order
that belongs to the other bridge. The page shows the runes that the player knows, and it can show the three runes of
every bridge that the player has learned.

Part of [the UI](README.md), which lists the other pages on the subject. [Moon Bridges](../moon-bridge.md) has the
rules of the travel: the six bridges and their runes, what a player learns, the departure, and where three runes lead.

**Source:** the code of both versions that draws the page and that runs it, and the texture of Steam's page; not
compared with the running game.

## The page of the Collector's Edition

The page is a frame of 313 × 242 pixels in the middle of the screen, over the scene (1.5C `004ea740`, drawn by
`004ea3a0`). It has three parts:

- **The dial**, at the left: three rows of three places, one place for each of the nine runes. The player clicks
  runes here.
- **The bridge here**, at the upper right: the name of the bridge that the player has used, and its three runes.
- **The list**, at the lower right: the name of one bridge that the player has learned, between two arrows, and the
  three runes of that bridge. The list is a reminder. It does not choose where the player goes.

To travel, the player clicks the three runes of another bridge on the dial, in their order. Three seconds after the
third click the page closes, and the player is at that bridge.

### When the page opens and closes

| What happens | What it does |
|---|---|
| A player who carries item 118 uses the prop of a Moon Bridge (`0044387a`) | Opens the page, which is page 17 of `004ecf40` |
| A player without that item uses the prop | Message 5000, which asks for an item, on [the message bar](notices.md#the-bar-of-the-collectors-edition). No page opens |
| A click on the cross, Escape, or the key of JUMP | Closes the page. Nothing else happens |
| The third click on a rune | Starts [the wait](#the-wait-and-what-follows) of three seconds, and then the page closes |
| The player leaves play, or the segment changes (`004dbbe0`) | Closes the page at once, even during the wait. The player does not travel |

- **The game of the host answers the use of the prop** (`004ad0b0`). In a game alone it always opens the page. In a
  game of several players it can refuse:
  - with message 5010, the bridge is blocked, while another player has the page of a bridge open;
  - with message 5153, the party is incomplete, while a player is more than 3,584 units from the prop (`0045f9e0`).
- **The page teaches the player the bridge here** as it opens, before it draws anything. A player who carries the
  item of the last bridge of the table is taught that bridge as well.
- **The dial is made once, as the page opens.** Nothing that the player learns later changes the dial of an open page.
- **Behind the page** the creatures and the random encounters stand still in a game alone, and the player cannot
  walk, as [behind every page](message-box.md#what-pauses-while-a-box-or-page-is-open). Effects and sounds go on.
- **The pointer is shown**, and the page puts it at [its place](hud.md#where-the-pointer-appears) each time it
  opens. The page empties the commands when it opens and when it closes (`004dbaa0`), so the Escape that closes the
  page does not open the menu.
- **The art is read each time the page opens** and released when it closes (`004ea1b0`, `004ea240`).

### Where everything goes

The frame is centred on the screen: its top left corner is at half the width of the screen less 156, and half the
height less 121. On a screen of 800 × 600 that is 244, 179. Places in the two tables are in pixels from that corner.
The first table lists the pieces in the order in which they are drawn:

| What | With | Where |
|---|---|---|
| The frame | `interface/MoonRunes/MOONGATE00.BMP`, 313 × 242, green where it shows nothing | 0, 0 |
| The title, MOON BRIDGE (string 5066), in capitals | Font of slot 13 | Centred on 158, at 33 down |
| The caption of the dial, MOON GLYPHS (string 5067), in capitals | Font of slot 13 | Centred on 76, at 63 down |
| The name of the bridge here (string 8900 plus the number of the bridge) | Font of slot 13 | Centred on 222, at 63 down |
| The three runes of the bridge here, in their order | The dark bitmaps, 35 × 35 | 165 and 40 more for each, at 86 down |
| The name of the bridge of the list, cut to the first characters that fit in 97 pixels and then put in capitals | Font of slot 13 | Centred on 222, at 143 down |
| The three runes of the bridge of the list, in their order | The dark bitmaps | 165 and 40 more for each, at 166 down |
| The dial: each rune that the player knows | The dark bitmap, or the lit bitmap once the rune is clicked | 19 and 40 more for each column, at 86 down and 40 more for each row |
| The lit cross, while the pointer is on the cross | `interface/REDXGLOW.BMP`, 20 × 20, green where it shows nothing | 268, 17 |

These areas answer a click:

| What | Rectangle |
|---|---|
| The arrow to the left of the list | 17 × 17 at 153, 140 |
| The arrow to the right of the list | 17 × 17 at 275, 140 |
| A rune of the dial that is shown and not lit | 35 × 35 at its place |
| The cross | 29 × 29 at 264, 15 |

- **The frame has everything else painted on it:** the plates of the texts, the nine places of the dial, the two
  rows of three places, the two arrows and the cross.
- **A text is placed by its top left corner.** "Centred on 158" gives the middle of the text's width, and the text
  starts at 158 less half of its width, with the half rounded down (`00460220`, `004603f0`).
- **All texts are in the [font of slot 13](../../formats/fonts.md#how-the-game-loads-and-draws-the-bitmap-fonts)**,
  `DAKFNT12`, in the colours of its palette. The game asks for colour 15 of the text, which changes nothing in this
  font.
- **The capitals** only change the letters a to z (`0048a660`). The name of the bridge here is drawn as its string
  has it, and it is not cut.
- **The six names** are the strings 8900 to 8905, in the order of the table of the bridges.
- **Every bitmap is read with pure green as what shows nothing** (`004027e0`). A rune has green in its four
  corners.
- **One texel is one pixel**, as [everywhere in the Collector's Edition](drawing.md#size-on-the-screen), so the page
  keeps its size on a screen of any size.

### The runes and the dial

- **There are nine runes, numbered 0 to 8.** Each has two bitmaps of 35 × 35 in `interface/MoonRunes/`:
  - the dark one, `MOONGATE_RUNE%c_drk.BMP`, shows the sign on black;
  - the lit one, `MOONGATE_RUNE%c.BMP`, shows the same sign on violet.

  The letter in the name is A for rune 0 and goes up to I for rune 8. The folder has a tenth pair, with J, which
  the game does not read.
- **A bridge has three runes in an order.** The order is part of the bridge: the same three runes in another order
  are not that bridge.
- **The place of a rune on the dial** is its number: rune 0 is at the top left, rune 2 at the top right and rune 8
  at the bottom right.
- **The dial only shows the runes that the player knows.** A player knows a rune when a bridge that the player has
  learned has the rune among its three. The place of any other rune stays empty.
- **The two rows at the right always show the dark bitmaps**, whatever is lit on the dial.

### What a click, a key and the pointer do

| The player | What happens |
|---|---|
| Clicks a dark rune of the dial | The rune is lit and is the next of the three runes that the player chooses. A lit rune no longer answers, so no rune can be chosen twice, and none can be taken back |
| Clicks the third rune | [The wait](#the-wait-and-what-follows) starts |
| Clicks the arrow to the right of the list | The list shows the next bridge of the table that the player has learned, and after the last bridge the first |
| Clicks the arrow to the left | The same, the other way round |
| Clicks the cross, or presses Escape or the key of JUMP | The page closes |
| Moves the pointer over the cross | The cross is lit |
| Does anything during the wait | Nothing. No click and no key is read, and the cross is not lit |

- **A click is a press of the left button.** The areas are tested in the order in which the page sets them: the two
  arrows, the runes, the cross (`0049d5e0`, `0049d6a0`).
- **The list starts with the bridge here.** A player who has learned no other bridge sees the bridge here twice, and
  the arrows change nothing.
- **The runes that the player has chosen show nowhere but on the dial**, where they are lit. The page does not show
  their order.
- **No other key works the page.** The keys are read as every page reads them (`0043dc20`).

### The wait, and what follows

The third click starts a wait of 3,000 ms. The page stays as it is during the wait.

| When | What happens |
|---|---|
| At the third click | [Effect 121](../effects/lights.md#the-kinds-that-are-lit), which lasts three seconds, is launched at the bridge here with cue 63 (`004545a0`) |
| When less than 1,000 ms are left | Cue 60 is played (`004a6ed0`) |
| When nothing is left | The page closes, and the three runes are looked up |

- **The effect starts 512 units above the ground** at the place that the table has for the bridge here
  (`00445d80`), and is aimed at a place 1,024 units above that. Both cues play at the upper place, in [category
  4](../audio.md#categories).
- **The effect and the cues play whatever the three runes are.**

What the three runes lead to, in the order in which the player clicked them (`004ea330`):

| The three runes are | What happens |
|---|---|
| Those of no bridge, or those of the bridge here | Nothing. The page closes without a word |
| Those of a bridge that is blocked as a destination | Message 5070, the destination is blocked, on the message bar |
| Those of a bridge that the player has not learned | Message 5069, which reads the same |
| Those of another bridge that the player has learned | Message 5068, the destination and the name of the bridge, and the player is put at that bridge (`004a7540`) |

The test for a blocked bridge comes first. So the runes of the bridge here give message 5070 while that bridge is
blocked, and so do the runes of a blocked bridge that the player has not learned.

A player can choose the runes of a bridge that it has not learned, when other bridges have taught it the three runes.

### What the page keeps, and what a saved game keeps

- **Which bridges a player has learned** is one byte of the character, with one bit for each bridge of the table. It
  is byte 122 of [the quests of the character sheet](../../formats/saved-games.md#the-character-sheet), so it is saved
  with the character. In a network game the byte is sent to the other games when it changes (`004a90d0`).
- **The page itself keeps nothing.** The runes that the player has chosen, the bridge that the list shows and the
  time of the wait live only while the page is open. The game is saved from the menu, and [the menu cannot open
  over a page](menus.md).
- **One number of the game says that a bridge is in use.** The host sets it when it lets a player open the page, and
  the page clears it as it closes (`004ad1f0`).

### A game of the other version

The page of the Collector's Edition can show a game of Steam, and the page of Steam a game of the Collector's
Edition, as far as the rules go:

- **The rules of the travel are the same** in the loop of Steam's page (steam `0050c740`): the table of six bridges
  with three runes each, what a player learns as the page opens, which runes the dial shows, the list and its
  arrows, the wait of 3,000 ms with effect 121 and the cues 63 and 60, the four outcomes and their messages.
- **A Steam install has the art of this page**, with the same bytes: the 21 bitmaps of `interface/MoonRunes/` and
  the lit cross.

The two pages differ in how the player works them, and the rules have to allow both ways:

| | Collector's Edition | Steam version |
|---|---|---|
| What starts the wait | The third click on a rune | The button ACTIVATE (string 5263), which answers once three runes are chosen |
| Taking a rune back | Not possible | The button CLEAR (string 5264) lets go of all chosen runes |
| Keys | Escape and the key of JUMP close the page | The page reads no key |

One rule differs, and only in a game of several players: in Steam a bridge that any player of the game has learned
counts as learned for the player who opens the page (steam `004c7110`). In the Collector's Edition only the bridges
of that player count.

### Addresses

| What | 1.5C |
|---|---|
| The page: its loop | `004ea740` |
| Draws the page, and sets the areas that answer a click | `004ea3a0` |
| Reads the art; releases it | `004ea1b0`; `004ea240` |
| Finds the bridge that a prop is | `004ea270` |
| Turns the list to the next learned bridge | `004ea2c0` |
| Finds the bridge of three runes | `004ea330` |
| The table of the bridges | `00658f90` |
| The use of the prop asks for the item | `0044387a` |
| Asks the host; the host answers; the answer opens the page or gives a message | `004ad150`; `004ad0b0`; `004ad010` |
| Play opens the page that was asked for | `00444e5c` |
| Opens a page by its number, 17 for this page | `004ecf40` |
| Sets the bridge free for the other players | `004ad1f0` |
| The frame of a page; whether the page has to close | `004dbb40`; `004dbbe0` |
| Sets an area that answers a click; says which area the pointer is on | `0049d5e0`; `0049d6a0` |
| Puts a message on the bar | `005380d0` |
| Puts the player at a bridge | `004a7540` |

## The page of Steam

Steam shows the moon bridge as a panel in the middle of the screen, over the scene. Its upper half is a book of the
bridges that the player knows: the name of one bridge and its three runes, with an arrow at each side that turns to
another bridge. Its lower half is the dial: the runes that the player knows, a row for the three runes that the player
chooses, and the buttons ACTIVATE, CLEAR and LEAVE. The book only reminds the player of the runes. The player has to
choose them on the dial.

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
  [The page of the Collector's Edition](#a-game-of-the-other-version) has neither button.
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

### Addresses in Steam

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

## What this engine does

`ui::MoonBridgePage` (`engine/ui/moon_bridge_page.h`) draws [the page of the Collector's
Edition](#the-page-of-the-collectors-edition) as sprites, in the middle of the screen and scaled by the height of the
screen over 600. It draws from a plain account of what the player has done at the bridge (`MoonBridgePage::State`):

- the name and the three runes of the bridge here, and of the bridge of the list,
- which runes the dial shows, and which of them the player has chosen,
- whether the wait is under way.

It has every piece of [the table](#where-everything-goes), in the order of the game. A rune that the game does not
have is left out.

`MoonBridgePage::pressed` says what a place of the screen is for: an arrow of the list, a rune of the dial that is
shown and not chosen, or the cross. Nothing answers during the wait. The cross is lit while the pointer is on it and
the cross answers.

`ui::SteamMoonBridgePage` (`engine/ui/steam_moon_bridge_page.h`) draws [the page of Steam](#the-page-of-steam) as
sprites, in the middle area of the screen and scaled as [Steam's layout](drawing.md#size-on-the-screen) is. It draws
from a plain account of its own (`SteamMoonBridgePage::State`):

- the name and the three runes of the bridge that the book shows,
- which runes the dial shows,
- the runes that the player has picked, in the order of the picks,
- whether the wait after ACTIVATE is under way.

It has every piece of [the table](#the-pieces), in the order of the game. A rune that the game does not have is left
out.

`SteamMoonBridgePage::pressed` says what a place of the screen is for: a rune of the dial that is shown and not picked,
an arrow, a button or the cross. ACTIVATE answers only with three runes picked, and nothing answers during the wait.
What would answer a press at the place of the pointer is lit.

`Ui` shows one of the two parts while a player is at a bridge (`game/ui_moon_bridge.cpp`), with the art, the fonts and
the texts of the install, and the names of the bridges from the texts of the game:

- **In a game of either version.** A game shows the page of its own version, and the page of the other version to a
  player who asks for that skin. The page of Steam needs the folder of Steam. The plain window of the role is then
  not shown.
- **A click goes to the rules.** An arrow turns the list, the cross leaves the bridge, and a rune is picked. On the
  page of the Collector's Edition the third rune starts the departure, in a game of Steam too. On the page of Steam
  ACTIVATE starts the departure, CLEAR takes the picks back and LEAVE leaves the bridge, in a game of the Collector's
  Edition too.
- **Escape and the key that jumps leave the bridge** on the page of the Collector's Edition, in a game of Steam too.
  On the page of Steam, Escape does what LEAVE does, in a game of either version, and the key that jumps does
  nothing. No other key does anything while a page is open, and no key does anything during the wait.
- **The pointer is shown**, and put at [the place that the game of the page has](hud.md#where-the-pointer-appears) as
  the page opens.
- **During the wait** each part draws its page as before: the page of the Collector's Edition with its three lit
  runes, the page of Steam with its three picked runes and a gold ACTIVATE. Nothing answers, and nothing is lit under
  the pointer, as in the game.
- **Behind the page, in a game of Steam,** the player frame and the action bar stay drawn, and the action bar answers
  no press, as in the game. No window and no bag of Steam is behind the page: while one is open, the key that uses
  the bridge is not read.

What goes on behind the page, the wait and where the runes lead are of the rules:
[Moon Bridges](../moon-bridge.md#what-this-engine-does).

Not as in the game:

- Escape leaves the page of Steam. In the game no key does: [a fault that is not
  copied](../../original-faults.md#already-better-here).
- The art is read once, when the skin is chosen, and kept. The Collector's Edition reads its art each time the page
  opens, and Steam when the page is first drawn.
- On the page of Steam a place answers over the rectangle of its piece in the layout, without the pixel further at
  the right and at the bottom that the game gives it.
- A body that is searched, or Steam's panel of a text, stays open when the player uses a bridge, and is drawn over
  the page. What the game does then was not read.

## Open points

- Nothing on this page was compared with the running game.
- What the player sees of the travel itself, and of the arrival at the other bridge.
- How effect 121 looks between its two places, and how much of it the panel of Steam hides. The call was read, and
  the effect was not followed further.
- What the other players of a network game see while one player is on the page.
- Whether a name of a bridge in another language is wider than its plate. The name of the bridge here is not cut.
- Whether the player can walk behind the page of Steam. [The frame of a page reads the keys of
  play](message-box.md#what-pauses-while-a-box-or-page-is-open), which is an inference.
- What the tenth rune and the two spare frames of Steam's texture were meant for.
- What the number at `008b85a4` of Steam is, which the page sets to 0 as it opens and as it closes.
