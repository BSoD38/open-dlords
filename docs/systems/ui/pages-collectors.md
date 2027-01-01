# The pages of the Collector's Edition

One routine (1.5C `004ecf40`) runs a page after the other until one closes for good. A page
runs the frame of the game in its loop, as [the lock screen](lock-screen.md)
does.

| Page | Routine | Opens with |
|---|---|---|
| The worn gear and the pack, on the tab EQUIP | `004e3480` | The key of the equipment; the tab EQUIP of another page |
| The pack alone, on any other tab | `004dd550` | A click on that tab; the button INVENTORY of a lock |
| The character | `004ec760` | The key of the character |

The key of the character on the page of the gear goes to the character, and the key of the
equipment on that of the character goes to the gear. The key of the page itself, Esc and the
cross close it, and so does the key of the equipment on any tab of the pack.

From a lock the pack opens on the tab KEYS and lists nothing but the items of category 20 that
were not put away. Its tabs do not answer then, and the key of the character only closes it. When
it closes without a click on an item, the lockpick that was chosen before is put back.

The bitmaps are in `interface/`:

| Bitmap | Size | For |
|---|---|---|
| `inventorypage2H` | 347 × 457 | The pack |
| `equippage2D_01` | 300 × 482 | The worn gear |
| `tradeqty` | 313 × 166 | The quantity box |
| `alchemist2` | 313 × 319 | The panel of a mixture |
| `statpage_05` | 183 × 455 | The attributes |
| `class_skillspage_05` | 399 × 470 | The classes and the skills |
| `inventorytabbuttonsilver`, `inventorytabbuttongold` | 76 × 23 | A tab, and the open one |
| `invscrollup`, `invscrolldown` | 21 × 12 | The arrows of the scroll bar |
| `invscrollskull` | 11 × 14 | Its skull |
| `hsliderleft`, `hsliderright` | 13 × 22 | The arrows of the slider of a quantity |
| `hsliderskull` | 10 × 10 | Its skull |
| `nethermixbutton` | 66 × 23 | A button of the box or of the mixture |
| `redxglow` | 20 × 20 | The cross while the pointer is on it, but for the page of the character |
| `REDXCLASS` | 20 × 20 | The same on the page of the character |
| `stat_add` | | An attribute that can be raised |

## The pack

(1.5C `004e21f0`, `004e2070`.) L is W − 355, the left edge of the page.

| What | Font slot | Where |
|---|---|---|
| The page | | L, 32 |
| GOLD (5120) | 5 | L + 135, 458 |
| How much | 13 | Ends at L + 280, 458 |
| The title of the tab, 7250 + its number | 13 | Centred on L + 208, 65 |
| The tabs | | L + 9, 95 and 27 more for each |
| The caption of a tab, 7200 + its number | 13 | Centred on its button, 6 below its top |
| The icons, three in a row and five rows | | L + 104 and 71 more, 90 and 71 more |
| The arrows of the scroll bar, for 200 ms after a click | | L + 318, 87 and 431 |
| The skull | | L + 323, 103 + s, with s from 0 to 311 |
| The lit cross, while the pointer is on it | | L + 317, 49 |

What answers a click, with w and h for the size of the arrows:

| What | Rectangle |
|---|---|
| The cross | 26 × 22 at L + 315, 48 |
| Up | w × (h + s) at L + 318, 87 |
| The skull, which is dragged | 14 × 15 at L + 321, 102 + s |
| Down | w × (h + 313 − s) at L + 318, 118 + s |
| A tab, an icon | Its bitmap |

A click of the scroll bar goes on by a row. The wheel and the keys do not scroll: the wheel
moves the camera behind the page. With n items there are r = (n − 16) / 3 + 1 rows more than
fit when n is above 15, and the skull stands at the row times 311 / r.

**The tabs.** An item that was put away (flag 0x100 of its record) is only in the tabs 3 and 4:

