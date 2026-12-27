# Data tables

The rule data is split between record files in the install root and tables that the
executable builds in code. This page covers the files. The item table, which is built in
code, is in [item-table.md](item-table.md). How the game turns treasure records into loot
and shop stock is in [../systems/treasure.md](../systems/treasure.md).

## Record files

All the `D6*.DAT` tables below share one shape: fixed-size records numbered from 1. Record 0
is not data: its first u32 is the number of records and the rest of it is zero. A file is
therefore `(count + 1) × record size` bytes long.

| File | Record size | Records (1.5C / Steam) | Changed in Steam | Reader |
|---|---|---|---|---|
| `D6NPC.DAT` | 36 | 160 | nothing | `NpcRecord` |
| `D6MONS.DAT` | 340 | 819 / 821 | 264 records, 2 added | `MonsterRecord` |
| `D6TREAS.DAT` | 200 | 293 | 71 records | `TreasureRecord` |
| `D6TRLIST.DAT` | 60 | 222 | 118 records | `TreasureListRecord` |
| `D6MONSND.DAT` | 184 | 120 | nothing | `MonsterSoundRecord` |
| `D6PROP.DAT` | 64 | 560 / 571 | 13 records, 11 added | `PropRecord` |

`RecordTable` checks the size rule and hands out records by number; the record types decode
one record each. `dltool table <npcs|lists|treasures|monsters|sounds> <file>` lists a table.

The Collector's Edition reads a single record from disk each time it needs one, for example
`D6MONS.DAT` whenever a monster is spawned and `D6TREAS.DAT` whenever a chest is opened.
Only `D6TRLIST.DAT` is loaded whole at start-up. The Steam release also loads `D6TREAS.DAT`
whole. Limits in the executables: 255 lists (both), 349 treasure records (Steam).

| Loader | 1.5C | steam |
|---|---|---|
| `D6NPC.DAT` record | `004d0410` | `004ecce0` |
| `D6MONS.DAT` record, with its treasure and sounds | `0049b9b0` | `004ad9e0` |
| `D6TRLIST.DAT` | `0053c980` | `0056fba0` |
| `D6TREAS.DAT`, whole | | `0056ff20` |
| `D6PROP.DAT` record | `0050de30` | `00531680` |
| `MONSOUND.DAT` | `0051d150` | `00540ff0` |

## D6NPC.DAT

One record per talking character. The record number is the NPC number: it selects the script
in `NPCDATA.PAK`, and a monster record names its NPC by this number.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[24] | Name |
| 0x18 | u32 | Gold the NPC starts with |
| 0x1C | u16 | First stock treasure: a `D6TREAS.DAT` record, 0 for none |
| 0x1E | i16 | Stock capacity: how many items the shop holds. Clamped to 0–256; 0 means the NPC sells nothing |
| 0x20 | u16 | Always 0 |
| 0x22 | u16 | Second stock treasure |

17 NPCs have a capacity, all of them 250.

## D6MONS.DAT

One record per kind of creature, including the bodies of NPCs. `mname.dat` holds display
names for records 385 and up; the lower records have only the name stored here.

