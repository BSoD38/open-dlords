# The quick slots, the action bar and the cast bar

The items and spells that the player puts on keys, in both versions: where everything goes, what fits in a slot, how it gets
there, and what a key does. Items come from [the pack](pages.md), and the cost of casting is in [spells](../spells.md). How a
part of the interface is built is in [the UI](README.md).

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

Positions of the Collector's Edition are in pixels of the screen: W and H are its width and
height. Those of Steam are in [the layout of 1,280 × 1,024](drawing.md#how-large-it-is-on-the-screen).
A text of the Collector's Edition is at its top left corner, and one of Steam stands on the line
that is given. A record is one of the table at `007883c8`: six numbers, two for the place, two
for the corner in the texture, and the size.

## The quick keys of the Collector's Edition

### The panel

`004de9d0` draws it. It is called from two places:

- in play (`00443d30`, from `00443e00`), while a spell is ready. Nothing on it can be clicked;
- by the pack (`004dd550`, through `004decd0`) on every tab but EQUIP, and by the page of the
  camp (`004e8bd0`), always. There its icons can be clicked.

X is W − 289 and Y is H − 100, which is 511, 500 at 800 × 600.

| What | Art, of `interface/` | Where |
|---|---|---|
| The panel, green where it shows nothing. The digits 1 to 8 are painted on it | `MagicHotMenu06.bmp`, 279 × 99 | X, Y |
| The item that is ready, or that was ready last and is still at its place in the pack | Its large icon (`006a3924`), icon 34 for a number outside 0 to 670, without the outer 6 pixels. A crystal shows how full it is, from two bitmaps (`004dc640`) | X + 25, Y + 13 |
| The icon of key k, from 0 | [The small icon](#the-small-icons), 25 × 25, every pixel drawn. Icon 0 for a number outside 0 to 153 | X + 105 + 45 × (k mod 4), Y + 14 + 38 × (k / 4) |
| How many, when above 0 | The [font of slot 13](../../formats/fonts.md#how-the-game-loads-and-draws-the-bitmap-fonts) | Ends 26 right of the left edge of the icon, 16 below its top |

- The number of a crystal (category 12) is its charges over `charges_per_use`.
- The grey icon is drawn when the item has a `quantity` of 1 or more and none is left
  (`004dc7f0`).
- With an item in the large field its name stands on a plate over the panel (`004e6ea0`). n is
  the width of the name:

| What | Art | Where |
|---|---|---|
| The left of the plate | The first n + 46 pixels of `HitDamageBarV2.bmp`, 220 × 21 | X + 13, Y − 15 |
| The divider | `HitDamage_DIVIDER.bmp`, 9 × 17, every pixel drawn | X + 50 + n, Y − 13 |
| The right of the plate | The last 35 pixels of `HitDamageBarV2.bmp` | Right of the divider, Y − 15 |
| The name, in capitals, cut to 150 pixels | Font slot 13 | X + 36, Y − 10 |
| How many | Font slot 13 | Centred 13 right of the divider, Y − 10 |

### What a key can hold

The pack gives an item to a key while the pointer is on its icon and one of the keys 1 to 8 is
pressed (`004dd550`, from `004dda86` on).

| | |
|---|---|
| Tabs that do it | 6 to 11: ARCANE, CELESTIAL, NETHER, RUNE, POTION and INVOKE |
| Not | A reagent (category 10) on the tab NETHER, and a rune (11) on the tab RUNE |
| Heard | One sound when it worked (`009c80c4`), another when it did not (`009c80b8`): a wrong tab, no item under the pointer, one of the two above |

The item leaves the key that it was on, and takes the place of what was on the new one. There
are no skills and no attacks on a key.

### What a click does

On the pages that show the panel:

| Pointer | Does |
|---|---|
| Over an icon | The description of the item, with its right edge at W − 293 and its top at H − 96 |
| Left press on an icon, small or large | What a left press on that item in the pack does: closes the page and uses it |
| Right press | Nothing |

The hot area of a small icon is 35 × 35, from 5 left and 5 above it.

### What a key does in play

If the item is still at its place in the pack, the key does what a click in the pack does
(`00443e00`):

| Item | Does |
|---|---|
| One with a text | Opens the text |
| `use_effect` 4, a spell that attacks | Makes it ready, and casts nothing (`00424070`, at `00424543`) |
| Any other | Works at once |

### A spell that is ready

What the player is doing is then state 0x10 (`0315e920`), with the item at `0319f380`.

- **The action button casts it** (`00443af0`, `004add80`, `00422e30`), again with every press for as
  long as there are charges.
- **F** (`split_party`, FAST MAGIC MENU, `00415830`) puts it away and takes the weapon back. With
  the weapon in hand F makes ready the spell that was ready last, if it is still at its place.
  Otherwise it takes that of the first key with an item of `use_effect` 4.
- **Q** (`attack_mode`, `00419060`) puts it away too. Without one it changes the weapon.
- An oil (`use_effect` 5) and the spells 29, 39 and 40 end it (state 0x15).

### When a key counts

Only in play: a page, a conversation and a lock have loops of their own, which do not look at these
keys (`00443e00`). A press while the player swings, guards, staggers or uses something waits until it
is free (`004ada40`, `0049a4a0`), and so does one while it sleeps or is held, but for
[the spells that free it](../spells.md#what-a-cast-takes). A later press takes its place. A use that
lacks something is heard: sound 22 (`004ad8c0`).

### An item that is gone

A key keeps two numbers: the place in the pack and the item. It is emptied when the place has
another item or none, which the game looks at after each use (`004dbc70`, from `004ad540` and
`004adb30`), when it draws the panel and when the key is pressed.

| | |
|---|---|
| The last of a potion or a scroll is used | The item leaves the pack (`00422c30`), and its key is empty |
| Pages, crystals, mixtures, runes and magic items without charges | They stay in the pack and on the key, in grey |
| The item is dropped | The key is empty |
| The item is worn or taken off | It has the same place, and stays |
| The player finds another | Nothing: it has to be put on a key again |

### The small icons

An item record [names one](../../formats/tables/item-table.md) at 0x26, 0 to 153. The program has 154
pairs of file names at `00607778`, one in colour and one in grey, for the pattern
`interface/spellicons/%s.bmp` (`0060ff70`). The loop at `00446e69` loads them with the loader that
lets nothing show through (`004024e0`) and keeps them at `006aa888`. All 308 files are 25 × 25
with 24 bits a pixel.

### What a saved game has

The keys are eight pairs of i16, place and item, at `00a03280`: one set for the program, and not
one for each player of a network game. The program empties them when it starts (`004dbc50`,
from `00446630`). They are [in the state of the game](../../formats/saved-games.md#the-state-of-the-game)
(`00516dc0`, `005177e0`), after the two lists of numbers that go with what each member is doing.

The spell that is ready comes back as well: what each member is doing is in the same state,
and the place and the number of the item that was ready last (`0315e8a0`) are in each member.

### No cast bar

The Collector's Edition shows nothing of a cast under way. Of the routines that draw, two read the
timers of an action: the conversation (`0043e300`) and the page of the camp (`004e8bd0`). Neither
draws anything of a cast. The program names no art for a cast bar, and `interface/` has none.

## The action bar of Steam

`004f9f90` draws it in every frame of the game (`00453d80`), and again under the screens that stop
the game, such as that of a lock (`005092a0`).

### Its pieces

| Texture | File, of `interface_DL2012/` | Transparency |
|---|---|---|
| 0 | `ActionBAR_DL2012_GUI_V07_RM.bmp`, 1280 × 128 | Alpha |
| 5 | `ActionBAR_Buttons_DL2012_GUI_V07_RM.bmp` | Alpha |
| 6 | `CastTime_DL2012_GUI_V2.bmp`, 256 × 128 | Alpha |
| 7 | `CoolDown_DL2012_GUI_V0.bmp`, 1024 × 512 | Green shows nothing |

In the order in which they are drawn:

| What | Texture, record | In the texture | Where |
|---|---|---|---|
| The plate of the second row, only while the pointer holds something that fits | 0, 1 | 660 × 44 at 311, 11 | 311, 907 |
| The bar | 0, 0 | 1280 × 72 at 0, 56 | 0, 952 |
| Its ends on a wider screen | 5, 202 and 203 | 17 × 56 at 111, 150 and at 135, 150 | −15, 968 and 1278, 968 |
| The weapon in use | Its icon | 52 × 52 | 246, 966 |
| Its key plate, with a Q in font 20, white, centred on 251 on the line at 1011 | 5, 79 | 14 × 15 at 62, 150 | 247, 1002 |
| In place of these two, without a weapon or with the option Auto-swap (`007d1924`) | 5, 217 | 65 × 70 at 160, 150 | 242, 954 |
| Slot i, from 0, of the first row | The icon of the item, or icon 0 for a number outside 0 to 670 | 52 × 52 | 307 + 56 × i, 966 |
| Slot i of the second row | The same | 52 × 52 | 307 + 56 × i, 902 |
| The windows: six buttons | 5, 10 to 15 | 36 × 39 at 2 + 41 × n, 52 | 5 + 39 × n, 976 |
| Their key plate, with the letter in font 20, white, centred on 2 right of the button, on the line 35 below its top | 5, 80 | 14 × 15 at 78, 150 | −2, 27 from the button |
| The bags: six buttons, in the order of [the bags](pages-steam.md#the-bags) | 5, 16, 17, 21, 18, 19, 20 | 36 × 39 at 2, 43, 207, 84, 125 and 166, each at 94 down | 1044 + 39 × n, 976 |
| A shield, for the shield block mode: grey while it is off in point-and-click mode, and else gold | 5, 219 grey, 220 gold | 31 × 37 at 248, 150 and at 248, 190 | 10, 926 |
| A pointer, for the point-and-click mode: grey while it is off, gold while it is on | 5, 221 grey, 222 gold | 31 × 37 at 285, 150 and at 285, 190 | 49, 926 |

On a slot, from its corner:

| What | Texture, record or font | Where |
|---|---|---|
| How many, for potions and scrolls (8, 9), `***` from 1,000 on | Font 20, white | Ends at 42, on the line at 14 |
| The key plate, record 79, with the key: 1 to 9, 0, −, =, f1 to f12 | Font 20, white. Font 43, the same in red, for Sneak in a fight, and for [a spell that touches](#the-shade-of-a-slot) while the target is too far off | 1, 36. The text is centred on 5, on the line at 45 |
| [The shade](#the-shade-of-a-slot) | 7 | 4, 4 |
| The square of a slot under the pointer | 6, 27: 50 × 50 at 90, 63 | 1, 1 |
| The square of a slot that has just been used, for 100 ms | 6, 26: 50 × 50 at 32, 63 | 1, 1 |

- An empty slot of the second row has no key plate and no hot area, but for while the pointer
  holds something that fits.
- **The buttons of the windows** are C the equipment, B the spellbook, V the classes and skills, L
  the quests, M the map and the menu. The letter is the key of the command (`004443d0`), and `*`
  for a key whose name is longer than a letter.
- A button whose window or bag is open has its piece 246 further right in the texture. An open
  one and the one under the pointer have a glow, record 46: 52 × 56 at 6, 150, at −8, −8 from
  the button.
- **The glow comes and goes** on an open window. So it does on the equipment while there are attribute
  points (sheet +0xCB), on the skills while there are skill points (+0xC7), and on the spellbook from
  when a new level brings a spell (`004fd460`) until it is opened (`005008c0`). It takes a second to
  come, a second to go, and stays away for a third (`008bf128`). The glow of an open bag and the one
  under the pointer stay.

### The shade of a slot

Texture 7 is a clock of 172 cells of 44 × 44, 22 in a row and 46 apart, from 2, 2. The first is a
whole square, and the others lose it clockwise from the top. With p percent of the wait left, cell
(100 − p) × 172 / 100, rounded down and 171 at the most, is drawn at an alpha of 154
(`004f80c0`).

p is the larger of two:

- what is left of the cooldown of the item itself: +0x14 of its record in the pack over
  +0x10;
- what is left of the second that every spell starts, for all slots that hold something
  (`03412ce8` of `03412ce4`).

The whole square is there, and no square under the pointer, for what cannot be used now
(`004f9260`, `004f9ed0`):

| Item | When |
|---|---|
| Any | It is no longer at its place in the pack |
| A potion or a scroll | None is left |
| A spell of the spellbook | The mana does not suffice |
| One with `invoke` 2 | It is not worn |
| Sneak (145) | Within 5 seconds of a hit |
| The spells 45, 115 and 122, which touch | The player has a target, and it is further off than 512 units |

A reagent that is missing is not shown.

### What a slot can hold

| Taken | Not taken |
|---|---|
| Everything of the spellbook: the places 140 to 339 of the pack, spells and abilities | A page, a mixture or a rune of the pack, learned or not |
| Of the pack (`004f97e0`): potions (8), scrolls (9), food (13), lights (16), an item with an `invoke` above 0, and a crystal (12) with `use_effect` 9 | Any other item: weapons without an `invoke`, reagents, tools, keys |

So a page has to be learned first. Then its spell is taken from the spellbook.

### What the pointer does

The pointer is there in point-and-click mode, and in the other mode while a window or a bag is open
(`00453d80`). Without it the bar is used by its keys alone.

| Action | Does |
|---|---|
| Left press on a spell of the spellbook | It is on the pointer |
| Release on a slot after a drag, or a second left press there, with something that fits | The slot has it, and what the slot had is on the pointer. An item stays where it is in the pack |
| Left press on a slot with something, with nothing that fits on the pointer | Uses it |
| Right press on a slot with something, with nothing on the pointer | Takes it off the slot, onto the pointer |
| Right press anywhere with a spell or the content of a slot on the pointer | Lets it go. So two right presses empty a slot |
| Right press with an item of the pack on the pointer | Drops the item on the ground (`004f9db0`), over the bar too |
| A press on a slot while the pointer mends or identifies | A sound |
| Left press on the weapon | Changes between the melee and the ranged weapon, as Q does |
| Left press on a button of a window or a bag | Opens it, and closes it again (`00453cd0`, `0044c3e0`) |
| Left press on the buttons of the modes | Turns shield block mode on or off (`0041af10`, in point-and-click mode only), and point-and-click mode (`0041b1a0`) |

**The description** of what a slot has (`00508060`) has its right edge at 1260 and its lower edge
at 899. It has the name, the mana, the time of the cast ("instant" up to 500 ms) and the cooldown, or
what is left of it (5240 to 5244, 5274), and then what the spell or the item does. That of the
weapon is the description of an item, from 308, with its lower edge at 966.

### What a key or a press does

`00443c30` turns the key into a slot, and `004f9240` hands it to the frame routine. The keys 0x02 to
0x0D are the first row and 0x3B to 0x44, 0x57 and 0x58 the second. The key 0x90 is the last slot
of the first row too. The keys work beside an open window or bag and in a conversation, and not at a
lock, whose loop (`005092a0`) does not run the frame routine. Use needs the item at its place in the
pack. Then:

| | |
|---|---|
| A spell of the book that touches (45, 115, 122), with the target too far off (`004f9ed0`) | Nothing |
| Sneak (145) in combat, when the player does not sneak already | A text over the player: I can't do that right now (6800) |
| Charge (142) without a creature as the target | I need a target to do that (6801) |
| The player rolls or is on a ledge (`0044c050`), swings, staggers, sleeps or is held | Nothing, and the press is lost (`004b3ab0`) |
| The player guards | The guard goes down first (`00424cf0`) |
| The item cools down, the second of the last spell is not over, or mana, a reagent or a charge is missing | Sound 22 (`004c7760`, `004c7ad0`) |
| Otherwise | [The cast](../spells.md) or the use of the item (`0044c050`, `004c79f0`, `00435460`) |

### An item that moves or is gone

A slot has a record of 12 bytes: i32 1 when something is on it, i32 the place in the pack, i32 the
item.

| | |
|---|---|
| The item moves in the pack, onto the body or off it | The slot follows it (`004f9960`, from `0044c1a0` and `00509480`) |
| The item is used up (`004f9530`), or its place has another item or none when the slot is drawn or used | The place becomes −1, and the item number stays. The icon is in shade |
| The player gets an item of that number, in any way | The first slot that waits for it has its place (`004f95a0`, from `004c32a0`) |
| Another stack of it was in the pack already | Nothing: the slot waits for one that comes |

**A new character** has something on its bar. [The kit](../character-growth.md#the-kit) names a slot from 0
for each potion, scroll, spell and crystal in it (`0052cf40`): the potions of everyone's kit are on
10 and 11, the keys − and =.

### What a saved game has

The 24 records are in [the sheet](../../formats/saved-games.md#the-sheet), from +0x550E, the first row
and then the second. Behind them is a third row that the program empties with the others
(`004f94a0`) and never uses. Each player of a network game has its own. The slots of a saved game of
version 200 are emptied when it is loaded.

## The cast bar of Steam

`004f8230` draws it. The routine of the action bar calls it while something is left of a cast
(`03412cf0`). So does `0044de60`, for a player of a network game who waits for the host: with the bar
empty.

Everything is of texture 6. From 524, 869:

| What | Record | In the texture | Where |
|---|---|---|---|
| The frame | 22 | 232 × 28 at 2, 2 | 0, 0 |
| The bar, when r is above 0 | 23 | r + 6 wide, 22 high, at 5, 36. r + 12 when it is full | 3, 3 |
| The name of the spell, in small letters | Font 18, white | | Centred on 113, on the line at 15 |
| The end of the bar, when r is above 0 | 24 | 15 × 32 at 4, 63 | r + 2, −3 |

r is the percent of the cast that is done × 214 / 100, rounded down. The percent is what has passed
over the whole time (`03412cec`).

- It is there for [a spell that works at the end of its time](../spells.md#learning-mana-and-cooldowns),
  from its start (`00424440`, from `00431e40`). A spell without a time shows none.
- The name is [that of the spell](../../formats/tables/character-tables.md), string 9000 + its number (`00431eb1`,
  from the table that `00457760` fills).
- Damage that delays the cast adds to what is left (`00427b00`), so the bar goes back.
- It goes when the time is over and when the cast is broken.

## What the code here does

`odl::data::Character::quick_slots` has 24 item numbers, 0 for an empty slot, of which the
Collector's Edition uses the first 8. `engine/rules/quick_slots.h` has the rules for both versions:
what fits a slot, putting an item there, the item of the pack that a use takes, how many are left,
and the emptying of the slots whose item is gone.

**The keys** are the actions `quick_slot_1` to `quick_slot_24` of
[`settings.json`](../../formats/configuration.md#what-the-code-here-does), so the player can change
them, which neither game allows. `Controls::quick_slot_of` turns a key into a slot,
`Ui::press_quick_slot` passes it on unless what is open holds it back, and
`Play::use_pressed_quick_slot` uses the item or casts its spell once a frame, as a press in the pack
does (`Play::use_or_cast`). `Play::advance` empties the slots of the Collector's Edition whose item is
gone. It differs from the games here:

- Nothing puts an item on a slot yet, and nothing shows the slots. They are filled by a saved game,
  one of the originals too, and by [the kit](#an-item-that-moves-or-is-gone) of a new character in
  Steam.
- A key with a spell that attacks casts it at once in the Collector's Edition too: no spell is [made
  ready](#a-spell-that-is-ready).
- The texts 6800 and 6801 are left out. The two keys then do nothing.
- No spell of Steam starts [the second](#the-shade-of-a-slot) in which no other can be cast or used.

A slot has the number of the item and not its place in the pack, which differs from both games:

- It stands for every item with that number. A use takes one that is worn, else the first that the
  player carries.
- Another stack that the player has already serves a slot of Steam as soon as the first is used up.
- When several slots of Steam wait for the same item, the next one that the player gets serves them
  all.

A number that no item has counts as an empty slot. The Steam version does not check for one.

### The action bar of Steam here

`ui::SteamActionBar` (`engine/ui/steam_action_bar.h`) draws [the
bar](#the-action-bar-of-steam) at the lower edge of the screen, and `pressed` says which
slot or button a point is on (steam `004f9f90`). It is not plugged into the game yet.

- It is given plain values for each frame: for a slot its icon, its count, the part of its wait that is
  left and whether it can be used, and for a button whether its window or bag is open. It knows no
  items and no spells.
- The letters on the buttons of the windows are given with its art. The keys of the slots are part of it,
  as no one can change them in the game.
- `State::seconds` can be the time of any clock. The glow of the buttons follows from it.
- The cast bar is [a part of its own](#the-cast-bar-of-steam-here). The routine of the game draws it under the
  action bar.
- The bar has nothing of the experience, and no place on it but its slots and buttons answers the
  pointer, as in the game.

### The cast bar of Steam here

`ui::SteamCastBar` (`engine/ui/steam_cast_bar.h`) draws the bar that fills while the player
casts (steam `004f8230`): its frame, the part that is over, and the name of the spell in
small letters in the middle. It is in the middle area of a wide screen, and its pieces and
its text are scaled as those of the player frame. `simulation::Casting::progress` gives the
spell and the part, for a cast with [a countdown](../spells.md#a-cast-that-is-struck) alone, as
in the game. Damage puts the cast off, and so sets the bar back.

Every game of Steam has the bar. It is of no role: the Collector's Edition shows nothing of a
cast, and its install does not have the art, so there is nothing to choose.

## Showing the game of the other version

| Part | Shows the other version's game? |
|---|---|
| The quick keys of the Collector's Edition | Not a Steam game as it is. It has 8 keys for 24 slots, spells have no charges to count, and no spell is made ready. A Steam install has all of its art |
| The action bar | Not a game of the Collector's Edition: that install does not have its art |
| The cast bar | Likewise |

## Open points

- What the two texts over the player (6800, 6801) look like, and how long they stay, belongs to the
  texts over the heads (`0056a810`).
- What the violet rectangle under the panel is for, as for [the status bar](README.md#open-points).