| Tab | Caption | Lists |
|---|---|---|
| 0 | EQUIP | Weapons, armour, shields and jewellery that are not worn. Items with the flag 0x2000000 only for a woman |
| 1 | KEYS | Keys (6), lockpicks (20) |
| 2 | LETTERS | Letters (15) |
| 3 | JUNK | What was put away |
| 4 | ALL | Everything but category 0 |
| 5 | TRADE | Never shown. Its row stays empty |
| 6 | ARCANE | Spellbooks (7) |
| 7 | CELESTIAL | Crystals (12) |
| 8 | NETHER | Nether spells (21), and the reagents (10) that are not in the mixture |
| 9 | RUNE | Rune spells (22) and runes (11) |
| 10 | POTION | Potions, scrolls and food (8, 9, 13) |
| 11 | INVOKE | Lights (16) and everything with an `invoke` above 0 |

**The order** (1.5C `004dbcd0`) is by category, 0, 1, 2, 3, 4, 5, 17, 8, 9, 7, 12, 21, 10, 22,
11, 15, 6, 20, 16, 13, 14, 19, 18, and in a category by kind: weapons 3, 0, 2, 1; armour 5, 0,
7, 9, 8, 1, 2, 3, 4, 10, 11, 6; jewellery 2, 0, 1; ammunition 4, 5, 3, 2, 1, 0.

**An icon**

- is the bitmap of [the icon table](../../formats/tables/icon-table.md), 34 for a number that is not in
  it, at its own size;
- has the wear of armour, belts and shields over it (1.5C `004e1f40`): red 240 at an alpha
  of 64, 4 inside the icon at the left, the right and the bottom, and as high as the part
  that is worn off of the height less 8;
- of a crystal or a rune shows its charge by two bitmaps (1.5C `004dc3d0`): with c of the
  most m left, the rows from 47 − 28 × c / m on, or 55 − 37 × c / m for a rune, are of its
  own icon, and those above of the next number, which is the empty one. One row at the
  least while anything is left. The numbers are cut to whole ones;
- of an item that is worn has the golden frame of icon 35 over all (1.5C `004e1fa0`). On the
  page of the gear only what shows this icon has it, not what shows its `worn_icon`.

**What a click does**

