# Item table

Items are not stored in a data file. Each executable contains one very long routine that
fills the item table field by field at start-up, and then replaces the names with those from
`iname.dat` (or its language variant). Item numbers in scripts, treasure records, treasure
lists and monster gear all index this table.

`D6ITEM.DAT` looks like the item table but nothing reads it; see
[data-tables.md](data-tables.md#files-nothing-reads).

| | dvd | steam |
|---|---|---|
| Builder routine | `004ed7e0` | `0050d6e0` |
| Table in memory, record 0 | `030e0980` | `03311080` |
| Record size | 204 | 236 |
| Last item number | 948 | 955 |
| Items that exist | 845 | 865 |
| Name loader | `00437f80` | `00444690` |

The builder is straight-line code, about 20,000 instructions in the DVD release: stores of
constants into the table, with calls to seven small helpers that fill groups of fields. It
returns the last item number. Record 0 is unused.

## Getting the table

The running engine never opens the executable. An import step does, once: it extracts the
table and writes it to `items.odl`, a file in the engine's own format, and everything else
reads that file. The import is repeated only when the executable or the file format changes.

```sh
dltool import <game-dir> <out-dir>              # writes <out-dir>/items.odl
dltool items <out-dir>/items.odl [iname.dat]    # lists the items
dltool item <out-dir>/items.odl <number>        # prints every decoded field of one item
```

| Library | Role |
|---|---|
| `libs/importer` (`odl::importer`) | Reads the executable: `import_game`, `import_needed` |
| `libs/data` (`odl::data`) | Reads the imported file: `ItemTable`, `ItemRecord` |

### The imported file

`items.odl` is little-endian.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLI` |
| 0x04 | u32 | Format version, 1. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |
| 0x18 | u32 | Record size, 204 or 236 |
| 0x1C | u32 | Item count |
| 0x20 | | The records of items 1 to count, in the [layout below](#record-layout) |

The size and hash tell the engine whether the file still matches the install. The file is
original data: it belongs in the user's data folder and never in the repository.

### How the extraction works

`odl::importer::extract_item_table` finds the builder and runs it in a small x86
interpreter. Nothing in it depends on the addresses of one build.

1. **Load.** `PeImage` maps the sections of the executable to their addresses. The part of a
   section that the file does not back, which is where the table lives, reads as zero.
2. **Find.** The builder consists of thousands of `MOV word ptr [address], constant`
   instructions, a form that hardly any other code uses: 2,658 of the 2,695 in the DVD
   executable are in the builder. The middle one of them is therefore inside the builder,
   and the builder's entry is a `CALL` target below it. The targets come from a scan of raw
   bytes, so some are not real. They are tried from the nearest one down until one passes
   the check; both known executables have one false target above the real entry.
3. **Run.** `X86Machine` interprets the routine until it returns. It implements only what
   these routines use: moves, basic arithmetic and shifts, conditional jumps, calls, the
   string instructions and a few floating-point ones. Any other instruction ends the
   attempt with an error that names it.
4. **Check.** The builder clears each record before filling it and returns the last item
   number. The size of the clears is the record size, and the cleared records must run from
   item 1 to exactly the returned number. A candidate that fails is discarded.

The records are identical, byte for byte, to those Ghidra's emulator produces for both
releases. That cross-check stays available to developers:

```sh
tools/ghidra/ghidra.sh dvd   Emulate 004ed7e0 030e0980 193596 local/tables/dvd_items.bin
tools/ghidra/ghidra.sh steam Emulate 0050d6e0 03311080 225616 local/tables/steam_items.bin
```

The lengths are `(last item number + 1) × record size`: Ghidra's dump includes the unused
record 0, which the imported file leaves out. Extracted tables are original data and stay
in `local/`.

### Limits

- **Built-in names.** Two helpers name about a hundred spell items after their spell, through
  a lookup table that a different start-up routine prepares. The extraction does not run
  that routine, so those items come out without a name. This has no effect on the game or
  the engine, because every name is replaced from `iname.dat`; take names from there and
  never from the table.
- **Other builds.** Only the two executables above were tested. Another build works if its
  builder has the same shape. If it does not, extraction fails with an error instead of
  returning a wrong table.

## Record layout

Offsets are for the DVD record. The Steam record is the same up to 0x5A. There the u16 at
0x5A becomes a u32 and a new u32 follows it at 0x5E, so every DVD offset above 0x5A is 6
higher in the Steam record. The Steam record also has more fields at the end.

Field boundaries and widths come from the store instructions of both builders. Meanings
marked *code* were read from the DVD routines that use the field: the tooltip, equipment
totals, combat, item use, shop and inventory routines. The tooltip is the best witness,
because it prints most fields next to a label. Meanings marked *values* are judged from the
numbers and still need confirming. `odl::data::ItemRecord` decodes the fields marked *code*.

| Offset | Type | Meaning | Basis |
|---|---|---|---|
| 0x00 | char[32] | Name, replaced from `iname.dat`. Not reliable as extracted; see [Limits](#limits) | code |
| 0x20 | u16 | [Category](#categories) | code |
| 0x22 | u16 | [Kind](#kinds) within the category | code |
| 0x24 | u16 | Stance: the animation set a character uses with this weapon in hand. Also passed along when a helmet's model is attached | code |
| 0x26 | u16 | Small icon, used in the quick slots. 0 to 153 | code |
| 0x28 | u16 | Inventory icon. 0 to 670 | code |
| 0x2A | u16 | Icon shown instead while the item is worn, when not 0 | code |
| 0x2C | u16 | Model of the item as an object in the world. An item with 0 cannot be dropped, and shops skip it. Not 0 for every item that exists | code |
| 0x2E | u16 | Which variant of the body part the character shows while wearing this armour or belt | code |
| 0x30 | float | Weight of one unit. The game adds these up, but every item of both releases has 0 | code |
| 0x34 | u32 | What using the item does: 1 restore, 4 cast an attack spell, 5 enchant the melee weapon in hand, 6 cast another spell, 7 cure. 8 and 9 are not decoded | code |
| 0x38 | u16 | Parameter of that effect: the spell number, or which thing to restore or cure | code |
| 0x3A | u16 | Durability: the condition of a new item. The tooltip prints current / this | code |
| 0x3C | u32 | Value in gold. For a gold pile, the smallest amount | code |
| 0x40 | u32 | Number of the text shown when the item is picked up. Set on letters | code |
| 0x44 | u16 | Identify skill level needed to identify the item. 0 means it never needs identifying | code |
| 0x46 | u16 | Invoke: 0 none, 1 special, 2 the item can be invoked for the effect at 0x34 | code |
| 0x48 | u16 | Skill the item uses or needs | code |
| 0x4A | u32 | [Flags](#flags) | code |
| 0x4E | u32 | Reach of a melee weapon | code |
| 0x52 | u32 | Set on thrown weapons only | values |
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
| 0x76 | u16 | 0 to 7 on weapons and ammunition, possibly a damage type | values |
| 0x7A | 3 × u32 | Damage as a roll: count, sides, base. Rolled by the routine that rolls [treasure](../systems/treasure.md) | code |
| 0x86 | u32 | Attack flags. The melee routine tests 0x8 and 0x100; not decoded | |
| 0x8A | 4 × {u16, u16, u16} | Effects on a hit: effect, chance in percent, strength | code |
| 0xA2 | u16 | Blade shape, 1 to 4: picks the part of the weapon that hits and leaves a trail | code |
| 0xA4 | u16 | Level. On a weapon, the Magic Weaponry level its strike effect needs. On a lockpick, its level, worth 25 points each when picking | code |
| 0xA6 | i16 | Armour bonus | code |
| 0xA8 | i16 | Strike bonus | code |
| 0xAA | i16 | Parry bonus | code |
| 0xAC | i16 | Damage bonus in percent | code |
| 0xAE | i16 | Added to the wielder's attack delay. The tooltip shows it negated, as a speed bonus | code |
| 0xB0 | i16 | Influence bonus | code |
| 0xB2 | 6 × u8 | Resistances in percent: magic, fire, petrify, poison, ice, gas. A character's total stops at 100. Shields do not count | code |
| 0xB8 | float | Regeneration | code |
| 0xC0 | float | Time in which an equipped magic weapon regains one charge. Spell items, crystals and runes carry a number here too | code |
| 0xC4 | u16 | Trigger on pick-up: bit 0x8000 set, and a number in the low byte that the pick-up routine branches on | code |
| 0xC6 | u16 | Creature types the weapon is strong against, one bit per type | code |

The remaining bytes up to 0xCC are not decoded. Most are zero in every item.

### Requirements

An item that asks for more than its wearer has is not refused. The shortfall in Strength
(0x6E) and in skill level (0x6C), plus 5 or 10 when a skill that this one builds on is
missing, becomes a penalty: it is taken off strike and parry, and 25 times it is added to
the attack delay.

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

Bits of the u32 at 0x4A. All were read from code except where noted.

| Bit | Meaning |
|---|---|
| 0x1 | Quest item: cannot be dropped or sold, and a full shop still makes room for it |
| 0x2 | Identified from the moment it is obtained |
| 0x10 | Stackable: one inventory slot holds a quantity |
| 0x20 | Set on 30 light weapons. Not decoded |
| 0x40 | Two-handed |
| 0x200 | Has a model that is shown on the character |
| 0x400 | A new item starts with quantity 1 instead of 0x62. No item uses it |
| 0x800 | Left out of shop and loot lists |
| 0x1000, 0x2000 | Set on letters and a few unique items. Not decoded |
| 0x10000 | Has the strike effect at 0x5C |
| 0x20000 | A magic weapon that also works as a melee weapon |
| 0x40000 | Bound to its owner: cannot be dropped, and is not dropped when the owner dies. Set on hair and other body parts |
| 0x80000 | Set on hair. Tested when models are attached |
| 0x100000 | Skips one step of the pick-up routine. Set on one item |
| 0x200000 | Set on one group of keys. Tested when looking for a copy already carried |
| 0x400000 | Never wears out |
| 0x800000 | Set on one shield. Not decoded |
| 0x1000000 | Cannot be picked up. Set on arrows and other projectiles |
| 0x2000000 | Wearable by one kind of character only |
| 0x4000000 | A shop never runs out of it, and does not stock a second copy when one is sold to it |

## Categories

The game's own list. Its names are strings 9400 onwards of `D6STRING.DAT`.

| Category | Name | Notes |
|---|---|---|
| 0 | Special | Natural attacks of monsters and a few specials |
| 1 | Weapon | |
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
| 23 | Class action | Steam only: the four class abilities, and item 660, which is a rune spell on DVD |

### Kinds

| Category | Kinds |
|---|---|
| Weapon | 0 melee, 1 thrown, 2 bow, 3 magic |
| Armor | 0 torso, 1 legs, 2 robes, 3 gloves, 4 boots, 5 helmet, 6 hair, 7 shoulders, 8 right shoulder, 9 left shoulder |
| Jewelry | 0 trinket, 1 ring, 2 belt. A belt counts as armour |

### Names of the other numbers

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

The ranges are the same in both releases, but the Steam release numbers its skills
differently, so a skill number has to be read with the strings of its own release.

## Item instances

An item in an inventory is a small record that starts from the table. On DVD it is 20 bytes:
the item number, a flags word (1 equipped, 4 identified), the condition, which starts as the
durability at 0x3A, and a count, which starts as the quantity at 0x62. The Steam record is
48 bytes and also carries the item's own quality. Their full layout belongs with the save
game format, which is not decoded.

## Changes in the Steam release

573 of the 948 shared items differ. Counted per field:

| Field | Items changed | What changed |
|---|---|---|
| 0x3C value | 375 | Prices rebalanced |
| 0x6C, 0x6E requirements | 317, 287 | Cleared on all but a few dozen items |
| 0x48 skill | 216 | The Steam release has a different skill list |
| 0x3A durability | 176 | No DVD weapon has a durability; 145 of the 177 Steam weapons do |
| 0x6A armour rating | 114 | |
| 0x26 small icon, 0x34 use effect | 117, 124 | |
| 0x5A use time | 88 | |
| 0x76 | 85 | |
| 0xA8 strike bonus | 73 | |

Seven items are added: three repair kits (949 to 951) and the four class abilities (952 to
955) that [`setclass`](../systems/npc-scripts.md#differences-between-the-releases) hands out.
Weapons that wear out and kits to repair them, cooldowns, mana costs on the spell items and
item quality are all new in this release.

## Open points

- The fields marked *code* were read in the DVD executable. In the Steam executable the
  equipment totals, the new-item routine and the spell tooltip were read and agree; the
  rest relies on the two builders storing the same fields.
- Not decoded: 0x52, 0x76, 0x86, the flags marked so, use effects 8 and 9, and the units of
  the times at 0xB8 and 0xC0.
- `items.odl` keeps the records in the original layout of each release. With the fields now
  known, a new format version can store decoded fields under one schema for both releases,
  which is also what mods will want to override.
