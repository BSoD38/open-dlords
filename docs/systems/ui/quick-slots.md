# The quick slots, the action bar and the cast bar

This page is about the items and spells that the player puts on keys, in both versions: where everything is drawn, what
fits in a slot, how it gets there, and what a key does. Items come from [the pack](pages.md), and the cost of casting is
explained in [spells](../spells.md). How a part of the interface is built is explained in [the UI](README.md).

**Source:** the code of both versions; not compared with the running games.

| | Collector's Edition | Steam version |
|---|---|---|
| Slots | 8, drawn in two rows of 4 | 24, in two rows of 12 |
| Keys | 1 to 8 | 1 to 9, 0, − and = for the first row, F1 to F12 for the second. Each row has its own keys, so nothing changes rows |
| Keys can be changed | No (`004376d0`) | No (`00443c30`) |
| On the screen | On a panel at the lower right, over the pages of the pack and of the camp, and in play only while [a spell is ready](#a-spell-that-is-ready) | On a bar at the bottom, always |
| Holds | Items of the pack: spells, potions, scrolls, food, lights, magic items | Spells and abilities of the spellbook; potions, scrolls, food, lights and magic items of the pack |
| Put on with | The key, while the pointer is over the item in the pack | The pointer, which carries the spell or the item to the slot |
| Taken off with | Nothing. Another item takes the place of the one on the key | A right press on the slot |
| A key with an attack spell | Makes the spell ready, and the action button casts it | Casts it |
| An item that is used up | Leaves its key | Stays on its slot, in shade, and works again once the player gets another |
| Belongs to | The running program | The character |
| A cast under way | Nothing shows it | [The cast bar](#the-cast-bar-of-steam) |

Positions of the Collector's Edition are in pixels of the screen, where W and H are the width and height of the screen.
Positions of Steam are in [the layout of 1,280 × 1,024](drawing.md#size-on-the-screen). The position of a
text is its top left corner in the Collector's Edition, while a text of Steam stands on the line that is given. A record
is a record of the table at `007883c8`. It is six numbers: two for the place, two for the corner in the texture, and the
size.

## The quick keys of the Collector's Edition

### The panel

`004de9d0` draws it. It is called from two places:

- in play, while a spell is ready (`00443d30`, from `00443e00`). Nothing on it can be clicked then;
- by the pack on every tab but EQUIP, and by the page of the camp, always (`004dd550`, through `004decd0`; `004e8bd0`).
  There the icons of the panel can be clicked.

X is W − 289 and Y is H − 100, which is 511, 500 at 800 × 600.

| What | Art, of `interface/` | Where |
|---|---|---|
| The panel, green where it shows nothing. The digits 1 to 8 are painted on it | `MagicHotMenu06.bmp`, 279 × 99 | X, Y |
| The item that is ready, or that was ready last and is still at its place in the pack | Its large icon (`006a3924`), icon 34 for a number outside 0 to 670, without the outer 6 pixels. A crystal shows how full it is, from two bitmaps (`004dc640`) | The whole icon would begin at X + 25, Y + 13, so what shows begins at X + 31, Y + 19 |
| The icon of key k, from 0 | [The small icon](#the-small-icons), 25 × 25, every pixel drawn. Icon 0 for a number outside 0 to 153 | X + 105 + 45 × (k mod 4), Y + 14 + 38 × (k / 4) |
| How many, when above 0 | The [font of slot 13](../../formats/fonts.md#how-the-game-loads-and-draws-the-bitmap-fonts) | Ends 26 right of the left edge of the icon, 16 below its top |

- The number shown for a crystal (category 12) is its charges over `charges_per_use`.
- The grey icon is drawn when none of an item with a `quantity` of 1 or more is left (`004dc7f0`).
- When an item is in the large field, its name stands on a plate over the panel (`004e6ea0`). n is the width of the
  name:

| What | Art | Where |
|---|---|---|
| The left of the plate | The first n + 46 pixels of `HitDamageBarV2.bmp`, 220 × 21 | X + 13, Y − 15 |
| The divider | `HitDamage_DIVIDER.bmp`, 9 × 17, every pixel drawn | X + 50 + n, Y − 13 |
| The right of the plate | The last 35 pixels of `HitDamageBarV2.bmp` | Right of the divider, Y − 15 |
| The name, in capitals, cut to 150 pixels | Font slot 13 | X + 36, Y − 10 |
| How many | Font slot 13 | Centred 13 right of the divider, Y − 10 |

### What a key can hold

To put an item on a key, the player presses one of the keys 1 to 8 while the pointer is on the icon of the item in the
pack (`004dd550`, from `004dda86` on).

| | |
|---|---|
| Tabs that do it | 6 to 11: ARCANE, CELESTIAL, NETHER, RUNE, POTION and INVOKE |
| Not | A reagent (category 10) on the tab NETHER, and a rune (category 11) on the tab RUNE |
| Heard | One sound when it worked (`009c80c4`), another when it did not (`009c80b8`): on a wrong tab, with no item under the pointer, or with a reagent or rune as in the row above |

The item leaves the key that it was on before, and replaces what was on the new key. Skills and attacks cannot be put on
a key.

### What a click does

On the pages that show the panel:

| Pointer | Does |
|---|---|
| Over an icon | The description of the item, with its right edge at W − 293 and its top at H − 96 |
| Left press on an icon, small or large | What a left press on that item in the pack does: closes the page and uses it |
| Right press | Nothing |

The area of a small icon that reacts to the pointer is 35 × 35, starting 5 to the left of the icon and 5 above it. That
of the large icon is the whole icon, with the outer pixels that do not show.

### What a key does in play

If the item is still at its place in the pack, the key does what a click in the pack does (`00443e00`):

| Item | Does |
|---|---|
| One with a text | Opens the text |
| `use_effect` 4, a spell that attacks | Makes it ready, and casts nothing (`00424070`, at `00424543`) |
| Any other | Works at once |

### A spell that is ready

While a spell is ready, the player's current action is state 0x10 (`0315e920`), and the item is at `0319f380`.

- **The action button casts the spell** (`00443af0`, `004add80`, `00422e30`), again with every press for as long as
  there are charges.
- **F** (`split_party`, FAST MAGIC MENU, `00415830`) puts the spell away and takes the weapon back. With the weapon in
  hand, F makes ready the spell that was ready last, if it is still at its place. Otherwise F makes ready the spell of
  the first key that has an item of `use_effect` 4.
- **Q** (`attack_mode`, `00419060`) puts the spell away too. With no spell ready, Q changes the weapon.
- Using an oil (`use_effect` 5) or the spells 29, 39 and 40 ends the ready spell (state 0x15).

### When keys work

A key counts only in play. A page, a conversation and a lock have loops of their own, which do not look at these keys
(`00443e00`). A press while the player swings, guards, staggers or uses something waits until the player is free
(`004ada40`, `0049a4a0`). So does a press while the player sleeps or is held, except for [the spells that free the
player](../spells.md#what-a-cast-takes). A later press replaces the waiting one. When a use lacks something, the player
hears sound 22 (`004ad8c0`).

### When a key's item is gone

A key keeps two numbers: the place in the pack and the item. The key is emptied when that place has another item or
none. The game checks this after each use (`004dbc70`, from `004ad540` and `004adb30`), when it draws the panel and when
the key is pressed.

| | |
|---|---|
| The last of a potion or a scroll is used | The item leaves the pack (`00422c30`), and its key is empty |
| Pages, crystals, mixtures, runes and magic items without charges | They stay in the pack and on the key, in grey |
| The item is dropped | The key is empty |
| The item is worn or taken off | It keeps its place in the pack, so it stays on the key |
| The player finds another | Nothing: the new one has to be put on a key again |

### The small icons

An item record [names a small icon](../../formats/tables/item-table.md) at 0x26, 0 to 153. The program has 154 pairs of
file names at `00607778`, one in colour and one in grey, for the pattern `interface/spellicons/%s.bmp` (`0060ff70`). A
loop loads the files with the loader that makes no pixel transparent, and keeps them at `006aa888` (`00446e69`,
`004024e0`). All 308 files are 25 × 25 with 24 bits a pixel.

### What a saved game stores

A saved game keeps the keys as eight pairs of i16, place and item, at `00a03280`. There is one set for the program, not
one for each player of a network game. The program empties them when it starts (`004dbc50`, from `00446630`). They are
[in the state of the game](../../formats/saved-games.md#the-state-of-the-game) (`00516dc0`, `005177e0`), after the two
lists of numbers that go with what each member is doing.

The spell that is ready comes back as well. What each member is doing is in the same state, and each member holds the
place and the number of the item that was ready last (`0315e8a0`).

### No cast bar

The Collector's Edition shows nothing of a cast under way. Of the drawing routines, two read the timers of an action:
those of the conversation and of the page of the camp (`0043e300`, `004e8bd0`). Neither draws anything of a cast. The
program names no art for a cast bar, and `interface/` has none.

## The action bar of Steam

The action bar is drawn in every frame of the game (`004f9f90`, from `00453d80`). It is drawn again under the screens
that stop the game, such as the lock screen (`005092a0`).

### Pieces of the action bar

| Texture | File, of `interface_DL2012/` | Transparency |
|---|---|---|
| 0 | `ActionBAR_DL2012_GUI_V07_RM.bmp`, 1280 × 128 | Alpha |
| 5 | `ActionBAR_Buttons_DL2012_GUI_V07_RM.bmp` | Alpha |
| 6 | `CastTime_DL2012_GUI_V2.bmp`, 256 × 128 | Alpha |
| 7 | `CoolDown_DL2012_GUI_V0.bmp`, 1024 × 512 | Green shows nothing |

The pieces, in the order in which they are drawn:

| What | Texture, record | In the texture | Where |
|---|---|---|---|
| The plate of the second row, only while the pointer holds something that fits | 0, 1 | 660 × 44 at 311, 11 | 311, 907 |
| The bar | 0, 0 | 1280 × 72 at 0, 56 | 0, 952 |
| The ends of the bar on a wider screen | 5, 202 and 203 | 17 × 56 at 111, 150 and at 135, 150 | −15, 968 and 1278, 968 |
| The weapon in use | Its icon | 52 × 52 | 246, 966 |
| The key plate of the weapon, with a Q in font 20, white, centred on 251 on the line at 1011 | 5, 79 | 14 × 15 at 62, 150 | 247, 1002 |
| In place of the weapon and its key plate, without a weapon or with the option Auto-swap (`007d1924`) | 5, 217 | 65 × 70 at 160, 150 | 242, 954 |
| Slot i, from 0, of the first row | The icon of the item, or icon 0 for a number outside 0 to 670 | 52 × 52 | 307 + 56 × i, 966 |
| Slot i of the second row | The same | 52 × 52 | 307 + 56 × i, 902 |
| The windows: six buttons | 5, 10 to 15 | 36 × 39 at 2 + 41 × n, 52 | 5 + 39 × n, 976 |
| The key plate of each window button, with the letter in font 20, white, centred on 2 right of the button, on the line 35 below its top | 5, 80 | 14 × 15 at 78, 150 | −2, 27 from the button |
| The bags: six buttons, in the order of [the bags](pages-steam.md#the-bags) | 5, 16, 17, 21, 18, 19, 20 | 36 × 39 at 2, 43, 207, 84, 125 and 166, each at 94 down | 1044 + 39 × n, 976 |
| A shield, for the shield block mode: grey while it is off in point-and-click mode, and else gold | 5, 219 grey, 220 gold | 31 × 37 at 248, 150 and at 248, 190 | 10, 926 |
| A pointer, for the point-and-click mode: grey while it is off, gold while it is on | 5, 221 grey, 222 gold | 31 × 37 at 285, 150 and at 285, 190 | 49, 926 |

What is drawn on a slot, with positions from the corner of the slot:

| What | Texture, record or font | Where |
|---|---|---|
| How many, for potions and scrolls (8, 9), `***` from 1,000 on | Font 20, white | Ends at 42, on the line at 14 |
| The key plate, record 79, with the key: 1 to 9, 0, −, =, f1 to f12 | Font 20, white. Font 43, the same in red, for Sneak in a fight, and for [a spell that touches](#the-shade-of-a-slot) while the target is too far off | 1, 36. The text is centred on 5, on the line at 45 |
| [The shade](#the-shade-of-a-slot) | 7 | 4, 4 |
| The square of a slot under the pointer | 6, 27: 50 × 50 at 90, 63 | 1, 1 |
| The square of a slot that a press of the pointer has just used, for 100 ms | 6, 26: 50 × 50 at 32, 63 | 1, 1 |

- An empty slot of the second row has no key plate and no area that reacts to the pointer, except while the pointer
  holds something that fits.
- **The buttons of the windows** are C for the equipment, B for the spellbook, V for the classes and skills, L for the
  quests, M for the map, and the menu. The letter on a button is the key of the command (`004443d0`), and it is `*` for
  a key whose name is longer than one letter.
- When the window or bag of a button is open, the button uses the piece 246 further right in the texture. An open button
  and the button under the pointer have a glow, record 46: 52 × 56 at 6, 150, drawn at −8, −8 from the button.
- **The glow comes and goes** on the button of an open window. It also does so on these buttons:
  - the equipment, while there are attribute points (sheet +0xCB);
  - the skills, while there are skill points (+0xC7);
  - the spellbook, from when a new level brings a spell until the spellbook is opened (`004fd460`, `005008c0`).

  The glow takes a second to come, a second to go, and stays away for a third (`008bf128`). The glow of an open bag and
  of the button under the pointer stays on.

### The shade of a slot

Texture 7 is a clock of 172 cells of 44 × 44, 22 in a row and 46 apart, from 2, 2. The first cell is a whole square, and
the following cells lose the square clockwise from the top. With p percent of the wait left, the game draws cell (100 −
p) × 172 / 100, rounded down and 171 at the most, at an alpha of 154 (`004f80c0`).

p is the larger of these two values:

- what is left of the cooldown of the item itself: +0x14 of its record in the pack over +0x10;
- what is left of the second of waiting that every spell starts, for all slots that hold something (`03412ce8` of
  `03412ce4`).

A slot that cannot be used now has the whole square, and no square under the pointer (`004f9260`, `004f9ed0`):

| Item | When |
|---|---|
| Any | It is no longer at its place in the pack |
| A potion or a scroll | None is left |
| A spell of the spellbook | The mana does not suffice |
| One with `invoke` 2 | It is not worn |
| Sneak (145) | Within 5 seconds of a hit |
| The spells 45, 115 and 122, which touch | The player has a target, and the target is further off than 512 units |

A missing reagent is not shown.

### What a slot can hold

| Taken | Not taken |
|---|---|
| Everything of the spellbook: the places 140 to 339 of the pack, spells and abilities | A page, a mixture or a rune of the pack, learned or not |
| Of the pack (`004f97e0`): potions (8), scrolls (9), food (13), lights (16), an item with an `invoke` above 0, and a crystal (12) with `use_effect` 9 | Any other item: weapons without an `invoke`, reagents, tools, keys |

So a page has to be learned first. Then its spell is taken from the spellbook.

### What the pointer does

The pointer is shown in point-and-click mode, and in the other mode while a window or a bag is open (`00453d80`).
Without the pointer the bar is used by its keys alone.

| Action | Does |
|---|---|
| Left press on a spell of the spellbook | The spell goes on the pointer |
| Release on a slot after a drag, or a second left press there, with something that fits | The slot takes it, and what the slot had goes on the pointer. An item stays where it is in the pack |
| Left press on a slot with something that the player has, with nothing that fits on the pointer | Uses it. What is on the pointer stays there |
| Right press on a slot with something that the player has, with nothing on the pointer | Takes it off the slot, onto the pointer. A shaded slot whose item is gone cannot be emptied this way |
| Right press anywhere with a spell or the content of a slot on the pointer | The pointer lets it go. So two right presses empty a slot |
| Right press with an item of the pack on the pointer | Drops the item on the ground (`004f9db0`), over the bar too |
| A press on a slot while the pointer mends or identifies | A sound |
| Left press on the weapon | Changes between the melee and the ranged weapon, as Q does |
| Left press on a button of a window or a bag | Opens it, and closes it again (`00453cd0`, `0044c3e0`) |
| Left press on the buttons of the modes | Turns shield block mode on or off (`0041af10`, in point-and-click mode only), and point-and-click mode (`0041b1a0`) |

**Where areas meet**, the bar answers first, before the bags and the windows, although these are drawn over it. Each
frame notes the areas that react, and the first one that holds the pointer is taken (`004b5aa0`).

**The description** of what a slot has is drawn with its right edge at 1260 and its lower edge at 899 (`00508060`). It
has the name, the mana, the time of the cast ("instant" up to 500 ms) and the cooldown, or what is left of the cooldown
(5240 to 5244, 5274), in whole seconds or minutes and one more. Then it says what the spell or the item does. These are
[the lines of the spellbook](loot-and-spells.md#the-description-of-a-spell), with two differences:

- An item of the pack shows no mana. When it has to be worn for its spell, and is not, a red line says so (5275).
- The potions have a sentence of their own, with what they give back: 2700 to 2703.

The description of the weapon is that of an item, from 308, with its lower edge at 966.

### What a key or a press does

`00443c30` turns the key into a slot, and `004f9240` hands the slot to the frame routine. The keys 0x02 to 0x0D are the
first row, and 0x3B to 0x44, 0x57 and 0x58 are the second. The key 0x90 is the last slot of the first row too. The keys
work beside an open window or bag and in a conversation. They do not work at a lock, whose loop does not run the frame
routine (`005092a0`). A use needs the item to be at its place in the pack. Then:

| | |
|---|---|
| A spell of the book that touches (45, 115, 122), with the target too far off (`004f9ed0`) | Nothing |
| Sneak (145) in combat, when the player does not sneak already | [A text over the player](notices.md#what-gives-a-combat-text): I can't do that right now (6800) |
| Charge (142) without a creature as the target | I need a target to do that (6801) |
| The player rolls or is on a ledge (`0044c050`), swings, staggers, sleeps or is held | Nothing, and the press is lost (`004b3ab0`) |
| The player guards | The guard goes down first (`00424cf0`) |
| The item cools down, the second of the last spell is not over, or mana, a reagent or a charge is missing | Sound 22 (`004c7760`, `004c7ad0`) |
| Otherwise | [The cast](../spells.md) or the use of the item (`0044c050`, `004c79f0`, `00435460`) |

### When a slot's item moves or is used up

A slot has a record of 12 bytes: an i32 that is 1 when something is on the slot, an i32 for the place in the pack and an
i32 for the item.

| | |
|---|---|
| The item moves in the pack, onto the body or off it | The slot follows it (`004f9960`, from `0044c1a0` and `00509480`) |
| The item is used up (`004f9530`), or its place has another item or none when the slot is drawn or used | The place becomes −1, and the item number stays. The icon is shaded |
| The player gets an item of that number, in any way | The first slot that waits for it has its place (`004f95a0`, from `004c32a0`) |
| Another stack of it was in the pack already | Nothing: the slot waits for a stack that the player gets later |

**A new character** has something on the bar. [The kit](../character-growth.md#the-kit) names a slot, counted from 0,
for each potion, scroll, spell and crystal in it (`0052cf40`). The potions of everyone's kit are on slots 10 and 11, the
keys − and =.

### What a saved game stores

The 24 records are in [the sheet](../../formats/saved-games.md#the-character-sheet), from +0x550E, the first row and then the
second. After them comes a third row, which the program empties together with the others (`004f94a0`) and never uses.
Each player of a network game has their own records. The slots of a saved game of version 200 are emptied when it is
loaded.

## The cast bar of Steam

The routine of the action bar draws the cast bar while something is left of a cast (`004f8230`, `03412cf0`). For a
player of a network game who waits for the host, another routine draws it too, with the bar empty (`0044de60`).

All pieces are of texture 6. Positions are from 524, 869:

| What | Record | In the texture | Where |
|---|---|---|---|
| The frame | 22 | 232 × 28 at 2, 2 | 0, 0 |
| The bar, when r is above 0 | 23 | r + 6 wide, 22 high, at 5, 36. r + 12 when it is full | 3, 3 |
| The name of the spell, in small letters | Font 18, white | | Centred on 113, on the line at 15 |
| The end of the bar, when r is above 0 | 24 | 15 × 32 at 4, 63 | r + 2, −3 |

r is the percent of the cast that is done × 214 / 100, rounded down. The percent is the time that has passed over the
whole time (`03412cec`).

- The cast bar is shown for [a spell that works at the end of its time](../spells.md#learning-mana-and-cooldowns), from
  the start of that time (`00424440`, from `00431e40`). A spell without a time shows no bar.
- The name is [the name of the spell](../../formats/tables/character-tables.md), string 9000 + the number of the spell
  (`00431eb1`, from the table that `00457760` fills).
- Damage that delays the cast adds to the time that is left, so the bar goes back (`00427b00`).
- The bar goes away when the time is over and when the cast is broken.

## What this engine does

`odl::data::Character::quick_slots` has 24 item numbers, with 0 for an empty slot. The Collector's Edition uses the
first 8 of them. `engine/rules/quick_slots.h` has the rules for both versions: what fits a slot, putting an item there,
which item of the pack a use takes, how many are left, and emptying the slots whose item is gone.

**The keys** are the actions `quick_slot_1` to `quick_slot_24` of
[`settings.json`](../../formats/configuration.md#what-this-engine-does), so the player can change them, which neither
game allows. `Controls::quick_slot_of` turns a key into a slot. `Ui::press_quick_slot` passes the slot on, unless what
is open holds it back. Once a frame, `Play::use_pressed_quick_slot` uses the item or casts its spell, as a press in the
pack does (`Play::use_or_cast`). `Play::advance` empties the slots of the Collector's Edition whose item is gone.

A slot here has the number of the item, not its place in the pack, which differs from both games:

- The slot stands for every item with that number. A use takes an item that is worn, or else the first one that the
  player carries.
- Another stack that the player already has serves a slot of Steam as soon as the first stack is used up.
- When several slots of Steam wait for the same item, the next item of that number that the player gets serves them all.

A number that no item has counts as an empty slot. The Steam version does not check for one.

### The quick keys of the Collector's Edition here

The player opens the pack on one of the tabs ARCANE to INVOKE, points at an item and presses a key from 1 to 8. The item
is then on [the panel](#the-panel) under the pack, and the key uses it in play. A left press on an icon of the panel
closes the pack and uses the item too, or takes it to the lock that the pack is open for.

`ui::QuickKeys` (`engine/ui/quick_keys.h`) draws the panel, and its `under` says which key's item, or the item in the
large field, a point is on (1.5C `004de9d0`). It is given the icon and the count of each key. `game/ui_quick_keys.cpp`
connects it to the game: what the panel shows, the description of what the pointer is over, and the press of a key over
the pack (`Ui::put_on_a_quick_key`), which [is heard](../audio.md#interface).

The panel belongs to no role, as the action bar of Steam does not. It shows with the pack of the Collector's Edition, and
a game of Steam never shows that pack.

**A spell that attacks is made ready** by its key, or by a press on it in the pack or on the panel. Nothing is cast yet,
and no charge is taken. While the spell is ready, the panel is on the screen in play, and every press of the attack
button casts the spell:

| | |
|---|---|
| The attack button | Casts the spell. With a breakable prop ahead and no enemy, it hits the prop instead. Without a charge, sound 22 is heard and the spell stays ready |
| F, the action `ready_spell` | Puts the spell away. With none ready, it makes ready the spell of the last time, or else that of the first key with a spell that attacks |
| Q, the action `swap_weapon` | Puts the spell away. With none ready, it changes the weapon |
| An oil, or the spells 29, 39 and 40 | Put the spell away once they are used |

`Play::make_ready` makes a spell ready, `Play::has_a_ready_spell` says whether one is, and `Play::toggle_ready_spell` is
the key F. The weapon stays in the hand, as in the game. A press waits until the player is free, but a press of the
attack button in the meantime is lost.

What differs from the game:

- The spell that is ready comes back with [a saved game of this
  engine](../../formats/engine-saves.md#the-character-of-a-player), as in the game. It is not read from a saved game of
  the original: then no spell is ready.
- R casts the last spell again, at once, and the plain window of the spells casts at once too. Neither is in the game.
- The plain window of what is carried cannot put an item on a key.
- There is no page of the camp yet, which shows the panel too.

### The action bar of Steam here

`ui::SteamActionBar` (`engine/ui/steam_action_bar.h`) draws [the bar](#the-action-bar-of-steam) at the lower edge of the
screen, and its `pressed` says which slot or button a point is on (steam `004f9f90`). Every game of Steam has the bar.
It is under every other part of the UI, and like the cast bar it belongs to no role.

`game/ui_action_bar.cpp` connects it to the game. `rules::state_of_quick_slot` says [which slots are
shaded](#the-shade-of-a-slot), and `simulation::Casting::steady_for` how much is left of the second after a cast. In
that second neither a spell nor an item can be used. The bar answers the pointer while a window, a bag or a conversation
shows it. At a lock and in the menu it does not.

**An item goes onto a slot** from a bag or the equipment window, by a drag or by two left presses, and comes off it by
a right press (`Ui::use_slot_of_the_bar`). [What the pointer holds](pages.md#what-this-engine-does) then is the number
of the item, which stays in the pack. The pointer lets go of it once the player has no such item left.

What differs from the game:

- No spell or ability can be put on a slot, as the plain window of the spells has nothing to drag. One that is on the
  bar, from the kit or a saved game, can be moved.
- The pointer lets go of what it holds when it is no longer shown. An item that came off a slot is then on none.
- The button of the spellbook opens the plain window of the spells. That of the map does nothing yet.
- With the plain pack, each of the six buttons of the bags opens and closes that one window. With the plain window of
  the character or the page of the Collector's Edition, the button of the classes opens it too.
- The two buttons of the modes do nothing. The game has neither a point-and-click mode nor a shield block mode yet, so
  the pointer is always grey and the shield always gold.
- There is no option Auto-swap, so the piece in place of the weapon is shown only while the player fights with its
  fists.
- The description of a potion on a slot is that of the item in the pack. The time of its use, the cooldown and the
  sentence are not in it.
- In a game of Steam with parts of the Collector's Edition, the status bar, the message bar, the compass and the page of a
  conversation lie over the bar. Where they meet, the bar still takes the press.

How the part is built:

- It is given plain values for each frame: for a slot its icon, its count, how much of its wait is left and whether it
  can be used, and for a button whether its window or bag is open. It knows nothing about items or spells.
- The letters on the buttons of the windows are given to the bar with its art. The keys of the slots are part of the
  art, as no one can change them in the game.
- `State::seconds` can be the time of any clock. The glow of the buttons follows from this time.
- The cast bar is [a part of its own](#the-cast-bar-of-steam-here). The routine of the game draws it under the action
  bar.
- The bar shows nothing of the experience, and only its slots and buttons answer the pointer, as in the game.

### The cast bar of Steam here

`ui::SteamCastBar` (`engine/ui/steam_cast_bar.h`) draws the bar that fills while the player casts (steam `004f8230`):
its frame, the part of the cast that is over, and the name of the spell in small letters in the middle. It is in the
middle area of a wide screen, and its pieces and its text are scaled like those of the player frame.
`simulation::Casting::progress` gives the spell and the part. It does so only for a cast with [a
countdown](../spells.md#damage-during-a-cast), as in the game. Damage delays the cast, and so sets the bar back.

Every game of Steam has the cast bar. It belongs to no role: the Collector's Edition shows nothing of a cast, and its
install does not have the art, so there is nothing to choose.

## Showing the game of the other version

| Part | Shows the other version's game? |
|---|---|
| The quick keys of the Collector's Edition | Not a Steam game as it is. It has 8 keys for 24 slots, spells have no charges to count, and no spell is made ready. A Steam install has all of its art |
| The action bar | Not a game of the Collector's Edition: that install does not have its art |
| The cast bar | Not a game of the Collector's Edition, for the same reason |

## Open points

- Whether the violet rectangle under the panel of the Collector's Edition has the same use as the one [under the status
  bar](player-frame.md#the-status-bar), which the copy to the screen skips.