| Click | On the page of the gear | On another tab |
|---|---|---|
| Left, on an item | Puts it on, or takes it off | Closes the page and uses or casts it. In the tab JUNK it takes it out of there, in the tab NETHER it puts a reagent into the mixture, eight at the most. From a lock, it is the lockpick |
| Right, on an item | Opens [the quantity box](#the-quantity-box). A worn item, and one with a flag of 0x40001, gives a sound and no more | The same |
| The pointer over it | Its description | The same |

While the quantity box is open, the worn gear and the player are not drawn, and nothing answers
a click but the box: the tabs, the scroll bar and the cross of the pack do not. Esc and the key
of the equipment do nothing either. The key of the character still goes to that page.

## The worn gear

(1.5C `004e1950`.) The page is at 10, 59. The places, from there:

| At | Across 21 | 54 | 119 | 215 | 248 |
|---|---|---|---|---|---|
| 33 | Trinket | Trinket | Helmet | Ring | Ring |
| 66 | Belt | | | Ring | Ring |
| 104 | Shoulders | | | Gloves | |
| 175 | Armour | | | Shield | |
| 246 | Trousers | | | Main weapon | |
| 317 | Boots | | | Second or ranged weapon | |

- Which place an item takes (1.5C `004e1600`): armour of the kinds 0, 1, 3, 4, 5 and 7 the
  armour, the trousers, the gloves, the boots, the helmet and the shoulders; jewellery of
  the kinds 0, 1 and 2 the trinkets, the rings and the belt. The main weapon is one of kind
  0, or of kind 3 with the flag 0x20000; the other weapons are in the last place.
- The trinkets, the rings and the belt show the `worn_icon`, when it is not 0.
- A click takes the item off. Its description is at 318, level with the top of its place.

| Text | Label, font slot 5 | Value, ending at | Font slot of the value |
|---|---|---|---|
| ARMOR (5114) | 38, 474 | 138 | 13 |
| PARRY (5115) | 38, 496 | 138 | 10 |
| INFLUENCE (5116) | 38, 518 | 138 | 13 |
| STRIKE (5117) | 177, 474 | 277 | 10 |
| DAMAGE (5118), with its sign | 177, 496 | 277 | 13 |
| SPEED (5119), with its sign | 177, 518 | 277 | 10 |

The numbers are those of the fight with everything that is worn, and ARMOR is the armour that a
hit meets. The speed is 100 × 724 / the
attack interval − 100, cut to a whole number, and what the heraldries add. 724 is the interval
at an Agility of 12. The delays of the gear and 25 ms for each point that the wearer falls short
count in the interval, which is 200 at the least. When the gear asks for more than its wearer
has, PENALTY −n (5049) is centred on 160, 178, in the font slot 10.

**The player** shows through the hole in the middle of the page (1.5C `004e32a0`). A black
rectangle of 113 × 266 at 104, 173 at an alpha of 144 darkens the world there, and over it is the
model of the player in the pose of the moment. The page, its icons and its texts are over both,
PENALTY too: the bitmaps go to a surface of their own, which is copied over the scene when the
frame is shown (1.5C `0048bca0`, `0040f840`).

- **The camera** (1.5C `004e2fc0`) stands 3,712 in front of the feet, 1,728 to the left of the
  player and 928 up. It looks level and straight back against the way the player faces, with the
  view of the whole screen: a focal length of 500 pixels on a screen 800 wide. So the feet are at
  167, 425. For other sizes of the screen it has other distances (1.5C `004e30e0`), by which the
  player keeps its size in pixels, as the page does.
- **The player** is turned to face the camera and 24 units past it.
- **The light** is that of [the portrait of Steam](player-frame.md#the-portrait-on-the-player-frame), 3,712
  in front of the feet and 2,976 up (1.5C `0048d480`).

## The quantity box

(1.5C `004e47b0`.) Drawn at 10, 174 in place of the worn gear.

| What | Font slot | Where |
|---|---|---|
| The name | 13 | Centred on 169, 207 |
| The icon | | 29, 236 |
| The first label, and its value | 5, 10 | 110, 241; ends at 223 |
| VALUE (5051), and its value | 5, 13 | Centred on 129, 292; ends at 223 |
| The slider: the left arrow, the skull, the right arrow | | 103, 261; 118 + p, 267; 220, 261, with p from 0 to 90 |
| The upper button and its caption | 5 | 242, 236; centred on 275, 242 |
| The lower button and DROP (5057) | 5 | 242, 269; centred on 275, 275 |
| The lit cross, while the pointer is on it | | 279, 191 |

| The item | First label | VALUE | Upper button |
|---|---|---|---|
| Not identified | ID CHANCE (5168), [the chance](../inventory.md#identifying) in percent | ??? | IDENTIFY (5055) |
| Worn off, and the character has the skill Repair | REPAIR (5169), how much of it would be whole again, in percent | $n | REPAIR (5056) |
| Any other | QUANTITY (5137), as many as the slider says | $n | CANCEL (5052) |

- The amount is p × most / 90 + 1, and the most at the most. An item that is no stack, a
  crystal, a rune and a rune spell are one, and of spellbooks the most is how many have their
  charge. The price is that of the amount, but of crystals and runes it is always that of all.
  The arrows go on by 1 and show for 200 ms.
- The arrows answer from their own place to that of the skull: 103 to 103 + their width + p,
  and 128 + p to the right end. The cross is 20 × 20 at 279, 191.
- Every button closes the box. So does the cross, and that alone does nothing else.
- The same box is that of a shop, with other captions.

## The mixture

(1.5C `004dcc30`.) On the tab NETHER while no quantity box is open: `alchemist2` at 10, 174.

| What | Font slot | Where |
|---|---|---|
| The name of what the reagents make, or the string 5014 | 13 | Centred on 169, 207 |
| The reagents that were clicked, four in a row | | 29 and 71 more, 232 and 71 more |
| What they make | | 29, 389 |
| QUANTITY (5105), and how many, 0 while they make nothing | 5, 13 | 111, 394; ends at 223 |
| The slider of the quantity box | | 161 lower than there |
| The button CLEAR (5015) | 5 | 242, 389; centred on 275, 395 |
| The button MIX (5016) | 5 | 242, 422; centred on 275, 428 |

A click on a reagent takes it out. CLEAR takes out all of them. MIX does that as well, and answers
only while the reagents make something. The [spells](../spells.md) say what comes of it.

**The descriptions** of what is on the panels start right of them, 14 from the mixture and 20 from
the quantity box, at the top of the icon.

## The character page

(1.5C `004eb9f0`, and `004ec760` for its clicks.)

**The left half**, `statpage_05` at 8, 68:

| What | Font slot | Where |
|---|---|---|
| The race (1300 + n) and the sex (1500 + n), in capitals | 13 | Centred on 104, 77 |
| The attribute i, its name (1100 + i) | 5 | 31, 115 + 23 × i |
| With the gear, and without | 13 | Centred on 115 and on 148, 115 + 23 × i |
| `stat_add`, when it can be raised | | 166, 113 + 23 × i |
| The glow around it | | 20, 109 + 23 × i |
| HERALDRY (5011) | 13 | Centred on 57, 263 |
| The first ten heraldries, five in a row | | 29 and 31 more, 281 and 40 more |
| The numbers, their names (8100 + i) | 5 | 31, 385 + 23 × i |
| Two values of each | 13 | Centred on 119 and on 160, 385 + 23 × i |

- The glow is `intf_efx/att_efxa%02d`, 8 bitmaps of 66 ms each.
- The six numbers are LIFE, STRIKE, DAMAGE, SPEED, PARRY and INFLUENCE. The first has the hit
  points and the most; the others the number without the gear and with it. What the gear adds to
  the attributes counts in both. DAMAGE and SPEED have their sign.
- An attribute answers over 160 × 19 at 23, 111 + 23 × i.

**The right half**, `class_skillspage_05` at R, 8 with R = W − 407:

| What | Font slot | Where |
|---|---|---|
| LEVEL (5106) and the level | 5, 13 | Centred on R + 71, 24 and 41 |
| EXP (5107) and all experience | 5, 13 | Centred on R + 335, 24 and on R + 334, 41 |
| ADV PNTS (5108) and the points to spend | 5, 13 | Centred on R + 45, 74 and 91 |
| NEXT LVL (5109) and `+n` | 5, 13 | Centred on R + 361, 74 and 91 |
| CLASS SPECIALIZATIONS (5012) | 13 | Centred on R + 203, 41 |
| The class in place i of the sheet | | R + 88 + 47 × i, 68 |
| The group g of the skills (8150 + g) | 13 | Centred on R + 55, 130 + 58 × g |
| The skill n of the group g | | R + 20 + 37 × n, 146 + 58 × g |
| Its level, when above 0 | 13 | Ends 8 before the right edge of the icon, 18 above its lower one |
| The glow of a skill that can be raised | | 2 left of the icon and 2 above it |

- The icons of the classes are in `ClassIcons/`, of the skills in `skills/` and of the
  heraldries in `heraldry/`, all in `interface/`. Their names are tables of the program at
  `00607634`, `006076c0` and `00607c48`. A class whose quest is not done, and a skill of level
  0, has the bitmap with `_bw` after its name.
- The skills stand in the order of a table of 45 rows of 10 bytes at `00659140`: the skill, its
  icon, room for flags, whether it needs a class, and the group, −1 for none. A skill that
  needs a class is shown only when a class of the character gives it or it has a level in it.
- The groups are WEAPONRY, DEFENSE, GENERAL, MAGIC, THIEF and DIABOLIC.
- The glow is `intf_efx/skill_efxa%02d`, 11 bitmaps of 66 ms each. A skill that cannot be raised
  now, and that a class of the character [learns for less](../character-growth.md), has a golden frame
  over its icon instead, the last bitmap of the table of the skills (`00657f28`). A class whose
  quest is not done does not count.
- The cross is 23 × 22 at R + 373, 25, and lit at R + 374, 26.

**The clicks**: an attribute or a skill with the glow is raised at once, for [its
price](../character-growth.md), and sparks fly from it. Nothing takes that back.

**The sparks** (1.5C `0052a570`, `0052a320`, `0052a5d0`) are 48 at once and one more each 20 ms for
200 ms. Each lives for 0.6 to 1.2 s and falls ever faster. It has the two textures of
`efxgfx/twinkle.al8`, one after the other, which add their light to what is below.

**The texts under the pointer** are in [the frame of a
description](item-description.md#the-frame-in-the-collectors-edition). The first line is the title, and the lines
go on until an empty string:

| Over | Strings from | Where |
|---|---|---|
| An attribute i | 8200 + 4 × i, and the price | 201, at the height of the row |
| A class c | 8300 + the entry c of a table at `006593d0` | R + 26, 490 |
| A skill s | 8500 + the entry s of a table at `00659304`, none for −1, and the price when it can be raised or has a level | The same |
| A heraldry h | 2400 + h, then those of 7800 + 3 × h and the two after it that are not empty | 201, at the height of its icon |
| The upper left corner, 176 × 60 | PERSONAL STATS (5154), then below | 12, 202 |

The personal stats (1.5C `004e14d0`) are a line for each resistance, `name: a% (b%)` with the names
from 9900, a with the gear and b without, then an empty line, DEATHS (5155) and KILLS (5156). They
cover the attributes.

## What the code here does

**The pack** of the Collector's Edition is four such parts, each with `under` and `add`:
`ui::PackPage`, `ui::GearPage`, `ui::QuantityBox` and `ui::MixturePanel`, in files of these names.
They share `ui::PackIcon`, an item with its wear, its charge and its frame, and `ui::AmountSlider`.
`rules::listed_in` says what a tab lists, and `Ui::use_the_pack` (`game/ui_pack.cpp`) does what a
press asks. For a lock the page lists the lockpicks alone; closed without a press, it leaves the
choice as it was. `rules::worn_on_the_page` says what is at which place of the page of the gear, and
its six numbers and the penalty are those of `rules::CombatRules`.

Not as in the game:

- The wheel scrolls the pack.
- The player on the page of the gear is a still, standing at ease, taken anew when the scene has
  dressed it in something else. The page grows with the screen, and the player with it.
- The arrows of a slider reach every amount. In the game they do nothing for a stack of more than
  90, where a step of the skull is more than one item.
- The most of a mixture is what the reagents allow. In the game the recipes that it compares with
  the reagents before it finds theirs can lower it.
- The keys of the quick slots do nothing on a page, and nothing makes a sound.

`ui::CharacterPage` (`engine/ui/character_page.h`) draws the page as sprites, from a plain account
of the player (`CharacterPage::State`). It is scaled by the height of the screen over 600: the left
half stays at the left edge and the right half at the right one. `under` says what is at a place of
the screen, and `pressed` what a press there asks for: an attribute or a skill to raise, or the
cross. `Ui::shown_character` fills the account, with the numbers of `rules::CombatRules::sheet` and
the prices of `rules::Growth`, and `Ui::press_the_character_page` does what the press asks. A player
who is dead raises nothing. The page takes the place of the plain window in a game of the
Collector's Edition alone, as [the rules differ](README.md#which-parts-can-be-exchanged).

Not as in the game: the personal stats have no DEATHS and KILLS, which the engine does not count,
and the fight does not count all that the heraldries add to the numbers of the page.
