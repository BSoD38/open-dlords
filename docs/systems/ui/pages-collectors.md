# The pages of the Collector's Edition

One routine runs one page after another until a page closes for good (1.5C `004ecf40`). In its loop a page runs the
frame of the game, as [the lock screen](lock-screen.md) does.

| Page | Routine | Opens with |
|---|---|---|
| The worn gear and the pack, on the tab EQUIP | `004e3480` | The key of the equipment; the tab EQUIP of another page |
| The pack alone, on any other tab | `004dd550` | A click on that tab; the button INVENTORY of a lock |
| The character | `004ec760` | The key of the character |

On the gear page, the key of the character goes to the character page. On the character page, the key of the equipment
goes to the gear page. The key of the page itself, Esc and the cross close the page, and so does the key of the
equipment on any tab of the pack.

From a lock the pack opens on the tab KEYS and lists only the items of category 20 that were not put away. Its tabs do
not answer then, and the key of the character only closes the pack. When the pack closes without a click on an item, the
lockpick that was chosen before is put back.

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
| `invscrollskull` | 11 × 14 | The skull of the scroll bar |
| `hsliderleft`, `hsliderright` | 13 × 22 | The arrows of the slider of a quantity |
| `hsliderskull` | 10 × 10 | The skull of that slider |
| `nethermixbutton` | 66 × 23 | A button of the box or of the mixture |
| `redxglow` | 20 × 20 | The cross while the pointer is on it, except on the character page |
| `REDXCLASS` | 20 × 20 | The same on the character page |
| `stat_add` | | An attribute that can be raised |

## The pack

L is W − 355, the left edge of the page (1.5C `004e21f0`, `004e2070`).

| What | Font slot | Where |
|---|---|---|
| The page | | L, 32 |
| GOLD (5120) | 5 | L + 135, 458 |
| The amount of gold | 13 | Ends at L + 280, 458 |
| The title of the tab, 7250 + its number | 13 | Centred on L + 208, 65 |
| The tabs | | L + 9, 95 and 27 more for each |
| The caption of a tab, 7200 + its number | 13 | Centred on its button, 6 below its top |
| The icons, three in a row and five rows | | L + 104 and 71 more, 90 and 71 more |
| The arrows of the scroll bar, for 200 ms after a click | | L + 318, 87 and 431 |
| The skull | | L + 323, 103 + s, with s from 0 to 311 |
| The lit cross, while the pointer is on it | | L + 317, 49 |

These areas answer a click. w and h are the width and height of the arrows:

| What | Rectangle |
|---|---|
| The cross | 26 × 22 at L + 315, 48 |
| Up | w × (h + s) at L + 318, 87 |
| The skull, which is dragged | 14 × 15 at L + 321, 102 + s |
| Down | w × (h + 313 − s) at L + 318, 118 + s |
| A tab, an icon | Its bitmap |

A click on the scroll bar moves the list by a row. The wheel and the keys do not scroll: the wheel moves the camera
behind the page. With n items, when n is above 15, there are r = (n − 16) / 3 + 1 more rows than fit, and the skull
stands at the current row times 311 / r.

**The tabs.** An item that was put away (flag 0x100 of its record) is only in tabs 3 and 4:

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

**The order** of the items is by category: 0, 1, 2, 3, 4, 5, 17, 8, 9, 7, 12, 21, 10, 22, 11, 15, 6, 20, 16, 13, 14, 19,
18 (1.5C `004dbcd0`). Within a category the order is by kind:

| Category | Order of the kinds |
|---|---|
| Weapons | 3, 0, 2, 1 |
| Armour | 5, 0, 7, 9, 8, 1, 2, 3, 4, 10, 11, 6 |
| Jewellery | 2, 0, 1 |
| Ammunition | 4, 5, 3, 2, 1, 0 |

**An icon**

- is the bitmap of [the icon table](../../formats/tables/icon-table.md), at its own size, with icon 34 for a number that
  is not in the table;
