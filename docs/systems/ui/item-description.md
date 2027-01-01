# The description of an item

Both versions make a list of lines first (1.5C `004e08a0`, steam `00509d70`) and draw it in a
frame that fits it (1.5C `004e1010`, steam `004f8970`). The first line is the name.

**An item is identified** when its record in the pack has the flag 4, or when its
`identify_level` is 0. In Steam an item of `quality` 6 has to be identified as well.

## The name

Unidentified, it is `? KIND ?` in the Collector's Edition and `? KIND` in Steam. The kind is:

| Category | String |
|---|---|
| 1, a weapon | 4800 + its kind |
| 4, armour | 4850 + its kind |
| 17, jewellery | 4900 + its kind |
| Any other | 4950 + its category |

Identified, it is the name of the item. In Steam a find, which is an item of `quality` 6 that
[rolled a quality and a grade](../treasure.md#how-a-find-is-made), has words before and after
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

## The lines in the Collector's Edition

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
| | PENALTY: −n (5046), [what the item takes off its wearer](../character-growth.md#what-the-attributes-give), when above 0 | |
| With a `durability`, but not categories 7, 11 and 12 | DAMAGED: left/most (n%) (5047) with the part that is worn off | DAMAGED: ??/?? (n%) (5177) |
| In a shop | PRICE: $n (5048) | The same |

The invoke line is INVOKE (5173), `: ` and what the item does when it is used (1.5C
`004e0430`): SPECIAL (5174) for an `invoke` of 1. For one of 2 it is the name of the spell
when `use_effect` is 4, 6 or 8, and CURE POISON (5175) for `use_effect` 7 with
`use_parameter` 3. Otherwise there is no line.

### The lines of a weapon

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

### The lines of a spell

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

## The lines in Steam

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

## The frame in the Collector's Edition

Nine bitmaps of `interface/`, green where they show nothing, around an opaque black rectangle. The
same frame has an alpha of 128 around [the quest log](quests.md#the-quest-log-of-the-collectors-edition),
which sets `0077b4b4` before it draws it:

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

## The frame in Steam

Pieces of the texture 11, `interface_DL2012/DL2012_InfoFrame_GUI_V03_RM.bmp`, on the record
numbers of [Steam's table](README.md#what-the-two-versions-have) (steam `004f83e0`):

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

## What the code here does

`rules::ItemDescriptions` gives the lines of an item of either version, each with its kind: the
name by its quality, a plain line, a detail, a hint or a warning. It takes the strings with
their `%d` and `%s` in them. `ui::ItemFrame` and `ui::SteamItemFrame` draw the frames, from
lines with a style, and know nothing of items. `Ui::add_description` puts the two together, with
the frame of the version in play.

Not as in the game:

- The prices of a shop, REPAIR and IDENTIFY are left out, as there are no shops.
- The frame of the Collector's Edition stays whole 9 below the upper edge of the screen. In the
  game only its bitmaps do.