| Offset | Type | Meaning | Basis |
|---|---|---|---|
| 0x00 | char[22] | Name | |
| 0x16 | u16 | Type, 0–15. Types 5, 12 and 14 set creature flags at spawn; the rest is not mapped | code |
| 0x18 | u16 | NPC number, 0 for creatures that do not talk | code |
| 0x1A | u16 | Gender, as scripts read it | code |
| 0x1C | u16 | Race, as scripts read it | code |
| 0x20 | u16 | Returned by script function 5; 0, 50 or 100 | code |
| 0x26 | i16 | Height of the creature, in world units: of the cylinder that it [collides](../systems/creature-behaviour.md#collisions) by, and for the bounding sphere it has until its bounds are computed from its model's vertices. 1648 for 0 | code |
| 0x28 | u32 | Speed: the creature [walks](../systems/creature-behaviour.md#the-way-there) 28 world units a second for each unit. 0 for one that stays where it is, up to 240 | code |
| 0x2C | 6 × u16 | Attributes | code |
| 0x4C | 6 × u16 | Percentages stored next to the attributes, probably resistances | code, values |
| 0x6C | 3 × u32 | Hit points as a roll: count, sides, base. The engine's reader refuses a record with any of the three above 32767 | code |
| 0x7A | 3 × i16 | Three combat values, scaled with the difficulty setting | code |
| 0x98 | i32 | Radius of the creature, in world units, for the same two. 0 stands for 512 and a height of 1648, and a creature with one below 0 collides with nothing | code |
| 0x9C | u32 | Experience given when it dies | code |
| 0xA2 | 2 × i16 | Treasure records in `D6TREAS.DAT`, 0 for none | code |
| 0xA8 | 2 × u32 | 0 in the file; pointers to the loaded treasure records at run time | code |
| 0xB0 | i16 | Body: what the creature is drawn as, a number of the [body table](body-table.md) | code |
| 0xB2 | i16 | Faces of a body with [variants](body-texture-table.md#the-variants-of-a-body): the tens are the first variant, and the units how many variants from that one on the game picks among at random. 0 in every record of such a body | code |
| 0xB4 | i16 | When not 0, the eyes of such a body get the variant of its face. 0 in every record of one | code |
| 0xBC | 16 × 4 bytes | Gear: u8 placement, u8 chance in percent, u16 item number | values |
| 0x128 | u32 | Scaled with the difficulty setting; up to 6000 | code |
| 0x130 | u32 | Flags. `0x08`: the creature never runs. `0x20`: it collides with nothing, and nothing with it; 62 records. `0x40`: it is made and not shown. `0x800`: it stays in the water. `0x2000`: it goes in the water and out of it. `0x8000`: it [hunts](../systems/creature-behaviour.md#noticing) the party wherever that is. `0x80000`: it can [hide in the ground](../systems/monsters-and-items.md#a-monster). `0x100000` exempts the creature from difficulty scaling | code |
| 0x14E | i16 | Sound set: a `D6MONSND.DAT` record | code |
| 0x150 | u32 | 0 in the file; pointer to the loaded sound set at run time | code |

A roll is `base` plus `count` rolls of 1 to `sides`. A hit point roll of 32,500 or more is
replaced by 32,000 plus a random 0 to 499. The set-up routine that copies these fields into
a new creature is `1.5C` `00492b60`.

Gear placements, judged by the items found in each: 1 main weapon, 4 shield, 5 hair or
headgear, 6 ranged weapon, 7 to 9 shoulder pieces, 11 body armour, 12 leg armour, 13 belt,
14 gloves, 15 boots. Placements 2, 3 and 10 hold a mix. The code that dresses a creature
reads three of them: a weapon of placement 1 is held in the right hand, one of placement 2
in the left, and one of placement 6 is not shown
([monsters-and-items.md](../systems/monsters-and-items.md#what-a-monster-wears-and-holds)).

The bytes not listed are not decoded, and most of them are in use.

The records from 385 on are those of this game, and each has a body that the game has a
model for. The records below 385 carry the names of other settings, and their body numbers
do not fit the body table.

### Changes in the Steam release

264 of the 819 shared records differ. The fields changed most often are the hit point roll
(216 records), the experience (236) and the three values at 0x13C–0x147 (up to 37). Two
records are added at the end.

## D6TREAS.DAT

One record describes what a creature carries, what a container holds or what a shop
stocks. It has 10 entries of 20 bytes.

| Offset | Type | Meaning |
|---|---|---|
| 0 | u16 | Kind |
| 2 | u16 | Chance in percent that the entry yields anything |
| 4 | 3 × u32 | A roll (count, sides, base) or three list numbers, depending on the kind |
| 16 | u16 | Weight of the first list, in percent |
| 18 | u16 | Weight of the second list, in percent |

| Kind | Meaning |
|---|---|
| 0 | Empty |
| 1 | Item whose number is the roll. Every shipped use is a pile of gold |
| 2 | Item whose number is the roll |
| 3 | Item picked from one of up to three records of `D6TRLIST.DAT` |
| 4 | Experience: the roll is an amount. Both executables handle it; no shipped record uses it |

Kinds 1 and 2 behave alike for drops. Shops ignore kind 1. No shipped entry of kind 1 or 2
has a count or sides, so the roll is always just the base, a fixed item number.

A list number of 0 in the second or third place repeats the list before it.

## D6TRLIST.DAT

A named pool of items.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[20] | Name, for the designers only |
| 0x14 | 20 × u16 | Slots |

The slots are read in two ways, depending on who asks:

- **Shop stock** takes the slots as up to 20 item numbers and stops at the first 0.
  `TreasureListRecord::stock`.
- **Drops** take the slots as 10 pairs. A pair whose first slot is 0 is skipped. Otherwise it
  stands for the item numbers from the first slot up to the second, or just the first when
  the second is not larger. `TreasureListRecord::ranges`.

Lists written for drops leave every second slot at 0, or use it for a real range of
consecutive items. Lists written for shops fill the slots back to back.

## D6MONSND.DAT

The sounds of one kind of creature.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | u32 | Not decoded; 0–94 |
| 0x04 | char[20] | Name |
| 0x18 | 16 × 10 bytes | Sound groups |

A group is a u8 count from 0 to 3, a u8 parameter, a u16 that is always 0, and three u16
sound numbers, of which the first `count` are set. The numbers refer to `MONSOUND.DAT`.
Which group belongs to which event is not decoded; groups 0 to 4 and 8 are the ones in
common use.

## MONSOUND.DAT

A text file listing every sound effect. `*` starts a comment that runs to the end of the
line. The first value is the maximum number of sounds, 742. Each following line is

```
number, "file name", sample rate, [R,]
```

and a line with the number −1 ends the list. Numbers run from 0 to 741 with no gaps. The
sample rate is 11025 or 22050. What the optional `R` marks is not established.

## D6PROP.DAT

One record per kind of prop: doors, chests, levers, furniture.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[22] | Name. Replaced at load by the first 21 characters of the `pname.dat` entry with the same number |
| 0x16 | i16 | Model, a number of the [model table](model-table.md). The game refuses a prop whose number is not below the number of models |
| 0x18 | i16 | A second model, loaded as well when above 0 and [shown in place of the first](../systems/prop-animation.md#the-second-model) once the prop is broken or switched on. Nine records of the Collector's Edition and seven of the Steam release have one |
| 0x1A | i16 | 1 on 26 records of the Collector's Edition and 33 of the Steam release, trees, spires of rock and a rope bridge among them: the game makes their objects of type `0x12`, not 2. Nothing that draws a prop was found to read the type |
| 0x20 | u32 | Flags. `0x20`: the prop is [set down on the ground](level.md#props) when it is placed in the open. `0x02`: the two values below are its radius and height, 512 each otherwise. `0x04`: a creature can [use](../systems/scene-logic.md#using-a-prop) the prop. `0x10`: it is a container, which [opens](../systems/scene-logic.md#traps) for good. `0x40000`: the prop [starts switched off](level.md#props) and is not drawn until something switches it on; 13 records. `0x2000000`, on one of those 13: the prop is set on the ground and raised to a height the game computes (`0048f760`) where that is higher. `0x4000`: the prop breaks when the party strikes it; four records, two crates and two barrels. `0x200000`: the prop's model is made [without animations](../systems/prop-animation.md#a-new-prop); 11 records. `0x800`: creatures [collide](../systems/creature-behaviour.md#collisions) with a cylinder around the prop instead of with its triangles. `0x80000`: nothing collides with it. `0x100000`, on one record that nothing places: the prop is made by other routines. The other bits are not decoded |
| 0x24 | float | Radius, in world units. Mostly a power of two such as 512, 1024 or 8192 |
| 0x28 | float | Height, the same kind of value; the cylinder that creatures collide with is twice as high. From the two the game makes the bounding sphere an object has until its bounds are computed from its model's vertices ([model-drawing.md](../systems/model-drawing.md#the-lights-of-an-object)) |
| 0x2C | float | 0 in every record. Above 0 it would keep the prop from being set down on the ground |
| 0x3C | i16 | Above 0, an [emitter](prop-lights.md#the-emitter-of-a-kind) by its number: what streams from the prop, such as a torch's flame. Some [lights of props](prop-lights.md#with-an-emitter) are made only with one |

The rest is not decoded. The 11 records the Steam release adds are placeholders, named
`DLII MON TEST`: their models are creatures the release has no files for.

## Files nothing reads

`D6ITEM.DAT` (284-byte records in the shape above, 858 of them) and `D6HELM.DAT` are not
referenced by either executable. `D6ITEM.DAT` holds an older item list whose numbering does
not match the one the game uses.
