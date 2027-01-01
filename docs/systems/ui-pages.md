# The pages of the pack, the worn gear and the character

What the two versions show of what the player character carries, what it wears and what it
is: where every piece and text goes, and what a click does. The rules behind the clicks are in
[inventory.md](inventory.md) and [character-growth.md](character-growth.md), and how a page
becomes a part of the UI is in [ui.md](ui.md). Everything here was read from the executables,
and nothing was compared with the running games.

| | Collector's Edition | Steam version |
|---|---|---|
| What is carried | [One page with twelve tabs](#the-pack), 15 icons at a time, scrolled | [Six bags](#the-bags) of 20 slots, each a window of its own |
| What is worn | [A page beside the pack](#the-worn-gear), with the player drawn in the middle | [A window](#the-equipment-window) with 14 slots, the player in the middle and the attributes |
| The character | [One page in two halves](#the-character-page): the attributes at the left, classes and skills at the right | Attributes in the equipment window, [classes and skills](#the-class-and-skill-window) in another |
| Spells | Four tabs of the pack | A window of its own |
| Putting an item on | A click | Dragging it to its slot |
| Raising an attribute | At once, with every click | Taken back with a click until the window closes |
| Dropping an item | [The quantity box](#the-quantity-box), which opens on a right click | A right click while the item is held by the pointer |
| At a time | One page, with the pack beside it | One window and any number of bags |

Behind a page of the Collector's Edition the creatures stand still in a game alone, while the
player, projectiles, spells and events go on. The loop of a page sets a number to 2 (1.5C
`004dbb40`, `00777e50`), and the routine that lets a creature act does nothing while it is, but in a
conversation (`00498852`). Nothing stops behind the windows and the bags of Steam.

A text of the Collector's Edition is at its top left corner, and "centred on 104" gives the
middle of its width. A text of Steam stands on the line that is given, as in [the lock
screen](ui.md#in-steam). Numbers in brackets after a text are those of
`D6STRING.DAT`. Positions of the Collector's Edition are in pixels of a screen of 800 × 600,
from its top left corner; W is the width of the screen, and what is given from W moves with
the right edge. Those of Steam are in [the layout](ui.md#how-large-it-is-on-the-screen).

## The description of an item

Both versions make a list of lines first (1.5C `004e08a0`, steam `00509d70`) and draw it in a
frame that fits it (1.5C `004e1010`, steam `004f8970`). The first line is the name.

**An item is identified** when its record in the pack has the flag 4, or when its
`identify_level` is 0. In Steam an item of `quality` 6 has to be identified as well.

### The name

Unidentified, it is `? KIND ?` in the Collector's Edition and `? KIND` in Steam. The kind is:

| Category | String |
|---|---|
| 1, a weapon | 4800 + its kind |
| 4, armour | 4850 + its kind |
| 17, jewellery | 4900 + its kind |
| Any other | 4950 + its category |

Identified, it is the name of the item. In Steam a find, which is an item of `quality` 6 that
[rolled a quality and a grade](treasure.md#how-a-find-is-made), has words before and after
that name (steam `004fbcc0`). With q for the rolled quality and g for the grade, none of
them for q below 2 or g of 0:

- **q = 2**: before it string 1200, or 1216 + g for armour, jewellery and shields; after it
  `+g`.
- **Before it, q of 3 to 5**: from g = 6 on, string 1200 + n, with n = g − 4 held between 1
  and 5, and 5 more for q = 4 and 10 more for q = 5. For g of 3 to 5 and q = 4 it is string
  1216. Else nothing.
- **After it, q of 3 to 5**, by the bonuses that were rolled, the first of these that holds:
  1. a bonus of the types 15 to 20 (the resistances): string 1236 + the type;
  2. two bonuses of the types 1 to 6 (the attributes), by the first two a and b in either
     order: 1241 for 1 and 2, 1242 for 1 and 3, 1243 for 1 and 4, 1244 for 1 and 5, 1245 for
     2 and 3, 1246 for 2 and 4, 1247 for 2 and 5, 1248 for 3 and 4, 1249 for 3 and 5, 1250
     for 4 and 5. Any other pair has no word, nor has one whose first is 5;
  3. a bonus of the types 8 to 11, 13 or 14, or one of 7 or 12 when there is no bonus of an
     attribute: string 1226 + the type;
  4. one bonus of an attribute: string 1226 + the type.

  Of several resistances, and of several bonuses of the third rule, the last one counts.

### The lines in the Collector's Edition

In this order. `+n` has its sign always. A line for an unidentified item is in the last
column; where that is empty the line is left out.

| Items | Line | Unidentified |
|---|---|---|
| Categories 0 and 6 | SPECIAL ITEM (5035), then the invoke line | SPECIAL ITEM |
| Weapons | [The lines of a weapon](#the-lines-of-a-weapon) | |
| Ammunition (3) | The invoke line, then DAMAGE | DAMAGE: ??? (5163) |
| Armour (4) | SKILL (5029) with the name of the skill, 1800 + `skill`, when that is above 0; the invoke line; ARMOR: +n (5031) with `armour` | SKILL; ARMOR: ??? (5166) |
| Shields (5) | The same with SHIELD: +n (5032) | SKILL; SHIELD: ??? (5167) |
| Belts (17, kind 2) | The same with ARMOR: +n (5033) | SKILL; ARMOR: ??? |
| Other jewellery | The invoke line; +ARMOR: +n (5034) with `armour_bonus` when that is not 0 | ARMOR: ??? when it is not 0 |
| Jewellery with a count above 0 | CHARGES: n (5017) | The same |
| Spells, potions, scrolls, reagents, runes, crystals (7 to 12, 21, 22) | [The lines of a spell](#the-lines-of-a-spell) | The same |
| Letters (15) | SPECIAL MESSAGE (5039), then the invoke line | SPECIAL MESSAGE |
| Lockpicks (20) | The invoke line; LEVEL: n (5036) with `level` for kind 0, else SPECIAL ITEM (5037); QUANTITY: n (5038) when the count is not 0 | The same without the invoke line |
| **Then all** | `+REGEN: n` (5152) with two decimals, in five places, when `regeneration_seconds` is above 0 | |
| | For each resistance that is not 0: its name, 9900 + its place, `: n%` | |
| | +STRIKE: +n (5040), +DAMAGE: +n% (5041), +PARRY: +n (5042), +SPEED: +n (5043), which is `attack_delay` with its sign turned, +INFLUENCE: +n (5044): each when it is not 0 | |
| | STRENGTH: n (5045), what the item asks for, when above 0 | |
| | PENALTY: −n (5046), [what the item takes off its wearer](character-growth.md#what-the-attributes-give), when above 0 | |
| With a `durability`, but not categories 7, 11 and 12 | DAMAGED: left/most (n%) (5047) with the part that is worn off | DAMAGED: ??/?? (n%) (5177) |
| In a shop | PRICE: $n (5048) | The same |

The invoke line is INVOKE (5173), `: ` and what the item does when it is used (1.5C
`004e0430`): SPECIAL (5174) for an `invoke` of 1. For one of 2 it is the name of the spell
when `use_effect` is 4, 6 or 8, and CURE POISON (5175) for `use_effect` 7 with
`use_parameter` 3. Otherwise there is no line.

#### The lines of a weapon

(1.5C `004e04e0`, steam `00509aa0`.)

1. SKILL and the name of the skill, when `skill` is above 0.
2. When `level` is above 0: LVL n (5159) and MAGIC WEAPONRY, which is string 1834 in the
   Collector's Edition and 1825 in Steam. Unidentified it is LVL ??? (5165) and the same.
3. Only when identified:
   - for kind 3, the name of the charge, 4700 + `charge_type`, and `left/most`;
   - when `flags` has 0x10000, the name of `strike_effect`: 4650 for 57, 4651 for 58, 4652
     for 50, 4653 for 85 and 4654 for 74;
   - for each of the four hit effects that is not 0, its name, 4750 + the effect, and
     `chance%`. Effect 7, poison, is `POISON Xs c%`, with X (5176), its strength s and its
     chance c;
   - the invoke line.

   A bow (kind 2) that names a `projectile_item` shows the strike effect and the hit effects
   of that item.
4. For the kinds 0 to 2, and kind 3 when `flags` has 0x20000: DAMAGE: a - b (5026), a being
   the base and the count of the dice, and b the base and the count times the sides. Steam
   adds the rolled bonus of type 12 to both, here and for ammunition.
   Unidentified, DAMAGE: ???. A bow that names a projectile shows the damage of that.
5. For every kind, when identified and `effective_against` is not 0: PRO .VS. (5030) and, with
   a space before each, the names 1600 + the bit of each bit that is set. A bow shows those of
   its projectile.
6. For the kinds of 4: RANGE: f' i" (5028) with the feet and inches of the reach, 256 units
   being a foot. Unidentified, RANGE: ??? (5164). Ranged weapons show `range`, melee weapons
   `reach`.

#### The lines of a spell

(1.5C `004dfbb0`.)

| Category | Lines |
|---|---|
| 7, a spellbook | LVL n (5159) and SPELLBOOK (5018); CHARGES: left/most |
| 12, a crystal | LVL n and CELESTIAL CRYSTAL (5019); CHARGES: left/most, both divided by `charges_per_use`; MANA: left/most (5025) |
| 21, a nether spell | LVL n and NETHER SPELL (5020); CHARGES: n, how many the stack has; the names of the reagents it is made of, 9200 + the kind, one on each line |
| 22, a rune spell | LVL n and RUNE SPELL (5023); CHARGES: n, the casts that the stones of the character pay for; for each rune of it, its name, 9250 + the kind, ` : ` and the charges that a cast takes |
| 10, a reagent | NETHER KATAL (5022); QUANTITY: n (5021) |
| 11, a rune | RUNE STONE (5024); MANA: left/most |
| 8, 9 | CHARGES: n |

An item whose spell is not found has no `LVL n`. A count of what is most that is not above 0
is left out with its slash.

### The lines in Steam

The strings have the numbers of the Collector's Edition unless another is given. The order:

1. The name.
2. By category:
   - weapons: the list above, with DAMAGED after LVL;
   - armour, shields, belts and bracers (17, kinds 2 and 4): SKILL, the invoke line, and
     DAMAGED for the first two;
   - other jewellery: the invoke line;
   - categories 0 and 6: SPECIAL ITEM, the invoke line;
   - letters: (Right-Click To Read) (5288), the invoke line;
   - ammunition: the invoke line, DAMAGE;
   - lockpicks and repair kits (20, kinds 0 and 1): the invoke line, LEVEL: n, or SPECIAL ITEM
     for another kind, and QUANTITY: n;
   - potions, scrolls and reagents: QUANTITY: n, with NETHER KATAL before it for a reagent;
   - runes: RUNE STONE;
   - spells: `LVL n` and SPELLBOOK, CELESTIAL CRYSTAL, NETHER SPELL or RUNE SPELL. In a slot
     of the bags also the two reasons why the character cannot learn it: the skill, strings
     5246 to 5249 in the order arcane, crystal, nether, rune, when it has none of it, and
     Level n Required (5251). Then for a nether spell its first reagent, `name (count)` with
     how many are carried, or the name and Required (5252). Then Mana n (5239).
3. When identified, the sums of the item and of its rolled bonuses, each when it is not 0:
   the six attributes as `name : +n`, the name filled up to 12 characters; ARMOR, with the
   rating as its condition leaves it for what has one, a shield too; SHIELD, that rating alone;
   +POWER (5254); +STRIKE; +DAMAGE in percent; +CRITICAL (5253); +PARRY; +HASTE in percent
   (5043, another word than in the Collector's Edition), `attack_delay` with the sign that it
   has; +INFLUENCE; +REGEN; the resistances as `name : n%`, 100 at the most, and only those
   that the record of the item has. +DAMAGE has nothing of the rolled bonuses.
   Unidentified armour and shields have ARMOR: ??? or SHIELD: ???.
4. (Right-Click To Learn) (5250) for a spell that can be learned, even one that is known.
5. PRICE: $n, the value of the item times the grade that it rolled, when it is above 0. While
   the pointer mends or identifies for money it is REPAIR: $n (5256) or IDENTIFY: $n (5257).

DAMAGED shows its numbers for an unidentified item too. For an `invoke` of 2 there is a line
after that of INVOKE, or in its place when there is none: Item Must Be Equipped To Invoke
(5275), for every category but 0.

A line can ask for a font. A name takes one by the rolled quality:

| Quality | 0, 2, 6 and 7 | 1 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| Font of the name | 38 | 48 | 44 | 45 | 46 |
| Its colour | White | Grey | Green | Blue | Purple |

The font 47, golden, is for the first line of a heraldry. An item without a rolled quality has
the font of its `quality`.

Every other line is in the font 34, but for these:

| Font | Colour | Lines |
|---|---|---|
| 33 | Gold | The text under a title when the pointer is over an attribute or a number; the invoke lines; DAMAGED from 10 % to 24 % |
| 36 | Green | (Right-Click …), REPAIR and IDENTIFY |
| 49 | Red | What the character lacks: the skill, the level, the reagent, a SKILL of level 0; DAMAGED from 25 % on |

### The frame in the Collector's Edition

Nine bitmaps of `interface/`, green where they show nothing, around a black rectangle of an
alpha of 128:

| Bitmap | Where, from x and y of the frame |
|---|---|
| `textULcorner` | −8, −9 |
| `texttopbar` | From 33, 0, repeated over the width less 17 |
| `textURcorner` | After the top bar |
| `textrightbar` | Under that corner, its right edges in line, repeated over the height |
| `textBRcorner` | Under the right bar, its right edges in line |
| `textleftbar` | From −1, 22, its upper rows without the last 9, repeated over the height less 6 |
| `textBLcorner` | 0, under the left bar |
| `textbotbar` | After that corner, the lower edges in line, repeated over the width |
| `titlebar` | The plate behind the first line: centred, 8 above y |

The black rectangle is from 4, 4 and 24 wider and higher than the text.

- **The width** is that of the longest line, 148 at the least, and 8 more. The longest part
  before a colon and the longest part from a colon on count as one line. **The height** is 16
  for each line but the first, one line at the least, and 2 more.
- **The place**: a negative x says where the right edge goes, and the frame then ends 32
  before it. x is 8 at the least, and the frame ends 36 before the right edge of the screen
  at the most. y goes up until 16 × (the number of lines + 2) fits above the lower edge.
- **All text is in the font slot 13**, but for ADV COST in 5. The first line is centred on 16
  and half of the width, 3 above y. Over 118 wide, its plate is as much wider: its left half
  and its right half are drawn, the second from there on.
- **The other lines** start 22 below y, 16 apart. A line with a colon has the end of what is
  before it at the same place as every other such line; one without is centred.
- **When there is a price to raise**, `advcostbar` is centred under the frame, 22 + 16 for
  each line below y: ADV COST (5104) at 8, 5 in it, and the number centred on 102.

The x of an item is −(W − 277) for the pack, so that the frame lies left of the icons; 318 for
worn gear, right of its page; and the width of the quantity box and 20 for the item in that.
The y is that of the top of the icon.

### The frame in Steam

Pieces of the texture 11, `interface_DL2012/DL2012_InfoFrame_GUI_V03_RM.bmp`, on the record
numbers of [Steam's table](ui.md#what-the-two-versions-have) (steam `004f83e0`):

- Black, at an alpha of 204, behind, but for squares of 10 at the four corners.
- The corners are the records 47 to 50, 13 × 14: from −3, −4 at the upper left, and 10 less
  than the width across at the right; the lower ones from the height less 20 down.
- The upper and the lower edge are record 51, 208 × 5, repeated and cut, 4 above the frame and
  11 above its lower edge; the left and the right one the records 52 and 54, 5 × 208, from −3
  and from 2 less than the width.
- Along the lower edge lies record 53 without the 3 pixels at its ends, repeated across 114 at
  a time, 13 above it, and in the lower corners the records 164 and 165, 67 × 66 and 68 × 66,
  from −9 and from 58 less than the width, 68 above it.
- **The width** is that of the longest line and 42. **The height** is 24 for the first line, 16
  for each other and 36 more.
- The first line stands 25 below the top, 13 across. The next is 24 below it, and the others
  16 apart. None is centred.
- A negative x or y says where the right or the lower edge goes. The frame stays 8 inside the
  layout.
- Every line has a capital at the start of each word, but for the texts of the skills, which
  stay as they are.

The description of an item in a bag ends 10 left of its slot, and that of worn gear starts 62
right of the left edge of its slot. The lower edge of both is at the top of the slot.

### What the code here does

`rules::ItemDescriptions` gives the lines of an item of either version, each with its kind: the
name by its quality, a plain line, a detail, a hint or a warning. It takes the strings with
their `%d` and `%s` in them. `ui::ItemFrame` and `ui::SteamItemFrame` draw the frames, from
lines with a style, and know nothing of items. `Ui::add_description` puts the two together, with
the frame of the version in play.

Not as in the game:

- The prices of a shop, REPAIR and IDENTIFY are left out, as there are no shops.
- The frame of the Collector's Edition stays whole 9 below the upper edge of the screen. In the
  game only its bitmaps do.

## The pages of the Collector's Edition

One routine (1.5C `004ecf40`) runs a page after the other until one closes for good. A page
runs the frame of the game in its loop, as [the lock screen](ui.md#the-screen-of-a-lock-or-a-trap)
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

### The pack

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

- is the bitmap of [the icon table](../formats/icon-table.md), 34 for a number that is not in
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

### The worn gear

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
- **The light** is that of [the portrait of Steam](ui.md#the-portrait-on-the-player-frame), 3,712
  in front of the feet and 2,976 up (1.5C `0048d480`).

### The quantity box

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
| Not identified | ID CHANCE (5168), [the chance](inventory.md#identifying) in percent | ??? | IDENTIFY (5055) |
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

### The mixture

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
only while the reagents make something. The [spells](spells.md) say what comes of it.

**The descriptions** of what is on the panels start right of them, 14 from the mixture and 20 from
the quantity box, at the top of the icon.

### The character page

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
  now, and that a class of the character [learns for less](character-growth.md), has a golden frame
  over its icon instead, the last bitmap of the table of the skills (`00657f28`). A class whose
  quest is not done does not count.
- The cross is 23 × 22 at R + 373, 25, and lit at R + 374, 26.

**The clicks**: an attribute or a skill with the glow is raised at once, for [its
price](character-growth.md), and sparks fly from it. Nothing takes that back.

**The sparks** (1.5C `0052a570`, `0052a320`, `0052a5d0`) are 48 at once and one more each 20 ms for
200 ms. Each lives for 0.6 to 1.2 s and falls ever faster. It has the two textures of
`efxgfx/twinkle.al8`, one after the other, which add their light to what is below.

**The texts under the pointer** are in [the frame of a
description](#the-frame-in-the-collectors-edition). The first line is the title, and the lines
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

## The windows of Steam

The windows and the bags are drawn over the running game (steam `00453d80`). While one of them
is open the pointer is there, and Esc closes all of them. A key or a button of the action
bar opens a window and closes it again:

| Window | Routine | Texture | Where |
|---|---|---|---|
| Equipment (C) | `00500640`, `004ff950` | 8 | 16, 152 |
| Class and skills (V) | `00501a00` | 10 | 16, 152 |
| Bags (I) | `004ff130`, `004fec20` | 4 | From the lower right |

Opening a window closes the one that is open. The bags stay. In every window the cross at the
upper right is lit while the pointer is on it, and closes it.

### The bags

The pack has 120 slots, 20 in each bag: Weapons, Armor, Jewelry, Potions & Scrolls, Keys &
Quest and Junk Bag (5195 to 5200). [Where a new item goes](inventory.md#the-slots-of-steams-pack) is
a rule of the pack. The key closes all bags when one is open, and else opens all, in the
order 0, 1, 3, 4, 5, 2.

A bag is record 6, 319 × 268. The bags stand on each other in the order in which they were
opened:

- the first one is at 951, 631, and has the gold under it: record 7, 319 × 23 from 0, 268;
- each next one is 278 further up;
- one that would be above 10 starts a new column, 329 further left, at 631 again. So a
  column has three.

From the corner of a bag:

| What | Font | Where |
|---|---|---|
| The title | 31 | Centred on 152, on the line at 19 |
| The slots, 5 in a row and 4 rows | | 23 and 55 more, 33 and 55 more, 52 × 52 |
| How many, for potions and scrolls (8, 9), `***` from 1,000 on | 43 | Ends 42 right of the left edge of the slot, on the line 14 below its top |
| GOLD (5120) and how much | 31, 34 | 28, and ends at 284, on the line at 279 |
| The cross, lit | | Record 8: 17 × 17 at 278, 8, from 5, 315 |

The slot under the pointer has record 27 of the texture 6 over it, 1 across and 1 down, as
in [the lock screen](ui.md#in-steam).

### What the pointer does

| Action | Does |
|---|---|
| Left press on an item | Picks it up: its icon goes with the pointer, and the slot shows it in grey |
| Release on another slot, or a second left press there | [Moves it there](inventory.md#the-slots-of-steams-pack) |
| Release on the same slot or beside the slots | Keeps it on the pointer until the next left press on a slot |
| Left press on the same slot, with the item on the pointer | Puts it back |
| Right press anywhere while an item is on the pointer | Drops it on the ground, the whole stack, and does nothing else |
| Right press on a spell that can be learned | Learns it: it goes to the spellbook, and New Spell %s Added To Spellbook (5245) is shown. One that cannot be learned gives a sound |
| Right press on a repair kit | The pointer mends: the next left press on a weapon, a piece of armour or a shield [mends it](inventory.md#mending). A right press ends it |
| Right press on a potion, a scroll, food, a light, or an item with an `invoke` above 0 | Uses it |
| Right press on any other item with a text | Shows the text in a window, or closes it |
| Right press on any other item | Nothing. Gear is put on by moving it |

A right press goes by the first of these rows that holds. The spells are those of the categories 7,
12, 21 and 22, and the kit is kind 1 of category 20. The line of a learned spell is there for 3.5
seconds (`0056a7b0`), and the text of an item is one of those of the quests (`005030e0`).

- **On the pointer** the icon is 52 × 52 with its upper left corner there (`004fe300`), over all
  else. A pointer that mends has record 162 of the texture 15
  (`interface_DL2012/ShopPage_DL2012_GUI_V03_RM.bmp`), 44 × 41 from 124, 707, in the same place.
- **In grey** an icon has the mean of its three colours at 0.75 of it, but for 4 pixels along its
  edges, which keep their colours (`004195d0`).
- The description of the item under the pointer is there while the pointer holds another.
- The pointer mends until the last use of the kit is gone or until a right press. A left press on
  what cannot be mended gives a sound.
- A bag that closes takes nothing off the pointer, and neither does the last one (`0044c3e0`).

### The equipment window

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

The number is that of the slot in the pack. Ammunition has slot 134, but [cannot be put
on](inventory.md#the-places-on-the-body), and nothing shows it.

[The presses](#what-the-pointer-does) on a slot are those of the bags, also the right one. The slot
under the pointer has the same record 27 over it, 1 across and 1 down, and the description of its item
has its left edge 62 right of that of the slot and its lower edge at the top of the slot.

**The player** stands in the middle of the window (steam `00504be0`, `00504a20`), which the art has
as a sheet of parchment from 88, 205 to 412, 520 with a shadow on the ground at 250, 497. The model
is drawn in what it wears and in the pose of the moment, after the window and its slots (steam
`0050b5e0`), and lies over them. The descriptions are drawn after it.

- **The camera** (steam `00504870`, `00504720`) stands 6,144 + 2,152 × t in front of the feet and
  2,336 + 640 × t to the left of the player, 160 more at the most, with t = (0.8 − height / width) /
  0.2, and 864 up. It looks level and straight back against the way the player faces, with the view
  of the whole screen and [the zoom](camera.md#the-two-releases) of 1.3.
- By that the feet are at 266, 650 of the layout on a screen of 5:4, on the shadow, and 1,800 units
  are 288 pixels high. On wider screens up to 16:9 the feet are at most 7 pixels of the layout from
  the middle of the window, and the player is about as high in it. It is not stretched as the art is.
- **The player** is turned to face the camera.
- **The light** is that of [the portrait](ui.md#the-portrait-on-the-player-frame) (steam
  `004a4800`), as far in front of the feet as the camera and 2,912 up (steam `00504720`).

The texts, from 16, 152:

| What | Font | Where |
|---|---|---|
| The name | 32 | From 106 less half of its width, on the line at 24 |
| `Lvl n - race class` (5194), of the first class | 37 | From the same place, on the line at 40 |
| The attribute i (1100 + i) | 33 | 52, on the line at 85 + 18 × i |
| Its value, with the gear | 36 | Ends at 224; while there are points, centred on 283 |
| HEALTH (5127), `now/most` | 33, 34 | 98; ends at 227, on the line at 547 |
| Mana (5239), `now/most` | 33, 34 | The same on the line at 565 |
| ARMOR (5114) and the number | 33, 34 | 270; ends at 399, on the line at 547 |
| EXP (5107) and all experience | 33, 34 | 270; ends at 399, on the line at 565 |

The window opens in one of two ways, by whether the character has points for attributes. It
keeps that way until it closes.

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

[How they are worked out](combat.md#the-numbers-in-steams-equipment-window) is among the rules of
the fight.

**With points**, record 99 is the panel, 211 × 108 at 242, 72: Bonus Points (5211) in the font 33
on the line at 85, centred on 398, and how many in the font 34 on the line at 130, centred on
396. Each attribute has an arrow down at 238, 69 + 18 × i and one up at 302, 69 + 18 × i,
30 × 25, lit by the records 113 and 114. The arrow up answers while there are points, and the arrow down while
points were put into that attribute since the window opened.

- What was put in counts with the value that is shown, and with nothing else yet.
- **Closing the window makes it final** (steam `004ff8a0`): each attribute rises by what was
  put into it, with the gear and without, and the numbers of the character are worked out
  again. There is no button for it. Whatever closes the window does this: its cross, its key, Esc,
  another window, a conversation, a shop (`0044c380`).
- Death closes nothing. The arrows answer a dead player too, and so does the closing.
- The window stays open through a change of the level, with what was put in.
- **A saved game loses what is put in**: the points are off those of the player from the press on, and
  the attributes rise only as the window closes. So do the points of who leaves the game with the
  window open.

What answers the pointer, from 16, 152: the row of an attribute, 190 × 17 at 52, 72 + 18 × i; that of
a number, 190 × 17 at 272, 72 + 18 × i; the arrow down, 27 × 17 at 242, 72 + 18 × i, and the one up at
302; the cross, 17 × 17 at 446, 22, which the record 29 lights, from 18, 612.

The texts under the pointer: an attribute has the strings from 8200 + 5 × i, also on its arrows, and a
number those from 8800 + 4 × i, until an empty one, the first as the title and the others in the font
33 (`004f8f40`, `004f8ff0`). The frame ends at 1260 to the right and at 924 below. It is over the bags,
as all of this window is.

### The class and skill window

Record 39 of the texture 10, 562 × 635, at 16, 152. In places of the layout:

| What | Font | Where |
|---|---|---|
| The name; `Lvl n - race class` | 32, 37 | From 122 less half of the width of the name, on the lines at 186 and 203 |
| The class in place i, its name (1400 + n) | 31 | Centred on 101 + 96 × i, on the line at 245 |
| Its icon, 52 × 52 | | 77 + 96 × i, 259 |
| Skill Points (5206) and how many | 37, 34 | Centred on 202 and on 270, on the lines at 398 and 397 |
| The box of that number | | Record 166: 36 × 28 at 254, 380 |
| The group g, for the first five (8150 + g) | 31 | 56, on the line at 445 + 50 × g |
| The skill n of the group g | | Record 41: 37 × 41 at 157 + 37 × n, 420 + 50 × g |
| The skill n that the class in place i gives (group 5) | | The same piece at 65 + 96 × i + 40 × n, 321 |
| The icon in it, 29 × 29 | | 4 across and 4 down in it |
| The level, also 0 | 20 | Ends 29 right of the left edge, on the line 29 below the top |
| How far the next level is | | The left part of record 42: 29 × 2, 4 across and 36 down. It is 1 pixel longer than its share, 29 at the most, and not there without any skill experience |
| HERALDRY (5011) | 31 | 56, on the line at 723 |
| The heraldries, 11 in a row, 22 at the most | | 157 + 34 × n, 680 and 43 more, 35 × 44 |

- The icon of the class n is at 612 + 54 × ((n − 1) mod 7), 320 + 54 × ((n − 1) / 7) of the
  texture; that of the icon number k of a skill at 614 + 37 × (k mod 11), 4 + 37 × (k / 11); that of
  the heraldry h at 2 + 36 × (h mod 14), 2 + 46 × (h / 14) of the texture 27
  (`HERALDRY_DL2012_GUI_V01.bmp`). A class whose quest is not done is drawn [in
  grey](#what-the-pointer-does). The icon of a skill always has its colours.
- The skills stand in the order of a table of 57 rows of 12 bytes at `00787f38`: the skill, its icon,
  room for flags, whether it needs a class, the group, −1 for none, and room for the class. The icon
  of every skill has the number of the skill. The groups are WEAPONRY, DEFENSE, MAGIC, THIEF and
  GENERAL.
- A skill is there when it needs no class, when a class of the player gives it, or when it has a
  level (`004fdf70`). One that two classes give stands under the first of them.
- **A left press on a skill** [spends a point](character-growth.md#attributes-and-skills) on it, at
  once, also on one without any level (`00453d80`). At the level of the player it takes nothing and
  shows Skill Level may not exceed Hero Level (5278) for two seconds. Without a point it does
  nothing.
- **The texts under the pointer** are in [the frame of Steam](#the-frame-in-steam), which ends at
  1260 across and 899 down whatever they are about:

| Over | Lines | Font |
|---|---|---|
| A class (`004f8e40`) | `n Class` (5286), or Quest for n Class (5283) while its quest is open | 38 |
| A heraldry h (`004f8d00`) | Its name, 2400 + h | 47 |
| | 7800 + 3 × h and the two after it, the last two only when they are not empty | 34 |
| A skill s (`00508b80`) | Its name, 1800 + s, and Skill (5262) | 38 |
| | Those of 8501 + 5 × s and the three after it that are not empty, as they are written | 33 |
| | An empty line, and LEVEL: n (5036) | 34 |
| | Progress: a/b (c%) (5261): the skill experience, and what the next level takes | 33 |
| | Next Skill Point improves to Level n (5276) when a + 100 is more than b, else Next Skill Point increases to a/b (c%) (5277), with that a | 36 |

## What the code here does

The pack, the worn gear and the page of the character of the Collector's Edition are drawn, and so are
Steam's bags, its equipment window and its window of the classes and the skills. [Plain
windows](player-movement.md#the-windows) stand in for the others.

`ui::CharacterPage` (`engine/ui/character_page.h`) draws the page as sprites, from a plain account
of the player (`CharacterPage::State`). It is scaled by the height of the screen over 600: the left
half stays at the left edge and the right half at the right one. `under` says what is at a place of
the screen, and `pressed` what a press there asks for: an attribute or a skill to raise, or the
cross. `Ui::shown_character` fills the account, with the numbers of `rules::CombatRules::sheet` and
the prices of `rules::Growth`, and `Ui::press_the_character_page` does what the press asks. A player
who is dead raises nothing. The page takes the place of the plain window in a game of the
Collector's Edition alone, as [the rules differ](ui.md#which-parts-can-be-exchanged).

Not as in the game: the personal stats have no DEATHS and KILLS, which the engine does not count, a
raise makes no sound, and the fight does not count all that the heraldries add to the numbers of the
page.

**The pack** of the Collector's Edition is four such parts, each with `under` and `add`:
`ui::PackPage`, `ui::GearPage`, `ui::QuantityBox` and `ui::MixturePanel`, in files of these names.
They share `ui::PackIcon`, an item with its wear, its charge and its frame, and `ui::AmountSlider`.
`rules::listed_in` says what a tab lists, and `Ui::use_the_pack` (`game/ui_pack.cpp`) does what a
press asks. For a lock the page lists the lockpicks alone; closed without a press, it leaves the
choice as it was. `rules::worn_on_the_page` says what is at which place of the page of the gear, and
its six numbers and the penalty are those of `rules::CombatRules`.

The player on the page of the gear, and in the equipment window of Steam, is [an image that is taken
as the portrait is](ui.md#the-portrait), in as many pixels as the hole of the page has on the
screen, or as the whole window and the 50 rows below it. `scene::figure_of` has the shot,
`scene::collectors_figure` or `scene::steam_figure`. It is drawn over black and over white, by which
`ui::cut_out` finds what shows beside it.

Not as in the game:

- The wheel scrolls the pack.
- The player on the page of the gear is a still, standing at ease, taken anew when the scene has
  dressed it in something else. The page grows with the screen, and the player with it.
- The arrows of a slider reach every amount. In the game they do nothing for a stack of more than
  90, where a step of the skull is more than one item.
- The most of a mixture is what the reagents allow. In the game the recipes that it compares with
  the reagents before it finds theirs can lower it.
- The keys of the quick slots do nothing on a page, a discarded duplicate is not named, and nothing
  makes a sound.

`ui::SteamClasses` (`engine/ui/steam_classes.h`) is the class and skill window of a game of Steam,
unless the settings ask for the plain window. `add` draws it from a plain account of the player
(`SteamClasses::State`), `describe` adds the text of what is under the pointer, and `pressed` says
what is at a place of the screen: the cross, a class, a skill or a heraldry. `Ui::shown_classes` fills
the account with what `rules::Growth` says of each skill, and `Ui::press_the_steam_classes` does what a
press asks. The text goes over the bags. Not as in the game: a raise makes no sound, a player who is
dead raises nothing, and Skill Level may not exceed Hero Level is among the lines of what the player
picked up.

`ui::SteamEquipment` (`engine/ui/steam_equipment.h`) is the equipment window of a game of Steam, unless
the settings ask for the plain window. `add` draws it from a plain account of the player
(`SteamEquipment::State`), `describe` adds the text of an attribute or a number, and `pressed` says what is
at a place of the screen. `Ui::shown_equipment` fills the account, with the six numbers of
`rules::CombatRules::fight_numbers`. Its slots are slots of the pack, so what holds for the bags holds for
them (`Ui::use_steam_slots`). The image of the player goes over the slots, and the descriptions of the
window and of the bags over that.

**The points that are put in** are a `rules::BonusPoints`, which `Play` has while the window is open. The
character keeps its points until the window closes: then the attributes rise and the points go, in one
step. `Ui::show` compares once a frame whether the window is still open, so it does not matter what closed
it. A game that is saved meanwhile has all points unspent, and a game that is loaded starts without any
put in.

Not as in the game: the player in the window is a still, standing at ease, seen on any screen as the
game has it on one of 5:4, the arrows make no sound, and a saved game does not lose the points that are
put in.

What the pages are built on is in `game/`:

- **The pointer** is a `Pointer` (`ui_pointer.h`): its place in pixels of the screen, whether the
  left button is held, and the press, the release or the steps of the wheel of one event.
  `Ui::handle` gives it to the page on top with each event of the mouse (`Ui::use_pointer`), so
  that a press and its release within one frame are both seen, each once. Between events
  `Ui::pointer_` has the place, for what is under it. When the window of the program loses the
  focus the left button is held no more, without a release, so a drag ends and moves nothing.
  A press or the wheel over a plain window is for that window alone.
- **What is open** is an `OpenWindows` (`ui_windows.h`): one window by its [role](ui.md), with
  its page, the item that the quantity box is open for, and the bags in the order in which
  they were opened. The pages of the pack are the tabs of the Collector's Edition, and those of
  the character are the two windows of Steam. The keys and Esc do what is described above. V and
  the bags are there only while Steam's own part shows the character and the pack.
- **`ui_pages.cpp`** reads the art of the pages, adds their sprites and does what a press asks.
  So far it has the page of the character, the equipment window, the window of the classes, the bags and
  [the two lock screens](ui.md#the-lock-screen), and `ui_pack.cpp` has the pack and the worn gear. The
  button INVENTORY opens the pack on the tab KEYS.
- **The bags** are what a game of Steam has for the role `Inventory`, unless the settings ask for
  the plain window. `ui::SteamBags` (`engine/ui/steam_bag.h`) draws them and says what a press is
  on, and `ui::make_grey` makes the grey icons when the art is read, as those of the classes.
- **What the pointer holds** is a `HeldItem` (`ui_held_item.h`), an item or a kit by its slot. It
  says which move, drop, mending or use an event of the mouse asks for, and `Ui::perform` has the
  player do it. It lets go of an item that is no longer in its slot. `Ui::add_held_item` draws it
  after all pages.
- **What is worn** shows in no bag, but in the equipment window alone. Who asks for the plain window
  of the character needs that of the pack too, to put gear on.

Not as in the game:

- A page takes the wheel, which moves the camera there.
- The creatures go on behind a page of the Collector's Edition.
- The plain window of the pack lists every item for a lock and keeps the choice when it closes.
- The bags do not choose a lockpick. So in a game of Steam the button INVENTORY of the plain lock
  screen and of that of the Collector's Edition helps only beside the plain window of the pack.
- The pointer lets go of what it holds when neither a bag nor the equipment window is open and when the
  window of the program loses the focus. The item stays in its slot.
- The text of an item is in a plain window, which closes with the bags. The line of a learned spell
  is among those of what the player picked up.
- A press that the game answers with a sound alone gives none.

## Open points

- Whether a player of Steam can walk while a window is open.
