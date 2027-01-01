# Data tables

The rule data is split between record files in the install root and tables that the
executable builds in code. This page covers the files. The item table, which is built in
code, is in [item-table.md](item-table.md). How the game turns treasure records into loot
and shop stock is in [../systems/treasure.md](../../systems/treasure.md).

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
one record each. `dltool table <npcs|lists|treasures|monsters|sounds|props> <file>` lists a
table.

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

The loader keeps the records it has read, up to 128 of them (256 in the Steam release), and
a creature's first field points to its own. The set-up routine copies some fields into a new
creature (1.5C `00492b60`, Steam `004a8340`), and the creature's copy is what the game
reads from then on; the others are read from the record whenever they are needed. The last
two columns name the routines that read the field in the record.

| Offset | Type | Meaning | 1.5C | Steam |
|---|---|---|---|---|
| 0x00 | char[22] | Name | `0049b9b0` | `004ad9e0` |
| 0x16 | u16 | Type, 0–15: [below](#the-type-of-a-creature) |  |  |
| 0x18 | u16 | NPC number, 0 for creatures that do not talk | set-up | set-up |
| 0x1A | u16 | Gender, as scripts read it | `004c9610` | `004e4870` |
| 0x1C | u16 | Race, as scripts read it | `004c9610` | `004e4870` |
| 0x20 | u16 | Returned by script function 5. 0 in every record from 385 on, 50 or 100 in some below | `004c9610` | `004e4870` |
| 0x24 | i16 | Weight, which takes a share off a push: a push of strength p becomes p × (1 − 0.0008 × weight), with the weight counted as 200 at most, and is dropped when 0.1 or less is left. 20 on thirteen records, the bats, the slimes, a bee and two fish, and 10000 on the others | `00543ca0` | `005755b0` |
| 0x26 | i16 | Height of the creature, in world units: of the cylinder that it [collides](../../systems/creature-behaviour.md#collisions) by, and for the bounding sphere it has until its bounds are computed from its model's vertices. 1648 for 0 | `0047dff0` | `00495510` |
| 0x28 | u32 | Speed: the creature [walks](../../systems/creature-behaviour.md#the-way-there) 28 world units a second for each unit. 0 for one that stays where it is, up to 240 | set-up, `00497f80` | set-up, `004b1470` |
| 0x2C | 6 × u16 | Attributes | set-up | set-up |
| 0x4C | 6 × u16 | Resistances in percent, one for each of six types of damage: the routine that is asked how much damage of a type a creature takes leaves that share out (`00418a10`). At most 100. They are in the order of an [item](item-table.md)'s six: magic, fire, petrification, poison, ice and gas. [Below](#the-resistances) | set-up | set-up |
| 0x6C | 3 × u32 | Hit points as a roll: count, sides, base. The count is also the creature's level, which spells and strikes ask for and the Steam release shows. The engine's reader refuses a record with any of the three above 32767 | set-up, `0048ecf0` | set-up, `004a6320`, `004f8bf0`, `0050ab80` |
| 0x7A | i16 | Attack: what the creature brings to the roll for whether its strike or its shot lands (`00426d60`, `00428ba0`). 0 to 80. Scaled with the difficulty setting, as the two below are | set-up | set-up |
| 0x7C | i16 | What the creature brings against that roll to avoid the attack, in the first of two rolls. −2 to 50 | set-up | set-up |
| 0x7E | i16 | Defence: what it brings against the second roll. −20 to 80. What the creature wears adds to it | set-up, `0047e580` | set-up, `004994a0` |
| 0x82 | u16 | Blood: the [effect](../../systems/effects/README.md) that an attack leaves on the creature, kind 107 for 0, 108 for 1 and 112 for 2. Any other number leaves none; 3 is on 24 records below 385 | `0041ba50` | `00427eb0` |
| 0x8A | i16 | Height that the creature keeps over the ground while it flies, in world units. 1536 where it is below 1. 256 to 2048 on 64 records | `00495e70`, `00497f80`, `0049a4a0` | `004ab840`, `004b1470` |
| 0x90 | u16 | A spell that the creature casts from near: [below](#what-a-creature-does-in-a-fight) | `00429dc0` | `00435ac0` |
| 0x92 | u16 | A second such spell | `00429dc0` | `00435ac0` |
| 0x94 | u32 | How near the target has to be for the spell at 0x90, in world units. 0 stands for 32768 | `00429dc0` | `00435ac0` |
| 0x98 | i32 | Radius of the creature, in world units, for the same two as the height. 0 stands for 512 and a height of 1648, and a creature with one below 0 collides with nothing | `0047dff0`, `00464540` | `00495510`, `0047a870` |
| 0x9C | u32 | Experience given when it dies | set-up | set-up |
| 0xA0 | u16 | A quest, 0 for none. The creature takes for a target only a player character whose [progress](../../systems/npc-scripts.md#state-a-script-can-read-and-write) in that quest is 1. 53 records have one, the outlaws that the game sets a bounty on among them | `004957e0` | `004ab0f0` |
| 0xA2 | 2 × i16 | Treasure records in `D6TREAS.DAT`, 0 for none | `0049b9b0` | `004ad9e0` |
| 0xA8 | 2 × u32 | 0 in the file; pointers to the loaded treasure records at run time |  |  |
| 0xB0 | i16 | Body type: what the creature is drawn as, an entry of the [body table](body-table.md) | `00493540`, `00464540`, `00417e90`, `004181f0` | `004a8d00`, `0047a870`, `0041dc40`, `0041e000` |
| 0xB2 | i16 | Faces of a body type with [variants](body-texture-table.md#the-variants-of-a-body-type): the tens are the first variant, and the units how many variants from that one on the game picks among at random. 0 in every record of such a body type | `0047e580` | `004994a0` |
| 0xB4 | i16 | When not 0, the eyes of such a body type get the variant of its face. 0 in every record of one | `0047e580` | `004994a0` |
| 0xBC | 16 × 4 bytes | Gear: u8 placement, u8 chance in percent, u16 item number | `0047e460` | `004958f0` |
| 0xFC | 6 × u16 | What the creature has to cast with, for each of six kinds of magic. A spell takes its level off the one of its kind (`00422e30`), and the creature picks no spell whose level is above what is left (`004194a0`). 100 on most records, up to 9999. The spell table of the executables has five kinds. The Steam release gives one back at a time, up to the record's number, where an option of its own is on | set-up | set-up, `004b1470` |
| 0x108 | 16 × u8 | The spells that the creature knows, by their numbers, with no gaps. 157 records know one or more | `004194a0` | `00426b00` |
| 0x118 | 10 × i8 | Chances in percent: [below](#what-a-creature-does-in-a-fight) |  |  |
| 0x128 | u32 | The creature's wait between two things that it does in a fight, in thousandths of a second: added to the wait of a strike, a shot or a spell (`0042cbb0`, `00422e30`, `0048f020`). 100 to 6000. Scaled with the difficulty setting | set-up | set-up |
| 0x12C | u32 | How near the target has to be for the spell at 0x92. 0 stands for 32768. 8192 to 16384 on the twelve records with such a spell, and 11 on 242 that have none | `00429dc0` | `00435ac0` |
| 0x130 | u32 | Flags: [below](#the-flags-of-a-creature) |  |  |
| 0x13C | 3 × u32 | How many of the kind come at once, as a roll: count, sides, base. A [random encounter](../../systems/random-encounters.md#how-many) rolls it; an event that spawns creatures by and by takes the most that it can give. 1 on 280 records, up to 20 | `00464540`, `00465740`, `0045ca10`, `0045cde0` | `0047a870`, `0047bb20`, `0046bca0`, `0046c030` |
| 0x148 | i16 | Chance in percent that others come along with the kind. An encounter adds 10 for each group that its [strength](../../systems/random-encounters.md#how-many) is ahead of those it has spawned, unless the chance is 100 | `00464540`, `0045cde0` | `0047a870`, `0046c030` |
| 0x14A | i16 | The kind that comes along, a record of this table. 187 records name one | `00464540`, `0045cde0` | `0047a870`, `0046c030` |
| 0x14C | i16 | A second kind, taken in place of the first one time in two. 45 records name one | `00464540`, `0045cde0` | `0047a870`, `0046c030` |
| 0x14E | i16 | Sound set: a `D6MONSND.DAT` record | `0049b9b0` | `004ad9e0` |
| 0x150 | u32 | 0 in the file; pointer to the loaded sound set at run time |  |  |

A roll is `base` plus `count` rolls of 1 to `sides`. A hit point roll of 32,500 or more is
replaced by 32,000 plus a random 0 to 499.

Gear placements, judged by the items found in each: 1 main weapon, 4 shield, 5 hair or
headgear, 6 ranged weapon, 7 to 9 shoulder pieces, 11 body armour, 12 leg armour, 13 belt, 14
gloves, 15 boots. Placements 2, 3 and 10 hold a mix. The code that dresses a creature reads
three of them: a weapon of placement 1 is held in the right hand, one of placement 2 in the
left, and one of placement 6 is not shown
([monsters-and-items.md](../../systems/monsters-and-items.md#what-a-monster-wears-and-holds))
until the creature [takes it in its hand](../../systems/combat/missiles.md#which-weapon-a-creature-holds)
to shoot or throw. The weapons of placement 6 are bows and weapons to throw, and those of
placement 1 are melee weapons but for a few magic ones.

The records from 385 on are those of this game, and each has a body type that the game has a
model for. The records below 385 carry the names of other settings, and their body types
do not fit the body table. The counts on this page are of the records from 385 on in the
Collector's Edition, unless they say otherwise.

### The type of a creature

The game names the sixteen types itself: strings 1600 to 1615 of `D6STRING.DAT`, in the
order of the type. Both releases list by those names the types that a weapon is strong
against (`004e02a0`, Steam `004fb9d0`), and the Steam release shows a creature as `Level`,
the count of its hit point roll and the name of its type (`004f8bf0`, `0050ab80`).

| Type | Name | Records | Among them |
|---|---|---|---|
| 0 | `BEAST` | 25 | Bats, wolves, rats, fish |
| 1 | `HUMANOID` | 237 | Guards, soldiers, wizards, goblins, trolls |
| 2 | `UNDEAD` | 32 | Skeletons, mummies, succubi |
| 3 | `SHADOW` | 42 | Wraiths, shades, witches |
| 4 | `SPIRIT` | 15 | Spirits, a banshee, a ghost |
| 5 | `INANIMATE` | 1 | The magic mouth |
| 6 | `DEMON` | 29 | Demons, mimics, hounds |
| 7 | `ZOMBIE` | 0 | |
| 8 | `INSECT` | 25 | Gazers, wyrms, scorpions, spiders, snakes |
| 9 | `SLIME` | 5 | Slimes, a serpent |
| 10 | `PLANT` | 2 | The mushroom men |
| 11 | `FISH` | 0 | |
| 12 | `ROCK` | 0 | |
| 13 | `ENCHANT` | 3 | Hellcats, a moonbeast |
| 14 | `DIETY` | 0 | |
| 15 | `STONE` | 19 | Walkers, guardians, ballistas |

Types 7, 11, 12 and 14 are on records below 385 alone. The set-up routine gives a creature
of type 5 the creature flags `0x41`, one of type 12 `0x40` and one of type 14 `0x01`, and a
creature of type 14 looks for a target although it has flag `0x01` (`004957e0`, Steam
`004ab0f0`).

The routines of spells and of strikes ask for the type; what comes of it is in
[combat](../../systems/combat/README.md) and [spells.md](../../systems/spells.md). What they single out:

- A spell that is told to damage only some creatures damages types 2, 4 and 7 in one case
  and types 2, 3, 4, 6 and 7 in the other (`0041d300`, `0041f7a0`).
- One of the things that a spell does takes only on types 0, 1, 8, 9 and 11 (`0041f1d0`).
- A strike asks whether the weapon is strong against the type, which an
  [item](item-table.md) says with one bit for each type (`00426d60`).
- A strike and a shot treat types 9 and 10 in one way and types 3 and 4 in another
  (`00424f00`, `00426d60`, `00428ba0`), and one routine of a strike sets types 2, 3, 4 and
  15 apart (`00425250`).

The Steam routines that ask are `00421ed0`, `00425050`, `0042a2a0`, `0042f340` and
`00430270`.

### What a creature does in a fight

A creature with a target and nothing under way picks what it does next (`00429dc0`, Steam
`00435ac0`). The ten bytes from 0x118 are the chances that it rolls for, each a number from
0 to 100 that a random 0 to 99 has to be below.

| Offset | The creature | Records |
|---|---|---|
| 0x118 | Strikes at all. With 0 it never goes for an attack: 21 records, heads and stones that only talk or cast. 100 on the others | 414 |
| 0x119 | Casts a spell of its sixteen at a target within 32768 units and no nearer than 3,072 ([some](#what-a-creature-does-in-a-fight) cast from nearer). The routine that picks one (`004194a0`) takes them at random and leaves out those the creature has too little left for | 147 |
| 0x11A | [Leaps](../../systems/creature-behaviour.md#leaping) at a target that is neither too near nor too far, when it walks or runs (`00497f80`, Steam `004b1470`): wolves, rats, spiders, scorpions, hounds | 38 |
| 0x11B | Casts the spell at 0x90, where the target is within the reach at 0x94 | 72 |
| 0x11C | Casts the spell at 0x92, where the target is within the reach at 0x12C | 14 |
| 0x11D | [Steals](../../systems/creature-behaviour.md#stealing) from a target within 1,664 units (`0042ac30`). What comes of it is settled when the animation is that far (`0042ad90`): from a player character the creature takes gold by its level, and may then run off. The nine thieves | 9 |
| 0x11E | Raises its shield, when it carries one | 276 |
| 0x11F | [Steps to one side](../../systems/creature-behaviour.md#steps-aside-and-back) while it waits after an attack, three times in four that it thinks of a step (`00429b80`, Steam `00426570`) | 351 |
| 0x120 | Steps back, the fourth time (the same) | 330 |
| 0x121 | [Takes to the air](../../systems/creature-behaviour.md#flying), once every 15 seconds, when it is on the ground and may do both: [flag `0x20000`](#the-flags-of-a-creature). In the air it comes down with the rest of the chance, where the ground is no farther than its flying height and 1,024 units (`00497f80`, Steam `004b1470`) | 22 |

The order is: stealing, the spell at 0x90, the spell at 0x92, a spell of the sixteen, the
shield, and an attack when nothing else was picked.

Some creatures have rules of their own in that routine, two by the number of their record
and the others by their body type. The Steam routine has the same tests with the same numbers.

- **Record 736, the Blessed Spirit**, picks no spell when its roll for one passes, and no
  distance counts. It goes through the player characters, takes the one that is alive and
  well with the most hit points missing, makes that player its target and casts spell 4,
  which heals. When nobody is hurt it casts nothing.
- **Record 744, the Demonic Entity**, casts a spell of its sixteen at any distance within
  32768, but at a target nearer than 2,048 units only one time in two.
- **Body types 37, 52, 69, 74, 83 and 124** cast one from 2,048 units on, where the others need
  3,072. **Body type 67**, Ikrella the Witch, casts one only between 1,536 and 5,192.
- **Body type 40**, the Swamp Fiend and Malokan, with a thrown weapon in its hand: nine times in
  ten it leaves out the test of its reach and the attack, and always while a wait of its own
  still runs (creature `+0x448`). One more test goes with it (`00511040`), which was not read.
- A creature of NPC number 104 whose target is no player character and nearer than 7,168
  units, and that picked nothing, steps aside (`00429b80`) and does not close in.

#### The resistances

The six at 0x4C are percentages against magic, fire, petrification, poison, ice and gas,
types 0 to 5. The set-up copies them to the creature (`00492b60`, to `+0x36e`), and a player
character gets its six from what it wears: the six of each [item](item-table.md) worn are
added type by type, each up to 100, shields left out (`004defe0`, `00492190`, `004922f0`).
The routine that is asked how much damage of a type a creature takes (`00418a10`, Steam
`0041ec60`) reads both the same way, which is what gives the order.

What passes it a type agrees: a weapon's hit effects (`00425250`) roll sleep, stun,
paralysis, fear, blindness and vines against type 2, and stone too (`0042b900`), poison and
disease against type 3, and freezing against type 4. A spell hurts by the type at the start
of its record (`0041cf30`). A player also gets 10 for a heraldry, by the type that the
heraldry's own line of text names (`00418900`, Steam `0041eb50`). So type 2 is what anything
that holds a creature is rolled against, and not stone alone.

The same routine does [more with the number](../../systems/combat/damage.md#area-damage): statuses add to it
or raise it, a caster's level takes from it, 100 or more leaves no damage, and the damage loses half
the percentage and a random share of the other half, the percentage counted as 95 at most. Record
659 takes no damage from a player character.

### The flags of a creature

| Flag | Meaning | 1.5C | Steam | Records |
|---|---|---|---|---|
| `0x08` | The creature never runs | `00497f80` | `004b1470` | 93 |
| `0x20` | It collides with nothing, and nothing with it | `0047dff0` | `00495510` | 31 |
| `0x40` | It is made and not shown | `0047dff0` | `00495510` | 3 |
| `0x100` | It starts in the air and flies | set-up | set-up | 35 |
| `0x200` | Something to ride: who is on it is drawn and moved with it. A horse and a mine trolley, both below 385 | `0043a030`, `0042b560`, `00495e70` | `00446970`, `00437370`, `004ab840` | 0 |
| `0x800` | It stays in the water | `00494400`, `00496ac0`, `00497f80` | `004a99b0`, `004ac530`, `004b1470` | 8 |
| `0x2000` | It goes in the water and out of it | `00494400`, `00497f80` | `004a99b0`, `004b1470` | 5 |
| `0x4000` | Its own attacks push nobody | `00426890` | `00425d20` | 24 |
| `0x8000` | It [hunts](../../systems/creature-behaviour.md#noticing) the player wherever that is | `004957e0`, `00497f80` | `004ab0f0`, `004b1470` | 74 |
| `0x10000` | A raft: ridden as with `0x200`, and whoever boards it is not set on its back. One record, below 385 | `0042b2d0`, `0042b390`, `0042b560`, `00495e70`, `0050a750` | `00437110`, `004371c0`, `00437370`, `004ab840` | 0 |
| `0x20000` | It both walks and flies, and changes by the chance at 0x121 | set-up | set-up | 23 |
| `0x40000` | A flyer that keeps its flying height over the ground while it has a target. Without the flag it keeps that height only while it has none | set-up | set-up | 58 |
| `0x80000` | It can [hide in the ground](../../systems/monsters-and-items.md#a-monster) | `0049c220`, `00464540` | `004ae200`, `0047a870` | 4 |
| `0x100000` | It is exempt from the scaling with the difficulty setting, and gets the creature flags `0x10000001`. Ten records, all below 385 | set-up | set-up | 0 |
| `0x400000` | It stays: one that the overworld spawned is not taken away when the player is far, and its entry in the [list of the overworld](../terrain.md) keeps flag `0x20` | set-up, `00530350` | set-up, `00562150` | 160 |
| `0x800000` | A bystander: no creature takes it for a target, and an encounter counts it apart from those that fight. In the Steam release a player character that was sent to a creature also drops that order once it is near a bystander (`0052d5a0`, `0052d4d0`); nothing was found there that gives a player such an order but a message of the network | `00494f20`, `004637e0`, `00464540` | `004aa800`, `004799e0`, `0047a870` | 7 |

Set-up turns `0x20000` into the creature flag `0x200`, `0x40000` into `0x400` and `0x400000`
into `0x10000`, and those are what the frame routine tests.

Nothing reads `0x10`, which is on 16 records, spiders, scorpions, assassins and ninjas, nor
the bits `0x01`, `0x02`, `0x04`, `0x400`, `0x1000` and `0x200000`, which are on records
below 385 alone. No other bit is set in either release.

### What nothing reads

The routines of both executables that hold the pointer of a record were listed in three
ways: by following the pointer through the registers and the stack in the disassembly, by
searching the decompiled code of every routine for the creature table and the loader, and
by reading each use of a pointer that walks the creature table. The fields below came up in
none of them, in either release, but for the two at 0x84 and 0x86, which are read and not
used.

| Offset | Type | In the file |
|---|---|---|
| 0x1E | u16 | 0 in every record from 385 on; 1, 2, 4 or 12 on 86 below |
| 0x22 | u16 | 50 in every record from 385 on |
| 0x38 | u16 | 0 to 12, and higher on the stronger kinds. Likely a level of the other settings: the level that the Steam release shows is the count of the hit point roll |
| 0x3A | u16 | 2, 5 or 10 on five records |
| 0x58 | 10 × u16 | The fifth is 25 to 75 on 68 records, most of them casters. The others are 0 from 385 on, and percentages below: likely ten more resistances of the other settings |
| 0x78 | u16 | 500 on 232 records, most of them people, and 1000, 2000, 5000 or 20000 on the others |
| 0x80 | u16 | 1 on 310 records and 3 on 100, casters and trolls among them |
| 0x84, 0x86 | 2 × i16 | 0 in every record from 385 on. The Collector's Edition fetches the first when a script puts the creature in [mode](../../systems/creature-behaviour.md#the-modes-of-a-creature) 8 and the second for mode 9, and drops the number (`004c8f30`, called by `004c8f70` alone); the Steam release does not fetch it (`004e4280`) |
| 0x88 | i16 | −1 on 31 records below 385 |
| 0x8C | u16 | 1280 on the two fish |
| 0x8E | u16 | 1 to 5 on 60 records below 385 |

The other bytes are 0 in every record of both releases: 0x3C to 0x4B, 0xA6 and 0xA7, 0xB6
to 0xBB, 0x122 to 0x127 and 0x134 to 0x13B.

### Changes in the Steam release

264 of the 819 shared records differ. The fields changed most often are the hit point roll
(216 records), the experience (236) and the roll of how many come at once (up to 37). Two
records are added at the end. The Steam routines read the same fields and test the same
flags as 1.5C's, but for the two at 0x84 and 0x86, which the Steam release does not fetch.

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

A group is a u8 count from 0 to 3, a u8 cooldown in seconds, a u16 that is 0 in the file and
holds the running cooldown in the game, and three u16 sound numbers, of which the first
`count` are set. The numbers refer to `MONSOUND.DAT`. [Audio](../../systems/audio.md#creatures)
says when each group is played. Groups 0 to 4 and 8 are the ones in common use, and what
plays group 8 is not decoded.

## MONSOUND.DAT

A text file listing every sound effect. `*` starts a comment that runs to the end of the
line. The first value is the maximum number of sounds, 742. Each following line is

```
number, "file name", sample rate, [R,]
```

and a line with the number −1 ends the list. Numbers run from 0 to 741 with no gaps. The
sample rate is 11025 or 22050. A sound with `R` is loaded with the list and kept when the
others are freed (`0051d150`, `0051db70`, `0051dcd0`); one without it is loaded when
something that names it is made (`0051dc40`). `SoundTable` reads the file, and leaves `R` out:
this engine keeps every sound in memory.

## D6PROP.DAT

One record per kind of prop: doors, chests, levers, furniture. The game keeps the records it
has loaded by their number, and the routine that makes a prop (1.5C `0050e7e0`, Steam
`00533980`, "the maker" below) reads most of the fields. The counts are of the Collector's
Edition.

| Offset | Type | Meaning | 1.5C | Steam |
|---|---|---|---|---|
| 0x00 | char[22] | Name. Replaced at load by the first 21 characters of the `pname.dat` entry with the same number | `0050de30` | `00531680` |
| 0x16 | i16 | Model, a number of the [model table](model-table.md). The game refuses a prop whose number is not below the number of models | the maker, `00511790` | the maker, `00533420` |
| 0x18 | i16 | A second model, loaded as well when above 0 and [shown in place of the first](../../systems/prop-animation.md#the-second-model) once the prop is broken or switched on. Nine records of the Collector's Edition and seven of the Steam release have one | the maker | the maker, `00474540` |
| 0x1A | i16 | 1 on 26 records of the Collector's Edition and 33 of the Steam release, trees, spires of rock and a rope bridge among them: the game makes their objects of type `0x12`, not 2. Nothing that draws a prop was found to read the type | the maker | the maker |
| 0x20 | u32 | Flags: [below](#the-flags-of-a-prop) | | |
| 0x24 | float | Radius, in world units. Mostly a power of two such as 512, 1024 or 8192 | the maker | the maker |
| 0x28 | float | Height, the same kind of value; the cylinder that creatures collide with is twice as high. From the two the game makes the bounding sphere an object has until its bounds are computed from its model's vertices ([model-drawing.md](../../systems/model-drawing.md#the-lights-of-an-object)) | the maker | the maker |
| 0x2C | float | 0 in every record. Above 0 it would keep the prop from being set down on the ground; two more routines compare it with 0 | the maker, `0042b600`, `00540ca0` | the maker, `00577770` |
| 0x32 | i16 | How the prop breaks, 0 for a prop that does not: the entry of a table of the executables that names an [effect](../../systems/effects/launching.md#props-and-places) and a sound. Entry 1 is effect 113 with sound 585, entry 2 the sound alone. 1 on the four records that break | `0053b420` | `0056e610` |
| 0x34 | i16 | Sound, a number of [`MONSOUND.DAT`](#monsounddat), 0 for none: played when the prop [opens](../../systems/scene-logic.md#traps) or is [switched](../../systems/scene-logic.md#switches), unless the switch names a sound of its own. 89 records: 520 on locks, 521 on levers, 522 on chests, 601 on fires, 588 on water, 408 and 410 on blades | the maker, `00454670`, `004575d0`, `0053b860`, `0053be80` | the maker, `004691e0`, `0046f3f0`, `0056eaa0`, `0056f0b0` |
| 0x38 | i32 | Above 0, the sound plays for as long as the prop is there and is heard up to this far, in world units (`00454540`). 2048 on the torches, up to 32000; 32 records, each with a sound | the maker | the maker |
| 0x3C | i16 | Above 0, an [emitter](prop-lights.md#the-emitter-of-a-kind) by its number: what streams from the prop, such as a torch's flame. Some [lights of props](prop-lights.md#with-an-emitter) are made only with one | the maker | the maker |

Nothing reads the bytes at 0x1C to 0x1F, 0x30 and 0x31, 0x36 and 0x37, and 0x3E and 0x3F,
and they are 0 in every record of both releases.

### The flags of a prop

| Flag | Meaning | 1.5C | Steam | Records |
|---|---|---|---|---|
| `0x01` | The prop is one to work, a switch, a lock, a lever or a door: using it or dealing with its trap [switches](../../systems/scene-logic.md#switches) it | `00443640`, `00461500`, `0053c130`, `0053c3a0` | `00453920`, `00477e00`, `0056f390`, `0056f620` | 91 |
| `0x02` | The values at 0x24 and 0x28 are its radius and height, 512 each otherwise | the maker | the maker | 560 |
| `0x04` | A creature can [use](../../systems/scene-logic.md#using-a-prop) the prop | `00417b50`, `00439b60`, the maker | `0041d900`, `00446520`, `005306e0`, the maker | 132 |
| `0x08` | The box that the prop collides by reaches 1024 units further down | `004d3be0` | `004f01a0` | 72 |
| `0x10` | It is a container, which [opens](../../systems/scene-logic.md#traps) for good | `00417b50`, `00455840`, `00461500`, `005127f0`, `0053c130`, the maker | `0041d900`, `00469ed0`, `00477e00`, `005306e0`, `00536150`, `0056f390`, the maker | 16 |
| `0x20` | The prop is [set down on the ground](../level.md#props) when it is placed in the open | the maker | the maker | 207 |
| `0x40` | It casts no shadow: its model is loaded without the geometry of one. Every prop of the levels has the flag | the maker | the maker | 371 |
| `0x80` | It has a path map of its own, a file `PathMap\M…Y…S….PTH` that says where creatures can walk on it. Buildings and bridges | the maker, `00511790` | the maker, `00533420` | 52 |
| `0x100` | The box that it collides by reaches 4096 units further down | the maker, `004d3be0` | the maker, `004f01a0` | 60 |
| `0x200` | Where its path map is computed, the cells that are blocked are widened | `00511790` | `00533420` | 15 |
| `0x800` | Creatures [collide](../../systems/creature-behaviour.md#collisions) with a cylinder around the prop instead of with its triangles | `004d1a50` | `004edc20` | 78 |
| `0x1000` | A [ladder](../../systems/player-movement.md#ladders) | `00443640`, `00461500` | `00453920`, `00477e00` | 3 |
| `0x4000` | The prop [breaks](../../systems/prop-animation.md#a-prop-that-breaks) when the player strikes it or uses it. Two crates and two barrels | `00417b50`, `0042a640`, `0042a6f0`, `00443aa0`, `00461500` | `0041d900`, `004363b0`, `00436490`, `0044bde0`, `00477e00`, `005306e0` | 4 |
| `0x8000` | A fountain: using it gives one of up to twelve changes. The Fountain of the Naga | `00460840` | `00476b30` | 1 |
| `0x10000` | Tested by one routine; on no record | `005419f0` | `00575b10` | 0 |
| `0x40000` | The prop [starts switched off](../level.md#props) and is not drawn until something switches it on | the maker | the maker | 13 |
| `0x80000` | Nothing collides with it | the maker | the maker | 150 |
| `0x100000` | The prop is made by other routines. One record, which nothing places | the maker | the maker | 1 |
| `0x200000` | Its model is made [without animations](../../systems/prop-animation.md#a-new-prop) | the maker | the maker | 11 |
| `0x400000` | A door that moves does not count the prop as in its way (`00452400`). The Torchpole | the maker | the maker | 1 |
| `0x800000` | What state the prop is in is kept when its part of the world is unloaded, and in a saved game. Gates, portcullises, wards | `005310e0`, `00531460` | `00562d70`, `005631b0` | 15 |
| `0x2000000` | On one of the 13 that start switched off: the prop is set on the ground and raised to a height the game computes (`0048f760`) where that is higher | the maker | the maker | 1 |
| `0x8000000` | Creatures may be spawned within its bounds, where its path map leaves room. The largest buildings | `00463a80`, `00463bb0` | `00479c50`, `00479d80` | 9 |

The routine that draws the map (`00461500`, Steam `00477e00`) marks only the props with `0x01`,
`0x10`, `0x1000` or `0x4000`, in three colours: one for a container or a prop that breaks, one
for a prop to work, and one for a ladder.

Two more are read by the routine that uses a prop (`00443640`, Steam `00453920`), and are
not imported. `0x4000000`, on the Fireplace, the Campfire and the Firestone, has the
player [rest](segment-table.md#the-random-encounters) there. `0x1000000`, on the Moon
Bridge, has the routine call two more or show a message (`0044c3a0`, `004ad150`), which
were not followed. No other bit is set in either release.

The 11 records the Steam release adds are placeholders, named `DLII MON TEST`: their models
are creatures the release has no files for.

## Files nothing reads

`D6ITEM.DAT` (284-byte records in the shape above, 858 of them) and `D6HELM.DAT` are not
referenced by either executable. `D6ITEM.DAT` holds an older item list whose numbering does
not match the one the game uses.
