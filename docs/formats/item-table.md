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

Because the data lives in code, it is extracted by running the builder in Ghidra's emulator
and saving the memory it wrote. The output is original data and stays in `local/`.

```sh
tools/ghidra/ghidra.sh dvd   Emulate 004ed7e0 030e0980 193596 local/tables/dvd_items.bin
tools/ghidra/ghidra.sh steam Emulate 0050d6e0 03311080 225616 local/tables/steam_items.bin
```

The lengths are `(last item number + 1) × record size`.

## Record layout

Offsets are for the DVD record. The Steam record is the same up to 0x5A. There the u16 at
0x5A becomes a u32 and a new u32 follows it at 0x5E, so every DVD offset above 0x5A is 6
higher in the Steam record. The Steam record also has 26 more bytes at the end.

Field boundaries and widths come from the store instructions of both builders and are
reliable. Meanings marked *code* were read from routines that use the field. Meanings marked
*values* are judged from the numbers and the item names, and still need confirming.

| Offset | Type | Meaning | Basis |
|---|---|---|---|
| 0x00 | char[32] | Name, replaced from `iname.dat`. 137 DVD items have no built-in name | code |
| 0x20 | u16 | Category | code |
| 0x22 | u16 | Kind within the category | values |
| 0x26 | u16 | Spell or effect number, for potions, scrolls, crystals and spells. A scroll carries the number of the spell it casts | values |
| 0x28, 0x2A | u16 | Graphics numbers | values |
| 0x2C | u16 | Not zero for every item that exists. Shops skip items where it is 0 | code |
| 0x38 | u16 | Strength of the effect, for example points healed by a potion | values |
| 0x3A | u16 | Weight | values |
| 0x3C | u32 | Value in gold | code |
| 0x48 | u16 | Skill the item uses: one number per weapon, armour and shield class | values |
| 0x4A | u32 | Flags. A full shop still makes room for an item with bit 0 set | code |
| 0x4E | u32 | Reach of a melee weapon, range of a ranged one | values |
| 0x62 | u32 | Quantity: the amount of gold in a gold pile (15 to 2000), uses of lockpicks | values |
| 0x6A | u16 | Armour rating | values |
| 0x6C, 0x6E | u16 | Requirements to use the item | values |
| 0x7A | 3 × u32 | Damage as a roll: count, sides, base | values |
| 0xA8, 0xAA | u16 | Attribute bonuses, −10 to 10 | values |
| 0xB2 | 6 × u8 | Percentages, probably resistances | values |
| 0xC0 | float | Not decoded | |

All other bytes up to 0xCC are split into u16 and u32 fields that are not decoded.

Fields only the Steam record has:

| Steam offset | Type | Meaning | Basis |
|---|---|---|---|
| 0x5E | u32 | A duration in milliseconds, for example 15,000 on a healing potion | values |
| 0xCE, 0xD0 | u16 | Small numbers set on weapons, armour, shields, jewellery and reagents | |
| 0xD2–0xEB | | Partly used, not decoded | |

## Categories

Judged from the names of the items in each category.

| Category | Items | Kind within the category |
|---|---|---|
| 0 | Natural attacks of monsters and a few specials | |
| 1 | Weapons | 0 melee, 1 thrown, 2 bow, 3 magic staff or sceptre |
| 3 | Arrows | |
| 4 | Armour and other worn parts | 0 body, 1 legs, 3 gloves, 4 boots, 5 headgear, 6 hair and faces of character models, 7 shoulders, 8 and 9 a single shoulder |
| 5 | Shields | |
| 6 | Keys and quest items | |
| 7 | Arcane spells, priced ten times the scroll of the same spell | |
| 8 | Potions | |
| 9 | Spell scrolls, with the spell numbers of categories 7 and 21 | |
| 10 | Reagents | one number per reagent |
| 11 | Runes | one number per rune |
| 12 | Crystals | |
| 14 | Gold piles | |
| 15 | Letters and other documents | |
| 17 | Jewellery and belts | 0 bracelet or trinket, 1 ring, 2 belt |
| 20 | Lockpicks | |
| 21 | Nether spells | |
| 22 | Rune spells | |

## Changes in the Steam release

573 of the 948 shared items differ. Counted per field:

| Field | Items changed | What changed |
|---|---|---|
| 0x3C value | 375 | Prices rebalanced |
| 0x6C, 0x6E requirements | 317, 287 | Cleared on all but a few dozen items |
| 0x48 skill | 216 | |
| 0x3A weight | 176 | No DVD weapon has a weight; 145 of the 177 Steam weapons do |
| 0x6A armour rating | 114 | |
| 0x26, 0x34 | 117, 124 | |
| 0x5A | 88 | |
| 0x76 | 85 | |
| 0xA8 attribute bonus | 73 | |

Seven items are added: three repair kits (949 to 951) and the four class abilities (952 to
955) that [`setclass`](../systems/npc-scripts.md#differences-between-the-releases) hands out.

## Open points

- Most field meanings above are judged from values. The routines that equip, use and
  describe an item will settle them.
- An engine build for players cannot depend on Ghidra. It needs its own way to get the table
  out of the player's executable, for instance by interpreting the builder routine, which
  uses only a handful of instruction forms.
