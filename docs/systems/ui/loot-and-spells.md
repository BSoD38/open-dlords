# The loot window and the spellbook

Two windows that only Steam has. In the loot window the player takes what a dead creature left. The spellbook lists the
spells that the player knows, and those still to learn. How a part of the interface is built is in [the UI](README.md),
and the other windows of Steam are in [their own page](pages-steam.md).

**Source:** the code of both versions; not compared with the running games.

| | Collector's Edition | Steam version |
|---|---|---|
| What a dead creature leaves | It falls beside the body, and the player picks it up like any other item | Up to ten items stay on the body, and [a window](#the-loot-window) shows them |
| Spells | [Four tabs of the pack](pages-collectors.md#the-pack) | [A window of its own](#the-spellbook) |
| Spells that the player does not know | Not shown | Shown in grey |

Both windows are drawn over the running game. Nothing stands still behind them, and the bags can be open beside them.

Places are in [the layout](drawing.md#size-on-the-screen) of 1,280 × 1,024, and a text stands on the line that
is given. Numbers in brackets after a text are those of `D6STRING.DAT`. A record is one of [the pieces of
Steam](README.md#what-the-two-versions-have), and fonts are [atlas fonts](../../formats/fonts.md#atlas-fonts) by their number.
"Capitalised" means a capital at the start of each word and small letters after it (`004a2210`).

## In the Collector's Edition

Nobody searches a body: [what the dead leave](../treasure.md#what-the-dead-leave) falls to the ground. No page shows the
items of a body, and the strings of both windows of Steam (5205, 5266, 7215 to 7220) do not exist in this version.

The spells are the tabs ARCANE, CELESTIAL, NETHER and RUNE of the pack. Putting a spell on a key is done there too, with
[the quick keys](quick-slots.md#what-a-key-can-hold).

## The loot window

### When it opens and closes

It opens on its first page (`00453920`, `00453d80`):

| The player | Needs |
|---|---|
| Presses the use key on a body | The body still holds something, and two seconds have passed since it died. The player is alive, is free to act, and waits for no other answer of the host |
| Clicks on a body, in point-and-click mode | The same of the body. It is nearer than 4,096 units, and the player has no target |

- Using the same body again with the key takes everything, in a game alone (`0044c440`). A click on it goes back to the
  first page.
- Using another body shows that one instead.

It closes in three cases:

- the player presses its cross;
- the player presses Esc, which closes this window alone. The other windows and the bags need another Esc;
- the body holds nothing any more, or is gone.

**Nothing else closes it.** The player can walk away from the body and go on taking items at any distance. The death of
the player does not close it, and neither does opening another window.

The pointer is there while the window is open.

### What it shows

The art is the texture 17, `interface_DL2012/LootBag_DL2012_GUI_V03_RM.bmp`, 256 × 512, with an alpha channel. The panel
is centred on 960, 512, so its corner is at 837, 355 (`004fe4f0`). Places are from that corner; r is the row, from 0 to 3.

| What | Record or font | In the texture | Where |
|---|---|---|---|
| The panel | 100 | 247 × 315 at 0, 0 | 0, 0 |
| The name of the creature, capitalised. It (3000) for one without a name | Font 31, gold | | Centred on 114, on the line at 18 |
| The icon of an item | Icon 0 for a number outside 0 to 670 | 52 × 52 | 22, 34 + 60 × r |
| The square on the slot under the pointer | 27, of the texture 6 | 50 × 50 at 90, 63 | 23, 35 + 60 × r |
| The name of the item, capitalised | Font 32, white | | 78, on the line at 47 + 60 × r |
| The rest of a name that is wider than 146 | Font 32 | | 78, on the line at 61 + 60 × r |
| The value of the item and Gold (5120). Not for gold itself | Font 37, gold | | 78, on the line at 80 + 60 × r |
| The arrow back, only while it is lit | 102 | 24 × 17 at 172, 337 | 172, 287 |
| The arrow on, only while it is lit | 103 | 24 × 17 at 200, 337 | 200, 287 |
| The button Take All, only in a game alone | 104 | 123 × 24 at 20, 393 | 21, 284 |
| The same while it is lit | 105 | 123 × 24 at 20, 364 | 21, 284 |
| Its caption, Take All (5266) | Font 31, lit 32 | | Centred on 82, on the line at 300 |
| The cross, only while it is lit | 101 | 17 × 17 at 109, 339 | 209, 9 |

- The arrows and the cross are painted on the panel, so nothing is drawn for them while they are not lit.
- A name breaks at the last space that fits (`00461750`). The second line is not cut, however long it is.
- **There is no amount.** A pile of gold and a stack of potions show their name alone.
- **A find that is not identified** shows `? ` and the word for its kind in place of its name (`004fbcc0`, `0045e890`).
  The player gets it identified all the same. What the find is [is rolled](../treasure.md#quality-and-bonuses-of-found-items) only when the
  player takes it (`004c9300`), so the window cannot show it.
- A page has four items. The last page is the one with the last of the items that the body had at first.

**The description** of the item under the pointer has the left edge of its frame at the right edge of the slot, and its
lower edge at the top of the slot (`0050ce40`). It has [the lines of an item](item-description.md#the-lines-in-steam) that
nobody has rolled yet, and PRICE: $n (5048) for what has a value and is not gold.

### What the pointer does

| Action | Does |
|---|---|
| Left press on an item | The player takes it, also while the pointer holds another item |
| Left press on Take All | The player takes everything, in order |
| Left press on an arrow | One page back or on |
| Left press on the cross | Closes the window |
| Right press on an item | Nothing. With an item on the pointer it drops that item, as everywhere |

No key picks an item, and the wheel does nothing here. Taking an item is silent. In a game of several players nothing can be taken until the host
has answered the last press.

### What becomes of the items

- **An item that is taken leaves an empty row** (`004c9300`). The other items stay where they are. The window closes once
  the last one is taken.
- What the player leaves stays on the body, and the body stays for [as long as it holds
  anything](../treasure.md#what-the-dead-leave).
- **Gold** goes to the gold of the player, with [the amount rolled](../treasure.md#picking-an-item-up) as it is taken.
- **With full bags** the item has left the body all the same. It falls to the ground at the player, and the notice is
  INVENTORY FULL (5009).
- Each item gives [its notice](notices.md#what-gives-a-notice-in-steam).
- What a creature stole is never in the window: it [falls beside the body](../treasure.md#what-the-dead-leave).

### How it shares the screen

The window covers 837 to 1084 across and 355 to 670 down. The bags are drawn before it, so it lies over them. The windows
at the left end at 628 and do not touch it.

The bag that was opened second is at 951, 353, so the two overlap. **Where a slot of a bag and the loot window lie on each
other, the slot of the bag answers**, though the loot window is drawn over it: the first hot area that holds the pointer
wins, and those of the bags come first (`004b5aa0`). The slots and the buttons of the loot window lie clear of the slots of
the first four bags. Only the fifth bag takes presses from them.

## The spellbook

### When it opens and closes

It is one of [the windows of Steam](pages-steam.md), so only one of them is open at a time and the bags stay. The key B and
its button on [the action bar](quick-slots.md#pieces-of-the-action-bar) open and close it (`00453cd0`). Opening it also ends a
conversation or a visit to a shop.

Its button glows after a new level has brought a spell, until the book is opened (`004fd460`, `005008c0`).

### What it shows

The art is the texture 9, `interface_DL2012/Spellbook_DL2012_GUI_V04_RM.bmp`, 1024 × 768, with an alpha channel
(`005008c0`). Places are in the layout. c is the column, 0 or 1, and r the row, from 0 to 4.

| What | Record or font | In the texture | Where |
|---|---|---|---|
| The window | 30 | 612 × 557 at 0, 0 | 16, 152 |
| The name of the player | Font 32, white | | From 122 less half of its width, on the line at 176 |
| `Lvl n - race class` (5194, 1300 + race, 1400 + first class) | Font 37, gold | | From the same place, on the line at 192 |
| The frame of a tab | 33 | 65 × 64 at 112, 575 | 613, [its height](#the-tabs) |
| The icon of a tab | A part of 38 | 44 × 44, [from its column](#the-tabs) at 586 down | 617, 9 below the top of the tab |
| The arrows back and on | 34, 35 | 34 × 26 at 176, 601 and at 220, 601 | 498, 647 and 544, 647 |
| A lit arrow, over the other | 36, 37 | 45 × 40 at 255, 594 and at 300, 594 | 492, 640 and 539, 640 |
| The cross, only while it is lit | 31 | 17 × 17 at 5, 608 | 572, 174 |
| The title of each column, capitalised | Font 41, white, large | | Centred on 177 + 288 × c, on the line at 263 |
| `Level n Spells` (5205), on the four schools | Font 42, white | | Centred on 177 + 288 × c, on the line at 281 |
| The frame of a spell | 32 | 59 × 59 at 37, 576 | 67 + 288 × c, 326 + 64 × r |
| The icon of a spell, [grey](pages-steam.md#what-the-pointer-does) for one that the player does not know | | 52 × 52 | 70 + 288 × c, 329 + 64 × r |
| Its name, capitalised, never cut | Font 39, near black; 40, brown, for one that the player does not know | | 132 + 288 × c, on the line at 342 + 64 × r |

The icon of a spell is that of the one item that teaches it: the page, the crystal, the mixture, the rune or the ability
(`0050d2e0`).

### The tabs

| Tab | Title | Its height | Icon, open | Icon, closed | Shows |
|---|---|---|---|---|---|
| 0 | ARCANE (7215) | 334 | 438 | 484 | The spells of the school |
| 1 | CRYSTAL (7216) | 402 | 530 | 576 | The same |
| 2 | NETHER (7217) | 470 | 622 | 668 | The same |
| 3 | RUNE (7218) | 538 | 714 | 760 | The same |
| 4 | GENERAL (7219) | 248 | 346 | 392 | [Abilities](#the-general-tab) |
| 5 | NETHER KATALS (7220) | 624 | 806 | 852 | [Reagents](#the-tab-of-the-reagents) |

The icon of a closed tab is the grey one, 46 to the right of the coloured one.

**The four schools** have ten levels on five pages of two levels: the lower one in the left column and the higher one in
the right. Every spell of a level is there, known or not. Its row is its place among the spells of its level, from the
spell table. Spells of level 0, and those with a place above 4, are never shown.

The player knows a spell when [the slots of its school](../inventory.md#steams-inventory-slots), 140 to 299 of the pack,
hold its item.

- **The arrows** go one page back or on, from the first to the fifth. They are drawn on every tab, and do nothing on
  the tabs 4 and 5.
- **Another tab** starts on its first page. A press on the open tab does nothing.
- **When the book opens**, it has the tab and the page that it had when it closed. The first time, that is ARCANE. When the
  player has no level in the skill of that school, the book goes on to the next school in which the player has one, or else
  to GENERAL (`008bf188`).

### The general tab

It lists the abilities that the player has: the spells of the fifth school and of level 0 whose items are in the slots 300 to 339.
They are in the order of the spell table, five in the left column and five in the right. There is no line with a level. An
eleventh would not be shown, but the spell table has only four of them: Charge, Flash, Divine Aura and Sneak (142 to
145).

Rune Charge (109) is an ability too, taught by item 660. Its level is 1, so no tab shows it.

### The tab of the reagents

It shows all 29 reagents, the items 30 to 58, four in a row. The first 24 are in the left column and the other five in the
right one. k is the number in the column, and c the column.

| What | Record or font | Where |
|---|---|---|
| The title, in both columns | Font 41 | Centred on 172 + 288 × c, on the line at 263 |
| The frame | 32 | 62 + 57 × (k mod 4) + 288 × c, 295 + 57 × (k / 4) |
| The icon, always in its colours | | 3 across and 3 down in the frame |
| How many, when above 0 | Font 20, white | Ends 45 right of the frame, on the line 45 below its top |
| The square under the pointer | 27, of the texture 6 | 4 across and 4 down in the frame |

- The number is that of one stack in the slots 340 to 389. With several stacks of a kind it is the last one.
- The description is the name of the reagent alone. Its frame has its left edge 52 right of the frame of the reagent, and
  its lower edge at its top (`00507fc0`).
- A press on a reagent does nothing.

### What the pointer does on a spell

Only the spells that the player knows answer, on the 52 × 52 of their icon. No square marks the one under the pointer.

| Action | Does |
|---|---|
| Left press | The spell is on the pointer, in place of another spell |
| Left press, with an item of the pack on the pointer, or while it mends or identifies | A sound |
| Release or left press on [a slot of the action bar](quick-slots.md#what-the-pointer-does) | The slot has the spell |
| Release anywhere else | The spell stays on the pointer, until it is put on a slot |
| Right press anywhere, with a spell on the pointer | The pointer lets go of it |
| Right press on a spell, with nothing on the pointer | Casts it. The book stays open |

- The tabs, the arrows and the cross work with a spell on the pointer. Closing the book does not take it off.
- **A spell that cannot be cast now looks as any other.** The book shows neither a shade nor a cooldown. A right press
  on it then gives [the sound of a failed cast](../audio.md#interface) and nothing else (`00435460`, `00433a50`, `004c7760`).
- The abilities Sneak (145) and Charge (142) answer as [on the action bar](quick-slots.md#what-a-key-or-a-press-does), with a
  text over the player when they cannot be used (6800, 6801). That of Sneak needs the ability to be on the bar too.

### The description of a spell

The frame ends at 1260 to the right and at 899 below (`00508840`), where that of the action bar does. It has these lines:

| Line | When |
|---|---|
| The name, in the font of [its quality](item-description.md#the-lines-in-steam) | |
| The reagent and how many, `name (n)`. In red `name Required` (5252) without any (`004fb230`) | A nether spell |
| `Mana n` (5239), what the cast takes from this player (`00424960`) | It is above 0. Divine Aura shows its 25 here, though its cast takes none |
| Instant (5240) | The cast takes up to half a second |
| `Cast n sec` (5241, 5242) | It takes longer |
| `Cooldown n sec` (5244, 5242), or `min` (5243) from a minute on | There is one |
| An empty line, and [what the spell does](#what-a-spell-does) in font 33, gold, as it is written | The spell has such a text |

- Times are whole numbers, or have two decimals when they are not whole.
- What the spell does is broken into lines at a width of 300, measured in font 34, which is that of the other lines
  (`004f8830`).
- The cooldown is always the whole one. Only the action bar shows what is left of it (5274).

### What a spell does

Each spell has a sentence in `D6STRING.DAT` with places for [numbers](#the-numbers-in-the-sentences) (`00422830`).

The spells by their number, each with the number of its string:

| Spells | Strings |
|---|---|
| 1 to 7 | 1: 2621, 2: 2600, 3: 2607, 4: 2624, 5: 2640, 7: 2667 |
| 11 to 16 | 11: 2650, 12: 2664, 13: 2662, 14: 2626, 15: 2665, 16: 2609 |
| 27 to 39 | 27: 2678, 28: 2688, 29: 2604, 30: 2611, 31: 2608, 32: 2614, 33: 2610, 34: 2668, 35: 2619, 36: 2648, 37: 2674, 38: 2676, 39: 2601 |
| 40 to 53 | 40: 2602, 41: 2606, 42: 2612, 43: 2617, 44: 2663, 45: 2666, 46: 2605, 49: 2651, 51: 2670, 53: 2669 |
| 63 to 79 | 63: 2672, 65: 2675, 67: 2671, 70: 2618, 71: 2622, 72: 2623, 73: 2620, 77: 2613, 79: 2615 |
| 80 to 92 | 80: 2625, 81: 2627, 82: 2603, 83: 2647, 84: 2641, 85: 2628, 86: 2631, 87: 2643, 88: 2637, 90: 2633, 91: 2634, 92: 2638 |
| 94 to 107 | 94: 2635, 95: 2632, 96: 2630, 97: 2642, 98: 2644, 99: 2629, 100: 2636, 101: 2645, 102: 2639, 103: 2646, 105: 2679, 106: 2680, 107: 2681 |
| 111 to 129 | 111: 2690, 112: 2682, 113: 2692, 114: 2691, 115: 2686, 116: 2683, 117: 2693, 118: 2684, 119: 2694, 120: 2687, 122: 2685, 125: 2689, 129: 2698 |
| 140 to 145 | 140: 2699, 142: 2677, 143: 2616, 144: 2649, 145: 2673 |
| Summons (`00422510`) | 6: 2652, 17: 2654, 47: 2653, 50: 2655, 55: 2656, 58: 2657, 61: 2658, 64: 2659, 66: 2660, 69: 2661, 130: 2695, 131: 2696, 133: 2697 |

Every other spell has no text.

### The numbers in the sentences

Most numbers are those of the cast, for this player and now:

- **Damage and healing** are the least and the most of [the roll](../spells.md#how-a-spell-scales-in-steam), before
  anything lessens it. The heraldry of the Healer adds a fifth to both, and 1 more to the most.
- **A strike** (29, 39, 40, 46, 82) has the least and the most of its own roll, and each grows by itself (`00420e60`).
- **The kind of damage** is a word, 2950 to 2964.
- **A distance** is the radius in feet of 256 units or yards of 768, cut to a tenth.
- **Seconds and minutes** are those of the spell, and most are always the same.

In the table, *damage* is the least, the most and the word.

| Spells | What their places get, in order |
|---|---|
| 2, 16 | Damage (Magic), feet |
| 3, 15 | Damage (Fire; Nether), feet, seconds of fire |
| 13 | Damage (Nether), 2 |
| 14 | Damage (Holy), the feet of the burst |
| 33, 41 | Damage (Ice), feet, 8.0 or 6.0 |
| 30, 31, 32, 112 | Damage (Fire; Ice; Magic; Rune), yards, then 5.0; 8.0; 2.0; 6.0 |
| 42, 77 | Damage (Ice), and for 77 then 8.0 |
| 79 | 5, damage (Unpreventable), yards |
| 88 | Damage (Holy), yards |
| 115 | Damage (Rune), 40 % |
| 142 | Damage (Rune) of 1d4 + 2, 5.0, 2.0 |
| 29, 82 | Damage (Blade; Unholy) |
| 39, 40 | Damage (Ice; Fire), seconds of frost or fire |
| 46 | Least, most |
| 4, 86, 90 | Least, most, and for 90 then yards |
| 35, 36, 43, 65, 70, 71, 73, 83, 119, 129 | The most that the whole [stream](../spells.md) does, the word, its seconds: 2.5 for 35, 70, 73 and 119, 1.3 for 43 and 129, and 2.4 for the others |
| 1, 37, 72 | The most of one second, the word, yards |
| 38 | The most of 20 seconds, Gas, 20.0, 4.0 |
| 5, 11, 12, 28, 34, 53, 63, 67, 80, 101, 106, 120, 122 | Seconds |
| 87, 98 | Fire or Ice, seconds |
| 81, 92, 94 | Minutes |
| 140 | Seconds, which grow with the skill, with one decimal |
| 143 | 0.5, 10 |
| 44, 49, 51, 114 | Yards, seconds |
| 84 | Yards, 10, 12 |
| 7, 96, 107 | Strike and damage that are added, in percent, and seconds |
| 117 | Yards, then those of 107 |
| 27, 111 | 111 first has yards. The armour that is added, in percent, and seconds |
| 105, 113 | The speed that is added, in percent. 113 then has yards. Seconds |
| 116 | Damage 35, speed 25, strike 5, armour 5, dodge 5, resistances 30, each in percent, and 30 |
| 118 | The most of its damage, grown as that of a strike, Rune, seconds |
| 125 | 50 %, seconds |
| 45 | The level of the poison |
| 144 | The points that the aura takes, seconds |
| 6, 17, 47, 130, 131 | The fewest and the most creatures that come, minutes |
| 50, 55, 58, 61, 64, 66, 69, 133 | 1, minutes |
| 99, 102, 103 | Minutes |
| 85, 91, 95, 97, 145 | None |

- The seconds of fire are a value that grows from 1.0 by 1.0, at level 2, to 5.0 at the most. Those of frost for 39 grow
  from 5.0 by 2.0, at level 1. Both are cut to a tenth.
- The minutes of a summon grow with the skill as the creatures' stay does, and are cut to a tenth.

Some texts do not say what the spell does:

| Spell | Text | The spell |
|---|---|---|
| 44, 49 | 60 seconds | 61 |
| 117 | 30 seconds | 20 |
| 129 | Damage that grows with the skill | It does not grow |
| 142 | Damage and a stun for everybody near | [The run](../spells.md) hurts nobody |

## What a saved game has

| | In a saved game |
|---|---|
| The items on a body | With the creature (`0056cf38`, `0056da41`) |
| The body that is searched, and the page | Nothing |
| The spells that the player knows | They are items of the pack, in their slots |
| The tab and the page of the book | Nothing. They last until the program ends |

## Showing the game of the other version

| Part | Shows a game of the Collector's Edition? |
|---|---|
| The loot window | No. No body holds anything there, and that install does not have the art |
| The spellbook | No. That version has no levels of spells to learn, its spells are items with charges, and its install does not have the art |

## What this engine does

### The loot window here

A game of Steam shows [this window](#the-loot-window). It has the role `loot` of [the
UI](README.md#what-this-engine-does), so a player who prefers the plain window can have that. The plain window lists the
same items as buttons, and has no Take All.

A game of the Collector's Edition has bodies to search only when the player chooses [the rules of Steam for the
loot](../rulesets.md). It shows them in the plain window, because its install does not have the art. A game of Steam with
the rules of the Collector's Edition has nothing to search, so the window never opens.

- `ui::SteamLootWindow` (`engine/ui/steam_loot_window.h`) draws the window from a plain account of the body
  (`SteamLootWindow::State`), and `pressed` says what is at a place of the screen.
- `game/ui_loot.cpp` fills the account and does what a press asks.
- `Play::searched` is the body. `Play::take_from_the_body` takes the item of one row, `Play::take_all_from_the_body` takes
  everything, and `Play::end_search` closes the window.
- The items of a body are in `simulation::Actor::holds`, which has 0 in the place of one that is taken. A saved game keeps
  the empty rows too.

Not as in the game:

- The window closes when the player dies.
- Where the window lies over a slot of a bag, the window answers, and not the slot under it.
- Esc closes a letter or the text of a quest that lies over the window first, and then the loot window. The other windows
  and the bags come after it, as in the game.
- There is no point-and-click mode, so only the use key opens the window.

### The spells here

A game of Steam shows [the spellbook](#the-spellbook) for the role `spells` of [the
UI](README.md#what-this-engine-does). B and its button on the action bar open and close it. Who prefers the plain window
can have that. It lists only what the player can cast, with the scrolls and the gear, and does not say what a spell
does.

A game of the Collector's Edition has the plain window alone.

- `ui::SteamSpellbook` (`engine/ui/steam_spellbook.h`) draws the book from a plain account of the open page
  (`SteamSpellbook::State`), and `pressed` says what is at a place of the screen.
- `game/ui_spellbook.cpp` fills the account, describes what is under the pointer and does what a press asks.
- A left press takes a spell onto the pointer, and a drag or a second left press puts it on [a slot of the action
  bar](quick-slots.md#the-action-bar-of-steam-here) (`HeldItem`).
- `Play::use_or_cast` casts the spell, as a slot of the action bar does, and the same sounds and texts say why it fails.

Not as in the game:

- After NETHER KATALS, the school that the player chooses stays open also when the player has no level in it. The game
  goes on to another one, once.
- The text that says why Sneak fails comes over the player each time. The game shows it only for a Sneak that is on the
  action bar.
- Where a bag lies over the book, the bag answers.

What the book cannot show, as in the game: Rune Charge, and spells of level 0. No player can learn a spell of level 0.

`rules::SpellDescriptions` (`engine/rules/spell_description.h`) makes [the lines of a
description](#the-description-of-a-spell), for [the action bar](quick-slots.md#the-action-bar-of-steam-here) too. The
numbers come from the rules that the cast goes by. Only those that no rule has are written there: the length of a stream,
and the shares of 40 % and 50 %.

## Open points

- The loot window: that the count at `0056cf38` and `0056da41` is written by saving and read by loading is inferred.
- The spellbook: when it was left on NETHER KATALS, it opens there, and the check of the skill waits until the player
  chooses a school. It seems to be an oversight.