- for armour, belts and shields, has the wear drawn over it (1.5C `004e1f40`): red 240 at an alpha of 64, 4 inside the
  icon at the left, the right and the bottom. The height of the red area is the worn-off part of the icon's height less
  8;
- for a crystal or a rune, shows its charge by two bitmaps (1.5C `004dc3d0`). With c charges left of at most m, the rows
  from 47 − 28 × c / m on, or 55 − 37 × c / m for a rune, come from the item's own icon. The rows above come from the
  next icon number, which is the empty item. At least one row is shown while anything is left. The numbers are cut to
  whole ones;
- for an item that is worn, has the golden frame of icon 35 over everything (1.5C `004e1fa0`). On the gear page the
  frame is only on a slot that shows this icon, not on a slot that shows the item's `worn_icon`.

**What a click does**

| Click | On the page of the gear | On another tab |
|---|---|---|
| Left, on an item | Puts it on, or takes it off | Closes the page and uses or casts the item. In the tab JUNK it takes the item out of the junk. In the tab NETHER it puts a reagent into the mixture, eight at the most. From a lock, the item is the chosen lockpick |
| Right, on an item | Opens [the quantity box](#the-quantity-box). A worn item, and an item with a flag of 0x40001, only gives a sound | The same |
| The pointer over it | The description of the item | The same |

While the quantity box is open, the worn gear and the player are not drawn, and only the box answers a click. The tabs,
the scroll bar and the cross of the pack do not answer. Esc and the key of the equipment do nothing either. The key of
the character still goes to the character page.

## The worn gear

The page is at 10, 59 (1.5C `004e1950`). The places in the table are measured from there:

| At | Across 21 | 54 | 119 | 215 | 248 |
|---|---|---|---|---|---|
| 33 | Trinket | Trinket | Helmet | Ring | Ring |
| 66 | Belt | | | Ring | Ring |
| 104 | Shoulders | | | Gloves | |
| 175 | Armour | | | Shield | |
| 246 | Trousers | | | Main weapon | |
| 317 | Boots | | | Second or ranged weapon | |

- Which place an item takes (1.5C `004e1600`):

  | Item | Kinds | Places |
  |---|---|---|
  | Armour | 0, 1, 3, 4, 5, 7 | The armour, the trousers, the gloves, the boots, the helmet and the shoulders |
  | Jewellery | 0, 1, 2 | The trinkets, the rings and the belt |

  The main weapon is a weapon of kind 0, or of kind 3 with the flag 0x20000. The other weapons are in the last place.
- The trinkets, the rings and the belt show the `worn_icon`, when it is not 0.
- A click takes the item off. The description of the item is at 318, level with the top of its place.

| Text | Label, font slot 5 | Value, ending at | Font slot of the value |
|---|---|---|---|
| ARMOR (5114) | 38, 474 | 138 | 13 |
| PARRY (5115) | 38, 496 | 138 | 10 |
| INFLUENCE (5116) | 38, 518 | 138 | 13 |
| STRIKE (5117) | 177, 474 | 277 | 10 |
| DAMAGE (5118), with its sign | 177, 496 | 277 | 13 |
| SPEED (5119), with its sign | 177, 518 | 277 | 10 |

The numbers are the ones used in a fight, with everything that is worn, and ARMOR is the armour that a hit meets. The
speed is 100 × 724 / the attack interval − 100, cut to a whole number, plus what the heraldries add. 724 is the attack
interval at an Agility of 12. The attack interval includes the delays of the gear and 25 ms for each point that the
wearer falls short, and is 200 at the least. When the gear asks for more than its wearer has, PENALTY −n (5049) is
centred on 160, 178, in font slot 10.

**The player** shows through the hole in the middle of the page (1.5C `004e32a0`). A black rectangle of 113 × 266 at
104, 173 at an alpha of 144 darkens the world there, and the model of the player in its current pose is drawn over the
rectangle. The page, its icons and its texts are over both, PENALTY too: the bitmaps go to a surface of their own, which
is copied over the scene when the frame is shown (1.5C `0048bca0`, `0040f840`).

- **The camera** (1.5C `004e2fc0`) stands 3,712 in front of the player's feet, 1,728 to the left of the player and 928
  up. It looks level and straight back against the way the player faces, with the view of the whole screen: a focal
  length of 500 pixels on a screen 800 wide. So the feet are at 167, 425. For other screen sizes the camera has other
  distances (1.5C `004e30e0`), so that the player keeps its size in pixels, as the page does.
- **The player** is turned to face the camera and 24 units past it.
- **The light** is that of [the portrait of Steam](player-frame.md#the-portrait-on-the-player-frame), 3,712
  in front of the feet and 2,976 up (1.5C `0048d480`).

## The quantity box

The quantity box is drawn at 10, 174 in place of the worn gear (1.5C `004e47b0`).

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
| Worn off, and the character has the skill Repair | REPAIR (5169), how much of the item would be whole again, in percent | $n | REPAIR (5056) |
| Any other | QUANTITY (5137), as many as the slider says | $n | CANCEL (5052) |

- The amount is p × most / 90 + 1, and never above the most.
  - For an item that is no stack, a crystal, a rune and a rune spell, the most is 1.
  - For spellbooks, the most is the number of books that have their charge.
  - The price is the price of that amount, except for crystals and runes, where it is always the price of all.
  - The arrows change the amount by 1 and are shown for 200 ms.
- The left arrow answers from 103 to 103 + its width + p, and the right arrow from 128 + p to its right end. The cross
  is 20 × 20 at 279, 191.
- Every button closes the box. The cross also closes it, and does nothing else.
- A shop uses the same box, with other captions.

## The mixture

The mixture panel is shown on the tab NETHER while no quantity box is open: `alchemist2` at 10, 174 (1.5C `004dcc30`).

| What | Font slot | Where |
|---|---|---|
| The name of what the reagents make, or the string 5014 | 13 | Centred on 169, 207 |
| The reagents that were clicked, four in a row | | 29 and 71 more, 232 and 71 more |
| What they make | | 29, 389 |
| QUANTITY (5105), and how many, 0 while they make nothing | 5, 13 | 111, 394; ends at 223 |
| The slider of the quantity box | | 161 lower than in that box |
| The button CLEAR (5015) | 5 | 242, 389; centred on 275, 395 |
| The button MIX (5016) | 5 | 242, 422; centred on 275, 428 |

A click on a reagent takes it out of the mixture. CLEAR takes out all of them. MIX also takes out all of them, and only
answers while the reagents make something. The page about [spells](../spells.md) says what comes of it.

**The descriptions** of the items on the panels start to the right of the panel, 14 from the mixture and 20 from the
quantity box, at the top of the icon.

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

- The glow is `intf_efx/att_efxa%02d`, 8 bitmaps of 66 ms each. Each row is three bitmaps ahead of the row above.
- The six numbers are LIFE, STRIKE, DAMAGE, SPEED, PARRY and INFLUENCE. The two values of LIFE are the hit points and
  the maximum. The two values of each other number are the number without the gear and with it. What the gear adds to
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
| The level of the skill, when above 0 | 13 | Ends 8 before the right edge of the icon, 18 above its lower edge |
| The glow of a skill that can be raised | | 2 left of the icon and 2 above it |

- The icons of the classes are in `ClassIcons/`, of the skills in `skills/` and of the heraldries in `heraldry/`, all in
  `interface/`. Their names are tables of the program at `00607634`, `006076c0` and `00607c48`. A class whose quest is
  not done, and a skill of level 0, has the bitmap with `_bw` after its name.
- The skills stand in the order of a table of 45 rows of 10 bytes at `00659140`. A row holds the skill, its icon, room
  for flags, whether the skill needs a class, and the group, −1 for none. A skill that needs a class is only shown when
  a class of the character gives it or the character has a level in it.
- The groups are WEAPONRY, DEFENSE, GENERAL, MAGIC, THIEF and DIABOLIC.
- The glow is `intf_efx/skill_efxa%02d`, 11 bitmaps of 66 ms each. Each skill is six bitmaps ahead of the one before it
  in the table, where the skills that are not shown count too.
- A skill that a class of the character [learns for less](../character-growth.md), but that cannot be raised now, has a
  golden frame over its icon instead, the last bitmap of the table of the skills (`00657f28`). A class whose quest is not
  done does not count.
- The cross is 23 × 22 at R + 373, 25, and lit at R + 374, 26.

**The clicks**: a click on an attribute or a skill with the glow raises it at once, for
[its price](../character-growth.md), and sparks fly from it. This cannot be taken back.

**The sparks** are 48 at once and then one more every 20 ms for 200 ms (1.5C `0052a570`, `0052a320`, `0052a5d0`). Each
spark lives for 0.6 to 1.2 s and falls faster and faster. It has the two textures of `efxgfx/twinkle.al8`, one after the
other, which add their light to what is below.

**The texts under the pointer** are in
[the frame of a description](item-description.md#the-frame-in-the-collectors-edition). The first line is the title, and
the lines go on until an empty string:

| Over | Strings from | Where |
|---|---|---|
| An attribute i | 8200 + 4 × i, and the price | 201, at the height of the row |
| A class c | 8300 + the entry c of a table at `006593d0` | R + 26, 490 |
| A skill s | 8500 + the entry s of a table at `00659304`, none for −1, and the price when it can be raised or has a level | The same |
| A heraldry h | 2400 + h, then those of 7800 + 3 × h and the two after it that are not empty | 201, at the height of its icon |
| The upper left corner, 176 × 60 | PERSONAL STATS (5154), then below | 12, 202 |

The personal stats cover the attributes (1.5C `004e14d0`). They are:

- a line for each resistance, `name: a% (b%)` with the names from 9900, where a is the value with the gear and b
  without,
- then an empty line,
- then DEATHS (5155) and KILLS (5156).

## What this engine does

**The pack** of the Collector's Edition is made of four parts, each with `under` and `add`: `ui::PackPage`,
`ui::GearPage`, `ui::QuantityBox` and `ui::MixturePanel`, in files of these names. They share `ui::PackIcon`, which is
an item with its wear, its charge and its frame, and `ui::AmountSlider`. `rules::listed_in` says what a tab lists, and
`Ui::use_the_pack` (`game/ui_pack.cpp`) does what a press asks. For a lock the page lists only the lockpicks, and
closing it without a press on one leaves none chosen. `rules::worn_on_the_page` says which item is at which place of
the gear page. The six numbers and the penalty of that page are those of `rules::CombatRules`.

Not as in the game:

- The wheel scrolls the pack.
- The player on the gear page is a still image, standing at ease. It is taken again when the scene has dressed the
  player in something else. The page grows with the screen, and the player with it.
- The arrows of a slider can reach every amount. In the game they do nothing for a stack of more than 90, where one step
  of the skull is more than one item.
- The largest quantity of a mixture is what the reagents allow. In the game, the recipes that it compares with the
  reagents before it finds the matching one can lower that quantity.

`ui::CharacterPage` (`engine/ui/character_page.h`) draws the character page as sprites, from a plain account of the
player (`CharacterPage::State`). The page is scaled by the height of the screen over 600: the left half stays at the
left edge and the right half at the right edge. `under` says what is at a place of the screen, and `pressed` what a
press there asks for: an attribute or a skill to raise, or the cross. `Ui::shown_character` fills the account, with the
numbers of `rules::CombatRules::sheet` and the prices of `rules::Growth`, and `Ui::press_the_character_page` does what
the press asks. A player who is dead cannot raise anything. The page takes the place of the plain window in a game of
the Collector's Edition only, because [the rules differ](README.md#which-parts-can-be-exchanged).

Not as in the game: the personal stats have no DEATHS and KILLS, because the engine does not count them, and the fight
does not count everything that the heraldries add to the numbers of the page.
