# Item table

Items are not stored in a data file. Each executable contains one very long routine that fills the item table at
start-up, one field at a time. It then replaces the names with those from `iname.dat` (or its language variant).
Scripts, treasure records, treasure lists and monster gear all refer to items by their number in this table.


`D6ITEM.DAT` looks like the item table but nothing reads it; see
[data-tables.md](data-tables.md#files-nothing-reads).

| | Collector's Edition (1.5C) | Steam |
|---|---|---|
| Builder routine | `004ed7e0` | `0050d6e0` |
| Table in memory, record 0 | `030e0980` | `03311080` |
| Record size | 204 | 236 |
| Last item number | 948 | 955 |
| Items that exist | 938 | 946 |
| Items without a model in the world | 93 | 81 |
| Name loader | `00437f80` | `00444690` |

The builder is straight-line code, about 20,000 instructions in the Collector's Edition. It stores constants into the
table and calls seven small helpers that fill groups of fields. It returns the last item number. Record 0 is unused.

## Getting the table

The running engine never opens the executable. Instead, an import step reads it once. The step extracts the table,
decodes the records of the version it finds, and writes them to `items.odl`. This file is in the engine's own format,
which is the same for both versions, and everything else reads it. The import is repeated only when the executable or
the file format changes.

```sh
dltool import <game-dir> <out-dir>              # writes items.odl and the other imported files
dltool items <out-dir>/items.odl [iname.dat]    # lists the items
dltool item <out-dir>/items.odl <number>        # prints every field of one item
dltool rawitems <game-dir> <out-file>           # the records as the executable lays them out
```

| Module | Role |
|---|---|
| `engine/importer` (`odl::importer`) | Reads the executable: `import_game`, `import_needed`, and, called by them, `extract_item_table` and `decode_item_record` |
| `engine/data` (`odl::data`) | Reads the imported file: `ItemTable`, `ItemRecord` |

### The imported file

`items.odl` is little-endian: a 32-byte header, then one 176-byte record per item, for items 1 to count.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLI` |
| 0x04 | u32 | Format version, 2. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |
| 0x18 | u32 | Record size, 176 |
| 0x1C | u32 | Item count |

The engine uses the size and hash to tell whether the file still matches the install. The file is original data: it
belongs in the user's data folder and never in the repository.

A record holds every field of the [record in the executable](#record-layout-in-the-executable) that any item sets,
except the name. The last column of the table below is the offset of the field in the executable's record, where its
meaning is described. An import of the Collector's Edition sets the fields that only Steam has to zero. Numbers that
name a skill, a spell or a string belong to the install that the file was imported from.

| Offset | Type | `ItemRecord` field | From |
|---|---|---|---|
| 0x00 | u16 | `category` | 0x20 |
| 0x02 | u16 | `kind` | 0x22 |
| 0x04 | u32 | `flags` | 0x4A |
| 0x08 | u32 | `attack_flags` | 0x86 |
| 0x0C | u32 | `value` | 0x3C |
| 0x10 | float | `weight` | 0x30 |
| 0x14 | u32 | `quantity` | 0x62 |
| 0x18 | u32 | `charges_per_use` | 0x66 |
| 0x1C | float | `recharge_seconds` | 0xC0 |
| 0x20 | u16 | `durability` | 0x3A |
| 0x22 | u16 | `identify_level` | 0x44 |
| 0x24 | u16 | `stance` | 0x24 |
| 0x26 | u16 | `small_icon` | 0x26 |
| 0x28 | u16 | `icon` | 0x28 |
| 0x2A | u16 | `worn_icon` | 0x2A |
| 0x2C | u16 | `world_model` | 0x2C |
| 0x2E | u16 | `body_variant` | 0x2E |
| 0x30 | u16 | `sound_class` | 0x60 |
| 0x32 | u16 | `blade_shape` | 0xA2 |
| 0x34 | u32 | `pickup_text` | 0x40 |
| 0x38 | u16 | `pickup_trigger` | 0xC4 |
| 0x3A | u16 | `skill` | 0x48 |
| 0x3C | u16 | `required_skill_level` | 0x6C |
| 0x3E | u16 | `required_strength` | 0x6E |
| 0x40 | u16 | `level` | 0xA4 |
| 0x42 | u16 | `invoke` | 0x46 |
| 0x44 | u32 | `use_effect` | 0x34 |
| 0x48 | u16 | `use_parameter` | 0x38 |
| 0x4A | u32 | `use_time_ms` | 0x5A |
| 0x4E | u32 | `cooldown_ms` | Steam 0x5E |
| 0x52 | u16 | `mana_cost` | Steam 0xE6 |
| 0x54 | u32 | `reach` | 0x4E |
| 0x58 | u32 | `medium_range` | 0x52 |
| 0x5C | u32 | `range` | 0x56 |
| 0x60 | 3 × u32 | `damage`: count, sides, base | 0x7A |
| 0x6C | 4 × {u16, u16, u16} | `hit_effects`: effect, chance, strength | 0x8A |
| 0x84 | u16 | `strike_effect` | 0x5C |
| 0x86 | u16 | `charge_type` | 0x5E |
| 0x88 | u16 | `ammunition_kind` | 0x72 |
| 0x8A | u16 | `projectile_item` | 0x74 |
| 0x8C | u16 | `accuracy` | 0x76 |
| 0x8E | u16 | `effective_against` | 0xC6 |
| 0x90 | i16 | `armour` | 0x6A |
| 0x92 | i16 | `armour_bonus` | 0xA6 |
| 0x94 | i16 | `strike_bonus` | 0xA8 |
| 0x96 | i16 | `parry_bonus` | 0xAA |
| 0x98 | i16 | `damage_bonus_percent` | 0xAC |
| 0x9A | i16 | `attack_delay` | 0xAE |
| 0x9C | i16 | `influence_bonus` | 0xB0 |
| 0x9E | i16 | `critical_bonus` | Steam 0xE8 |
| 0xA0 | i16 | `power_bonus` | Steam 0xEA |
| 0xA2 | 6 × u8 | `resistances` | 0xB2 |
| 0xA8 | float | `regeneration_seconds` | 0xB8 |
| 0xAC | u16 | `quality` | Steam 0xCE |
| 0xAE | u16 | `min_rolled_quality` | Steam 0xD0 |

### How the extraction works

`odl::importer::extract_item_table` finds the builder and runs it in a small x86 interpreter. Nothing in it depends on
the addresses of one build.

1. 1. **Load.** `PeImage` maps the sections of the executable to their addresses. A part of a section that the file does
   not back reads as zero. The table lives in such a part.
2. **Find.** The builder consists of thousands of `MOV word ptr [address], constant` instructions, a form that hardly
   any other code uses. In the Collector's Edition executable 2,658 of the 2,695 such instructions are in the builder.
   The middle one is therefore inside the builder, and the builder's entry is a `CALL` target below it. The targets come
   from a scan of raw bytes, so some are not real. The extraction tries them from the nearest one down until one passes
   the check. Both known executables have one false target above the real entry.
3. **Run.** `X86Machine` interprets the routine until it returns. It implements only what these routines use: moves,
   basic arithmetic and shifts, conditional jumps, calls, the string instructions and a few floating-point ones. Any
   other instruction ends the attempt with an error that names it.
4. **Check.** The builder clears each record before filling it, and returns the last item number. The size of each clear
   is the record size. The cleared records must run from item 1 to exactly the returned number. A candidate that fails
   is discarded.

For both versions the extracted records are identical, byte for byte, to those that Ghidra's emulator produces.
Developers can still run that cross-check:

```sh
tools/ghidra/ghidra.sh collectors Emulate 004ed7e0 030e0980 193596 local/tables/collectors_items.bin
tools/ghidra/ghidra.sh steam      Emulate 0050d6e0 03311080 225616 local/tables/steam_items.bin
```

The lengths are `(last item number + 1) × record size`. Ghidra's dump includes the unused record 0, which
`dltool rawitems` leaves out. Extracted tables are original data and stay in `local/`.

### Limits

- **Built-in names.** Two helpers name about a hundred spell items after their spell. They use a lookup table that a
  different start-up routine prepares. The extraction does not run that routine, so those items come out without a name.
  This has no effect on the game or the engine, because every name is replaced from `iname.dat`. Take names from there
  and never from the table.
- **Other builds.** Only the two executables above were tested. Another build works if its builder has the same shape.
  If it does not, extraction fails with an error instead of returning a wrong table.

## Record layout in the executable

Offsets are for the Collector's Edition record. The Steam record is the same up to 0x5A. At 0x5A the u16 becomes a u32,
and a new u32 follows it at 0x5E. Every offset above 0x5A is therefore 6 higher in the Steam record. The Steam record
also has more fields at the end.

Field boundaries and widths come from the store instructions of both builders. A meaning marked *code* was read from the
Collector's Edition routines that use the field: the tooltip, equipment totals, combat, item use, shop and inventory
routines. The tooltip is the best source, because it prints most fields next to a label.

| Offset | Type | Meaning | Basis |
|---|---|---|---|
| 0x00 | char[32] | Name, replaced from `iname.dat`. Not reliable as extracted; see [Limits](#limits) | code |
| 0x20 | u16 | [Category](#categories) | code |
| 0x22 | u16 | [Kind](#kinds) within the category | code |
| 0x24 | u16 | Stance: the animation set a character uses with this weapon in hand. On a helm, how much of the hair stays, 0 to 5: the game picks the [hair of a body type](attachment-table.md#rules-for-each-body-type) by it | code |
| 0x26 | u16 | Small icon, used in the quick slots. 0 to 153 | code |
| 0x28 | u16 | Inventory icon. 0 to 670: a number of the [icon table](icon-table.md) | code |
| 0x2A | u16 | Icon shown instead while the item is worn, when not 0. A number of the icon table too | code |
| 0x2C | u16 | Model of the item as an object in the world, a number of the [item-model table](item-model-table.md). An item with 0 cannot be dropped, and shops skip it. It is 0 for the natural attacks of creatures, and for some spells and crystals | code |
| 0x2E | u16 | Which variant of the body part the character shows while wearing this armour or belt: a kind of armour of the [body-texture table](body-texture-table.md), or for hair a variant of the head | code |
| 0x30 | float | Weight of one unit. The game adds the weights up, but every item of both versions has 0 | code |
| 0x34 | u32 | [Use effect](#use-effects): what using the item does | code |
| 0x38 | u16 | Parameter of that effect: the spell number, the amount to restore, or what to cure | code |
| 0x3A | u16 | Durability: the condition of a new item. The tooltip prints current / this | code |
| 0x3C | u32 | Value in gold. For a gold pile, the smallest amount | code |
| 0x40 | u32 | Number of the text shown when the item is picked up. Set on letters | code |
| 0x44 | u16 | Identify skill level needed to identify the item. 0 means it never needs identifying | code |
| 0x46 | u16 | Invoke: 0 none, 1 special, 2 the item can be invoked for the effect at 0x34 | code |
| 0x48 | u16 | Skill the item uses or needs | code |
| 0x4A | u32 | [Flags](#flags) | code |
| 0x4E | u32 | Reach of a melee weapon. First of three distances that the tooltip reads as an array | code |
| 0x52 | u32 | The middle distance. It is set on the eleven thrown weapons, between their reach and their range. No instruction reads it | values |
| 0x56 | u32 | Range of every other kind of weapon, and of ammunition | code |
| 0x5A | u16 | Time that using, casting or firing takes, in milliseconds. 200 is assumed for a weapon that needs no ammunition | code |
| 0x5C | u16 | Strike effect of a weapon with flag 0x10000: 50 rune, 57 magic, 58 fire, 74 ice, 85 nether | code |
| 0x5E | u16 | Charge type of a magic weapon | code |
| 0x60 | u16 | Sound class: picks the swing and impact sounds | code |
| 0x62 | u32 | Quantity of a new item: stack size, arrows, charges. A magic weapon never holds more charges than this. For a gold pile, the largest amount | code |
| 0x66 | u32 | Charges one use takes. Set on crystals, whose tooltip shows charges divided by this | code |
| 0x6A | i16 | Armour rating of armour and belts, shield rating of shields | code |
| 0x6C | u16 | Level of the skill at 0x48 that the item requires | code |
| 0x6E | u16 | Strength the item requires | code |
| 0x72 | u16 | Ammunition kind the weapon uses up: 0 none, 1 arrows, 4 magic charges | code |
| 0x74 | u16 | Item number of the arrow a bow fires. The bow's tooltip shows that arrow's damage and effects | code |
| 0x76 | u16 | Accuracy, 0 to 8, on weapons and ammunition. It is counted twice in the attacker's total of the [hit roll](../../systems/combat/README.md#the-chance-to-hit), in melee and for missiles | code |
| 0x7A | 3 × u32 | Damage as a roll: count, sides, base. Rolled by the routine that rolls [treasure](../../systems/treasure.md) | code |
| 0x86 | u32 | [Attack flags](#attack-flags) | code |
| 0x8A | 4 × {u16, u16, u16} | Effects on a hit: effect, chance in percent, strength | code |
| 0xA2 | u16 | Blade shape, 1 to 4: picks the part of the weapon that hits and leaves a trail | code |
| 0xA4 | u16 | Level. On a weapon, the Magic Weaponry level that its strike effect needs. On a lockpick, its level: each level is worth 25 points when picking a lock | code |
| 0xA6 | i16 | Armour bonus | code |
| 0xA8 | i16 | Strike bonus | code |
| 0xAA | i16 | Parry bonus | code |
| 0xAC | i16 | Damage bonus in percent | code |
| 0xAE | i16 | Added to the wielder's attack delay. The tooltip shows it negated, as a speed bonus | code |
| 0xB0 | i16 | Influence bonus | code |
| 0xB2 | 6 × u8 | Resistances in percent: magic, fire, petrify, poison, ice, gas. A character's total stops at 100. Shields do not count | code |
| 0xB8 | float | Regeneration: seconds in which the wearer regains one point of health, on top of natural healing. See [below](#regeneration) | code |
| 0xC0 | float | Seconds in which an equipped magic weapon regains one charge. Spell items, crystals and runes carry a number here too | code |
| 0xC4 | u16 | Trigger on pick-up: bit 0x8000 set, and a number in the low byte that the pick-up routine branches on | code |
| 0xC6 | u16 | Creature types the weapon is strong against, one bit per type | code |

The bytes not listed are zero in every item of both versions.

### Requirements

In the Collector's Edition a character can use an item even if they do not meet its requirements, but they get a
penalty. The penalty is the shortfall in Strength (0x6E) and in skill level (0x6C), plus 5 or 10 when a skill that the
item's skill builds on is missing. The game takes the penalty off strike and parry, and adds 25 times the penalty to the
attack delay. In Steam nothing reads the requirements.

### Use effects

| 0x34 | Effect | Read from |
|---|---|---|
| 1 | Restores health by the parameter | code |
| 4 | Casts the attack spell whose number is the parameter. Steam uses 4 for every spell | code |
| 5 | Enchants the melee weapon in hand | code |
| 6 | Casts another spell | code |
| 7 | Cures the condition the parameter names | code |
| 8 | Revives the character. Needs a charge | code |
| 9 | Collector's Edition: uses one charge and refills every other crystal the character carries. Steam: restores all mana | code |
| 10 | Steam only: restores mana by the parameter | code |

Steam has no item with 5, 6 or 8.

### Regeneration

In the Collector's Edition, items shorten the time in which a player
[heals by itself](../../systems/statuses.md#healing-by-itself). An interval of *a* seconds combined with an interval of
*b* seconds gives *a* × *b* / (*a* + *b*). The game first combines the intervals of the worn items in this way, and then
combines the result with the natural interval. The combined interval of the items is never less than 50 ms. Steam uses
the number as a factor instead.

### Fields only the Steam record has

| Steam offset | Type | Meaning | Basis |
|---|---|---|---|
| 0x5A | u32 | The use time above, widened | code |
| 0x5E | u32 | Cooldown in milliseconds | code |
| 0xCE | u16 | Quality, 1 to 5, which also colours the name. 6 means the quality is rolled when an item is created | code |
| 0xD0 | u16 | Quality an item gets when that roll comes out lowest | code |
| 0xD2–0xE5 | | Copied into every new item, and zero in the whole table | code |
| 0xE6 | u16 | Mana cost | code |
| 0xE8 | i16 | Critical bonus | code |
| 0xEA | i16 | Power bonus | code |

## Flags

These are the bits of the u32 at 0x4A. The list of bits comes from every instruction of both executables that tests the
field.

| Bit | Meaning |
|---|---|
| 0x1 | Quest item: cannot be dropped or sold, and a full shop still makes room for it |
| 0x2 | Identified from the moment it is obtained |
| 0x10 | Stackable: one inventory slot holds a quantity. The windows count an item without this bit as one, whatever its count says (`004dd550`, `004e3480`, `004e55c0`) |
| 0x20 | Light weapon that may be held in the off hand. It is set on 30 weapons in both versions, but only Steam tests it |
| 0x40 | Two-handed |
| 0x200 | Has a model that is shown on the character |
| 0x400 | A new item starts with quantity 1 instead of 0x62. No item uses it |
| 0x800 | Left out of shop and loot lists |
| 0x1000 | Set on 14 letters and unique items. Nothing tests it |
| 0x2000 | Set on two or three unique items. Nothing tests it |
| 0x10000 | Has the strike effect at 0x5C |
| 0x20000 | A magic weapon that also works as a melee weapon |
| 0x40000 | Bound to its owner: cannot be dropped, and is not dropped when the owner dies. Set on hair and other body parts |
| 0x80000 | Head piece attached in the hair's place rather than as a helmet. Set on 187 of the 195 hair items and on two helms |
| 0x100000 | Picking it up plays an effect and a sound instead of taking it. Set on one item |
| 0x200000 | Exempt from the [duplicate check](#item-instances). Set on keys and quest stones of which several are needed |
| 0x400000 | Never wears out |
| 0x800000 | A shield that sends missiles and spells back when its bearer blocks while facing them. Set on one shield |
| 0x1000000 | Cannot be picked up. Set on arrows and other projectiles |
| 0x2000000 | For female characters only; the inventory of anyone else does not list it |
| 0x4000000 | A shop never runs out of this item, and does not stock a second copy when one is sold to it |

### Attack flags

Bits of the u32 at 0x86.

| Bit | Meaning |
|---|---|
| 0x4 | A bite or a sting. The routine that starts an attack (`1.5C` `0042cbb0`) uses this bit to choose the movement of some kinds of creature. Set on 26 natural attacks |
| 0x8 | A claw. It does what 0x4 does, and the attack of [some body types](../../systems/combat/damage.md#extra-effects-of-a-hit) also carries an effect of its own. Set on 17 natural attacks |
| 0x100 | Axe. A Dwarf wielding one gets +1 strike and 10 points more damage percentage; any other player character gets −2 strike. Set on 16 weapons |

## Categories

The game's own list. Its names are strings 9400 onwards of `D6STRING.DAT`.

| Category | Name | Notes |
|---|---|---|
| 0 | Special | A few specials |
| 1 | Weapon | Also the natural attacks of creatures, 57 items without a model in the world |
| 2 | Utility | No items |
| 3 | Ammo | |
| 4 | Armor | Also hair and faces of character models |
| 5 | Shield | |
| 6 | Key | Keys and quest items |
| 7 | Spellbook | Arcane spells, priced ten times the scroll of the same spell |
| 8 | Potion | |
| 9 | Scroll | |
| 10 | Nether Katal | Reagents. The kind is the reagent number |
| 11 | Rune Stone | The kind is the rune number |
| 12 | Star Crystal | |
| 13 | Food | No items |
| 14 | Gold | Gold piles |
| 15 | Letter | |
| 16 | Light | No items |
| 17 | Jewelry | |
| 18 | Cargo | No items |
| 19 | Energy | No items |
| 20 | Lockpick | Kind 0 lockpicks, kind 1 repair kits (Steam only) |
| 21 | Netherspell | |
| 22 | Runespell | |
| 23 | Class action | Steam only: the four class abilities, and item 660, which is a rune spell in the Collector's Edition |

### Kinds

| Category | Kinds |
|---|---|
| Weapon | 0 melee, 1 thrown, 2 bow, 3 magic |
| Armor | 0 torso, 1 legs, 2 robes, 3 gloves, 4 boots, 5 helmet, 6 hair, 7 shoulders, 8 right shoulder, 9 left shoulder |
| Jewelry | 0 trinket, 1 ring, 2 belt. A belt counts as armour. Steam also has 3, charms and necklaces, and 4, bracers, which count as armour there too |

### Where the names behind the numbers are

Several fields hold a number whose name is a string in `D6STRING.DAT`:

| Field | First string | Count |
|---|---|---|
| Category (lower case, upper case) | 9400, 4950 | 23 |
| Weapon kind | 9500 | 4 |
| Ammunition kind, 0x72 | 9550 | 6 |
| Armour kind | 9600 | 12 |
| Jewellery kind | 9650 | 3 |
| Skill, 0x48 | 1800 | 64 |
| Hit effect, 0x8A | 4750 | 16 |
| Charge type, 0x5E | 4700 | 13 |
| Strike effect, 0x5C | 4650 | 5 |
| Resistance, 0xB2 | 9900 | 6 |
| Creature type, the bits of 0xC6 | 1600 | 16 |

The ranges are the same in both versions. Steam numbers its skills differently, though, so read a skill number with the
strings of its own version.

## Item instances

An item in an inventory is a small record that starts as a copy from the table (Steam `0045e6f0`). It is 20 bytes in the
Collector's Edition and 48 in Steam. A player's pack has 256 or 405 places for these records, and
[a saved game](../saved-games.md) holds them as they are.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | i16 | Item number, 0 for an empty place |
| 0x02 | u16 | Flags: 1 equipped, 4 identified, 0x100 duplicate |
| 0x04 | i32 | Condition, which starts as the durability at 0x3A. 1.5C: for a page, a crystal and a stone it is the number of charges the item can hold, and each further one adds its own charges (`0044bcf0`) |
| 0x08 | i32 | Count or charges, which starts as the quantity at 0x62 (Steam 0x68). In 1.5C a monster's item starts without charges (`0044bb60`) |
| 0x0C | float | Time towards the next charge of an item that recharges |
| 0x10 | 4 bytes | 1.5C: not read. Steam: i32, how long the item's cooldown is |
| 0x14 | i32 | Steam: what is left of the cooldown |
| 0x18 | u16 | Steam: quality, from 0xCE. An item whose quality there is 6 [rolls its own](../../systems/treasure.md#quality-and-bonuses-of-found-items) |
| 0x1A | i16 | Steam: its grade, from 0xD0. A number above 1 multiplies the damage and the price |
| 0x1C | 5 × i16 | Steam: kinds of up to five bonuses, from 0xD2 |
| 0x26 | 5 × i16 | Steam: their amounts, from 0xDC |

The kinds of bonus are (`004fae80`):

| Kind | Bonus |
|---|---|
| 1 to 6 | The attributes |
| 7 | Armour |
| 8 | Parry |
| 9 | Strike |
| 10 | Critical hits |
| 11 | Attack delay in milliseconds |
| 12 | Added to the damage that the weapon rolls |
| 13 | Power |
| 14 | Influence |
| 15 to 20 | Resistances against magic, fire, ice, poison, being turned to stone and gas |

No record of the table has any bonus: the items roll them.

A player character may receive a weapon, armour, shield, jewellery or key of which they already hold a copy. The new
item is then marked as a duplicate (`1.5C` `0044bdb0`):

- Duplicates are left out of the ordinary inventory lists. The JUNK tab of
  [the pack](../../systems/ui/pages-collectors.md#the-pack) lists them.
- A duplicate cannot be put on.
- A character keeps at most 18 duplicates. One more replaces the cheapest of them, or is refused when it is cheaper than
  all of them.
- Dropping a duplicate removes the mark.

## Changes in Steam

573 of the 948 shared items differ. Counted per field:

| Field | Items changed | What changed |
|---|---|---|
| 0x3C value | 375 | Prices rebalanced |
| 0x6C, 0x6E requirements | 317, 287 | Cleared on all but a few dozen items |
| 0x48 skill | 216 | Steam has a different skill list |
| 0x3A durability | 176 | No Collector's Edition weapon has a durability; 145 of the 177 Steam weapons do |
| 0x6A armour rating | 114 | |
| 0x26 small icon, 0x34 use effect | 117, 124 | |
| 0x5A use time | 88 | |
| 0x76 accuracy | 85 | |
| 0xA8 strike bonus | 73 | |

Steam adds seven items: three repair kits (949 to 951) and the four class abilities (952 to 955) that
[`setclass`](../../systems/npc-scripts.md#differences-between-the-versions) hands out. Weapons that wear out and kits to
repair them, cooldowns, mana costs on the spell items and item quality are all new in Steam.

## Open points

- - The fields marked *code* were read in the Collector's Edition executable. In the Steam executable the equipment
  totals, the new-item routine, the spell tooltip, item use and the tests of the flags were read as well, and they
  agree. The rest relies on the two builders storing the same fields.
- - Not decoded: what the middle distance at 0x52 and the flags 0x1000 and 0x2000 were meant for, since nothing reads
  them.
- A record in `items.odl` has a fixed set of fields. Mods will need a way to override single
  fields of single items without replacing the file.
