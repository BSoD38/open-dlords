# The windows of Steam

The windows and the bags are drawn over the running game (steam `00453d80`). While one of them is open, the pointer is
shown, and Esc closes all of them. A key or a button of the action bar opens a window and closes it again:

| Window | Routine | Texture | Where |
|---|---|---|---|
| Equipment (C) | `00500640`, `004ff950` | 8 | 16, 152 |
| Class and skills (V) | `00501a00` | 10 | 16, 152 |
| Bags (I) | `004ff130`, `004fec20` | 4 | From the lower right |

Opening a window closes the window that is already open. The bags stay open. In every window the cross at the upper
right is lit while the pointer is on it, and a click on it closes the window.

## The bags

The pack has 120 slots, 20 in each bag: Weapons, Armor, Jewelry, Potions & Scrolls, Keys & Quest and Junk Bag (5195 to
5200). [Where a new item goes](../inventory.md#steams-inventory-slots) is a rule of the pack. The key of the bags
closes all bags when any bag is open, and otherwise opens all of them, in the order 0, 1, 3, 4, 5, 2.

A bag is record 6, 319 × 268. The bags are stacked on each other in the order in which they were opened:

- the first bag is at 951, 631, and has the gold under it: record 7, 319 × 23 from 0, 268;
- each further bag is 278 higher up;
- a bag that would be above 10 starts a new column, 329 further left, at 631 again. So a column holds three bags.

From the corner of a bag:

| What | Font | Where |
|---|---|---|
| The title | 31 | Centred on 152, on the line at 19 |
| The slots, 5 in a row and 4 rows | | 23 and 55 more, 33 and 55 more, 52 × 52 |
| The count, for potions and scrolls (8, 9), `***` from 1,000 on | 20, white (`004feee7`) | Ends 42 right of the left edge of the slot, on the line 14 below its top |
| GOLD (5120) and the amount | 31, 34 | 28, and ends at 284, on the line at 279 |
| The cross, lit | | Record 8: 17 × 17 at 278, 8, from 5, 315 |

The slot under the pointer has record 27 of the texture 6 over it, 1 across and 1 down, as
in [the lock screen](lock-screen.md#in-steam).

## What the pointer does

| Action | Does |
|---|---|
| Left press on an item | Picks it up: its icon goes with the pointer, and the slot shows it in grey |
| Release on another slot, or a second left press there | [Moves it there](../inventory.md#steams-inventory-slots) |
| Release on the same slot or beside the slots | Keeps it on the pointer until the next left press on a slot |
| Left press on the same slot, with the item on the pointer | Puts it back |
| Right press anywhere while an item is on the pointer | Drops it on the ground, the whole stack, and does nothing else |
| Right press on a spell that can be learned | Learns it: the spell goes to the spellbook, and New Spell %s Added To Spellbook (5245) is shown. A spell that cannot be learned only gives a sound |
| Right press on a repair kit | The pointer goes into a mending mode: the next left press on a weapon, a piece of armour or a shield [mends it](../inventory.md#mending). A right press ends the mode |
| Right press on a potion, a scroll, food, a light, or an item with an `invoke` above 0 | Uses it |
| Right press on any other item with a text | Shows the text in a window, or closes it |
| Right press on any other item | Nothing. Gear is put on by moving it |

A right press goes by the first row of this table that applies. The spells are the items of the categories 7, 12, 21 and
22, and the repair kit is kind 1 of category 20. The line about a learned spell is shown for 3.5 seconds (`0056a7b0`),
and the text of an item is one of the quest texts (`005030e0`).

- **On the pointer** the icon is 52 × 52 with its upper left corner at the pointer (`004fe300`), drawn over everything
  else. A pointer in mending mode has record 162 of the texture 15 (`interface_DL2012/ShopPage_DL2012_GUI_V03_RM.bmp`),
  44 × 41 from 124, 707, in the same place.
- **In grey**, each pixel of an icon has 0.75 of the mean of its three colours. The 4 pixels along the edges of the icon
  keep their colours (`004195d0`).
- The description of the item under the pointer is also shown while the pointer holds another item.
- The mending mode lasts until the last use of the kit is gone or until a right press. A left press on something that
  cannot be mended gives a sound.
- Closing a bag does not take the item off the pointer, even when it is the last open bag (`0044c3e0`).

## The equipment window

Record 28, 500 × 598, at 16, 152. The slots are places of the layout, 52 × 52, 349 down and
55 more for each:

| | At 45 | At 434 |
|---|---|---|
| 1 | Helmet (120) | Gloves (127) |
| 2 | Necklace (121) | Bracers (128) |
| 3 | Shoulders (122) | Ring (129) |
| 4 | Torso or robes (123) | Ring (130) |
| 5 | Belt (124) | Main weapon (131) |
| 6 | Trousers (125) | Shield or second weapon (132) |
| 7 | Boots (126) | Ranged weapon (133) |

The number in brackets is the number of the slot in the pack. Ammunition has slot 134, but
[cannot be put on](../inventory.md#equipment-slots), and nothing shows it.

[The presses](#what-the-pointer-does) on a slot are those of the bags, the right press too. The slot under the pointer
has the same record 27 over it, 1 across and 1 down. The description of its item has its left edge 62 right of the left
edge of the slot and its lower edge at the top of the slot.

**The player** stands in the middle of the window (steam `00504be0`, `00504a20`). The art of the window has there a
sheet of parchment from 88, 205 to 412, 520, with a shadow on the ground at 250, 497. The model is drawn with what it
wears and in its current pose, after the window and its slots (steam `0050b5e0`), and lies over them. The descriptions
are drawn after the model.

- **The camera** (steam `00504870`, `00504720`) stands 6,144 + 2,152 × t in front of the feet and
  2,336 + 640 × t to the left of the player, 160 more at the most, with t = (0.8 − height / width) /
  0.2, and 864 up. It looks level and straight back against the way the player faces, with the view
  of the whole screen and [the zoom](../camera.md#the-two-versions) of 1.3.
- This puts the feet at 266, 650 of the layout on a screen of 5:4, on the shadow, and makes 1,800 units 288 pixels high.
  On wider screens up to 16:9 the feet are at most 7 pixels of the layout from the middle of the window, and the player
  is about as high in it. The player is not stretched as the art is.
- **The player** is turned to face the camera.
- **The light** is that of [the portrait](player-frame.md#the-portrait-on-the-player-frame) (steam `004a4800`). It is as
  far in front of the feet as the camera and 2,912 up (steam `00504720`).

The texts, from 16, 152:

| What | Font | Where |
|---|---|---|
| The name | 32 | From 106 less half of its width, on the line at 24 |
| `Lvl n - race class` (5194), of the first class | 37 | From the same place, on the line at 40 |
| The attribute i (1100 + i) | 33 | 52, on the line at 85 + 18 × i |
| Its value, with the gear | 36 | Ends at 224; while there are points to spend, centred on 283 |
| HEALTH (5127), `now/most` | 33, 34 | 98; ends at 227, on the line at 547 |
| Mana (5239), `now/most` | 33, 34 | The same on the line at 565 |
| ARMOR (5114) and the number | 33, 34 | 270; ends at 399, on the line at 547 |
| EXP (5107) and all experience | 33, 34 | 270; ends at 399, on the line at 565 |

The window opens in one of two ways, depending on whether the character has points for attributes. It stays that way
until it closes.

**With no points**, record 98 is the panel at the right, 207 × 91 at 252, 90, and the six
numbers are in it: the names 8100 + i in the font 33 from 272, and the values in the font 34
ending at 444, on the lines at 85 + 18 × i:

| Name | Value |
|---|---|
| STRIKE | `(Lvl n)  p%`, the chance to hit a target of the player's own level, from 5 to 100 |
| DAMAGE | `a-b`, and `/a-b` for a second weapon |
| CRITICAL | `p%` with two decimals |
| SPEED | With its sign |
| PARRY/DODGE | `p/d`, both with two decimals |
| PROTECTION | `p%` with one decimal: how much of 1,000 points of damage the armour takes off |

[How they are worked out](../combat/steam.md#the-numbers-in-steams-equipment-window) is among the rules of
the fight.

**With points**, record 99 is the panel, 211 × 108 at 242, 72. It has Bonus Points (5211) in the font 33 on the line at
85, centred on 398, and the number of points in the font 34, centred on 396 on the line at 130. Each attribute has an
arrow down at 238, 69 + 18 × i and an arrow up at 302, 69 + 18 × i, 30 × 25, lit by the records 113 and 114. The arrow
up answers while there are points left. The arrow down answers while points have been put into that attribute since the
window opened.

- The points put in count in the value that is shown, and nowhere else yet.
- **Closing the window makes the points final** (steam `004ff8a0`): each attribute rises by the points put into it, with
  the gear and without, and the numbers of the character are worked out again. There is no button for this. Everything
  that closes the window does it: its cross, its key, Esc, another window, a conversation, a shop (`0044c380`).
- Death closes nothing. The arrows still answer for a dead player, and closing the window still works.
- The window stays open through a change of the level, and the points put in stay with it.
- **A saved game loses the points that are put in.** They are taken off the player's points at the press, but the
  attributes only rise when the window closes. A player who leaves the game with the window open loses the points in the
  same way.

These areas answer the pointer, measured from 16, 152:

| Area | Size and place |
|---|---|
| The row of an attribute | 190 × 17 at 52, 72 + 18 × i |
| The row of a number | 190 × 17 at 272, 72 + 18 × i |
| The arrow down and the arrow up | 27 × 17 at 242 and at 302, 72 + 18 × i |
| The cross | 17 × 17 at 446, 22, lit by the record 29 from 18, 612 |

The texts under the pointer go on until an empty string, with the first as the title and the others in the font 33
(`004f8f40`, `004f8ff0`). An attribute has the strings from 8200 + 5 × i, also on its arrows, and a number has those
from 8800 + 4 × i. The frame ends at 1260 to the right and at 924 below. It is over the bags, as everything in this
window is.

## The class and skill window

Record 39 of the texture 10, 562 × 635, at 16, 152. In places of the layout:

| What | Font | Where |
|---|---|---|
| The name; `Lvl n - race class` | 32, 37 | From 122 less half of the width of the name, on the lines at 186 and 203 |
| The class in place i, its name (1400 + n) | 31 | Centred on 101 + 96 × i, on the line at 245 |
| Its icon, 52 × 52 | | 77 + 96 × i, 259 |
| Skill Points (5206) and their number | 37, 34 | Centred on 202 and on 270, on the lines at 398 and 397 |
| The box of that number | | Record 166: 36 × 28 at 254, 380 |
| The group g, for the first five (8150 + g) | 31 | 56, on the line at 445 + 50 × g |
| The skill n of the group g | | Record 41: 37 × 41 at 157 + 37 × n, 420 + 50 × g |
| The skill n that the class in place i gives (group 5) | | The same piece at 65 + 96 × i + 40 × n, 321 |
| The icon in it, 29 × 29 | | 4 across and 4 down in it |
| The level, also 0 | 20 | Ends 29 right of the left edge, on the line 29 below the top |
| The progress to the next level | | The left part of record 42: 29 × 2, 4 across and 36 down. It is 1 pixel longer than its share, 29 at the most, and not there without any skill experience |
| HERALDRY (5011) | 31 | 56, on the line at 723 |
| The heraldries, 11 in a row, 22 at the most | | 157 + 34 × n, 680 and 43 more, 35 × 44 |

- The icons are in these places of the textures:

  | Icon | Place | Texture |
  |---|---|---|
  | The class n | 612 + 54 × ((n − 1) mod 7), 320 + 54 × ((n − 1) / 7) | 10 |
  | The icon number k of a skill | 614 + 37 × (k mod 11), 4 + 37 × (k / 11) | 10 |
  | The heraldry h | 2 + 36 × (h mod 14), 2 + 46 × (h / 14) | 27 (`HERALDRY_DL2012_GUI_V01.bmp`) |

  A class whose quest is not done is drawn [in grey](#what-the-pointer-does). The icon of a skill always has its
  colours.
- The skills stand in the order of a table of 57 rows of 12 bytes at `00787f38`: the skill, its icon,
  room for flags, whether it needs a class, the group, −1 for none, and room for the class. The icon
  of every skill has the number of the skill. The groups are WEAPONRY, DEFENSE, MAGIC, THIEF and
  GENERAL.
- A skill is shown when it needs no class, when a class of the player gives it, or when the player has a level in it
  (`004fdf70`). A skill that two classes give stands under the first of those classes.
- **A left press on a skill** [spends a point](../character-growth.md#attributes-and-skills) on it at once, also on a
  skill without any level (`00453d80`). When the skill is at the level of the player, the press takes no point and shows
  Skill Level may not exceed Hero Level (5278) for two seconds. Without a point the press does nothing.
- **The texts under the pointer** are in [the frame of Steam](item-description.md#the-frame-in-steam). Whatever they are
  about, the frame ends at 1260 across and 899 down:

| Over | Lines | Font |
|---|---|---|
| A class (`004f8e40`) | `n Class` (5286), or Quest for n Class (5283) while its quest is open | 38 |
| A heraldry h (`004f8d00`) | Its name, 2400 + h | 47 |
| | 7800 + 3 × h and the two after it, the last two only when they are not empty | 34 |
| A skill s (`00508b80`) | Its name, 1800 + s, and Skill (5262) | 38 |
| | Those of 8501 + 5 × s and the three after it that are not empty, as they are written | 33 |
| | An empty line, and LEVEL: n (5036) | 34 |
| | Progress: a/b (c%) (5261): the skill experience, and what the next level takes | 33 |
| | Next Skill Point improves to Level n (5276) when a + 100 is more than b, else Next Skill Point increases to a/b (c%) (5277), with a + 100 in place of a | 36 |

## What this engine does

`ui::SteamClasses` (`engine/ui/steam_classes.h`) is the class and skill window of a game of Steam, unless the settings
ask for the plain window. `add` draws it from a plain account of the player (`SteamClasses::State`), `describe` adds the
text of what is under the pointer, and `pressed` says what is at a place of the screen: the cross, a class, a skill or a
heraldry. `Ui::shown_classes` fills the account with what `rules::Growth` says of each skill, and
`Ui::press_the_steam_classes` does what a press asks. The text goes over the bags.

Not as in the game:

- A raise makes no sound.
- A player who is dead cannot raise anything.
- Skill Level may not exceed Hero Level is among the lines about what the player picked up.

`ui::SteamEquipment` (`engine/ui/steam_equipment.h`) is the equipment window of a game of Steam, unless the settings ask
for the plain window. `add` draws it from a plain account of the player (`SteamEquipment::State`), `describe` adds the
text of an attribute or a number, and `pressed` says what is at a place of the screen. `Ui::shown_equipment` fills the
account, with the six numbers of `rules::CombatRules::fight_numbers`. The slots of the window are slots of the pack, so
what holds for the bags also holds for them (`Ui::use_steam_slots`). The image of the player is drawn over the slots,
and the descriptions of the window and of the bags over the image.

**The points that are put in** are a `rules::BonusPoints`, which `Play` has while the window is open. The character
keeps its points until the window closes. Then, in one step, the attributes rise and the points are taken. `Ui::show`
compares once a frame whether the window is still open, so it does not matter what closed it. A game that is saved
meanwhile has all points unspent, and a game that is loaded starts without any points put in.

Not as in the game:

- The player in the window is a still image, standing at ease. On any screen it is seen as the game shows it on a screen
  of 5:4.
- The arrows make no sound.
- A saved game does not lose the points that are put in.
