# Saved games

A saved game is one file. In the Collector's Edition the player picks a slot, and the file is `save/gameNN.sav`. Steam
makes up a name for it, and the file is `save/<name>.svg`.

Both versions write the same parts in the same order, although a few parts differ in size. Neither version reads the
other's files. Every number is little-endian, texts are in the game's code page, and nothing is compressed or signed.

Where two sizes or addresses are given together, the first is that of the Collector's Edition.

| Part | 1.5C | Steam |
|---|---|---|
| Writes a saved game | `00516dc0` | `0053c540` |
| Reads one into a game alone | `005177e0` | `0053cec0` |
| Reads one as the host of a network game | `00518aa0` | `0053afa0` |
| Reads the title, the party and the screenshot for the list | `00516230` | |
| Packs the state files into the archive | `00516450` | `0053bfc0` |
| Unpacks them | `00516980` | `00539f40` |
| Writes the state file of a segment | `00515f20` | `00539790` |
| Reads it back | `00515fd0` | `00539840` |
| Writes the state file of the world | `00518150` | `0053a490` |

`SavedGame::parse` in `engine/formats` reads both, and `dltool save <file>
[screenshot.tga]` prints what it finds.

## The file

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | i32 | Version: 150, or 201. Steam also reads [version 200](#versions) |
| 0x04 | 2 × i32 | Always 0: no routine gives them another value |
| 0x0C | i32 | Offset of the [title](#title-party-and-screenshot) |
| 0x10 | i32 | Offset of the [state](#the-state-of-the-game) |
| 0x14 | 2 × i32 | 0 |
| 0x1C | i32 | Offset of the [archive](#the-archive) |
| 0x20 | i32 | Size of the archive |
| 0x24 | 8 × i32 | Whether each of the eight places for members is taken |
| 0x44 | 8 × i32 | Offset of the [member](#a-member) in each place |

The header is 100 bytes. The parts follow it without a gap, in the order of the sections below. The file ends with the
last member.

## Title, party and screenshot

This is what the list of saved games shows.

| Type | Meaning |
|---|---|
| char[0x50] | Title. In 1.5C the player types it. Steam makes it from the place, the name of the member and the member's level (`00505430`) |
| char[0x40] | Date and time of saving, spelled out in the game's language |
| i32 | 1 for a network game |
| i32 | Members in the party |
| 52 bytes each | char[0x20] name, then five i32: place, level, race, gender, condition |
| i32, i32 | Width and height of the screenshot |
| pixels | Rows from the top. 1.5C: 64 × 64, u16 in 5-6-5 bits. Steam: 256 × 256, four bytes: blue, green, red and an unused byte |

The screenshot is the screen as it was at that moment, scaled down without smoothing (`0052cb10`, `00550b20`).

## The archive

While the game runs, it keeps the state of the places that the party has left in files in its own folder: one file for
each segment and one for the world. A saved game holds a copy of these files, which is the archive. To load a saved
game, the game first writes the archive to `RESTARCH.$$$` and unpacks it into those files.

The header is 0x50C or 0x554 bytes. Offsets count from the start of the archive.

| Offset | Type | Meaning |
|---|---|---|
| 0x000 | i32 | Version, the same as that of the file |
| 0x004 | 2 × i32 | Always 0 |
| 0x00C | i32 | Offset of the fog maps |
| 0x010 | i32, i32 | Offset and size of `ROSTER.DAT` |
| 0x018 | i32, i32 | Offset and size of `D6WORLD.DAT` |
| 0x020 | 64 × i32 | Whether each segment has a state file |
| 0x120 | 64 × i32 | Offsets of them |
| 0x220 | 64 × i32 | Sizes of them |
| 0x320 | n × i32 | Whether each file of the overworld's objects is there: 2 files, or 4 |
| 0x328, 0x340 | n × i32 | Offsets of them |
| 0x330, 0x360 | n × i32 | Sizes of them |

The contents, in this order:

1. **`D6WORLD.DAT`**, 19,656 bytes: the parts of [the state of the game](#the-state-of-the-game) that are marked with a
   star, in the same order.
2. **The objects of the overworld**: `D6SEGnn.LST` and `D6SEGnn.NFO`, the game's own copy of
   [the placed objects](terrain.md#scenery-terrdataobj). They are only there once the party has been on the overworld
   and something of it was written.
3. **The segments**: the [`D6SEGnn.GAM`](#the-state-of-a-segment) file of each segment that the party has been in,
   including the segment it is in now.
4. **The fog maps** (`00462e20`, `00478e80`): an i32 count, that many i32 sizes, then for each map a char[0x20] name and
   the bytes. These are the files `maps/spokeNNN.map` or `.fow`, which hold what the player has seen of each segment's
   map. There are 64 at the most.
5. **`ROSTER.DAT`**, the characters that the player has made. Unpacking writes it as `ROSTER.SAV`, and nothing opens
   that file.

## The state of a segment

The game writes this file when the party leaves the segment (`004442f0`, `00452730`) and when it saves a game. It reads
the file when the party comes back. The overworld (segment 0 in 1.5C, segments 0 to 3 in Steam) has no objects,
creatures, scripts or conversation in this file.

The header is 27 × i32: an offset and a count for each part.

| Header | Part | One record |
|---|---|---|
| 6, 7 | Objects (`00512b60`, `00536490`) | See below |
| 8, 9 | One i32, always 0 | |
| 12, 13 | Creatures (`005141d0`, `00537af0`) | See below |
| 10, 11 | Scripts (`005134e0`, `00536dd0`) | See below |
| 26 | The conversation that is going on (`00513e90`, `005377b0`) | |
| 4, 5 | Doors that events move (`00455990`, `0046a030`) | 20 bytes: number, height, and how it moves |
| 0, 1 | Switches that have changed since the start (`005126d0`, `00536030`) | i32 number of the prop, i32 its state |
| 2, 3 | Props with a trap that have changed since the start (`005127f0`, `00536150`) | i32 number of the prop, i16 state, u8 whether its lock is open, u8 whether its trap is gone |
| 16, 17 | Triggers | i32 number, i16, 3 × u8, and its 32 arguments, i32 each |
| 18, 19 | Areas | i32 number, i16, 3 × u8 |
| 20, 21 | Specials | i32 number, i16, 3 × u8 |
| 22, 23 | Switches | i32 number, i16, 3 × u8, i16 |
| 24, 25 | Traps | i32 number, then these fields of [the record](tables/scene-tables.md): the effects, the effect picked, the status, the state, how often the trap has gone off, and the 6 bytes at 22 |
| 14, 15 | Settings and the queue of events | See below |

The parts are in the file in the order of this table. The five [tables of the scene](tables/scene-tables.md) begin with
their count again. For every record they hold what the game changes in it while it runs (`00515020`, `00538860`).

**Objects.** The part begins with:

- i32, the number of the next object;
- i32, how many objects there are;
- an i32;
- 16 × i32, where the objects of each level begin;
- 4,336 × u32, what each number stands for.

Then comes a record for each object:

| Type | Meaning |
|---|---|
| i32 | Number |
| u32 | What it stands for: kind and number |
| u8 | `I` for an item, `P` for a prop |
| 2 × 3 floats | Position, turn |
| i32 | State of a prop |
| u8, u8 | State of its lock or its light |
| 3 floats | |
| 4 × u8 | Flags of the object, one each |
| u8, u8 | What it does by itself |
| i32 | Whether what lies in it follows, and then 0xA8 bytes of it |

After the records come an i32 count and that many records of 0x24 bytes. These are the objects that
[an event moves](../systems/event-instructions.md#objects-that-move).

**Creatures.** The part begins with up to 32 pairs of numbers, stored as an i32 count, 32 × i32 and 32 × i32. The rest
is not there for the overworld. It is an i32, the number after the last creature, and then for each creature:

- its number, position and turn;
- its copy of the [monster record](tables/data-tables.md) (0xC8 or 0x1E0 bytes);
- its [statuses](../systems/statuses.md) (0x78 or 0x120);
- the block of numbers that a member has too (0x12C or 0x160);
- its timers, and where it is on its way.

A creature also has an i16. If it is not −1, 0x12 bytes follow it: the creatures that go together with this creature.

**Scripts.** An i32 count, then 128 × i32 that say which script belongs to whom. Then, for each script, everything that
[an NPC script](../systems/npc-scripts.md#what-a-saved-game-stores) has:

- the stock of a trader, as [item records](tables/item-table.md#item-instances) with a price each;
- flags and timers;
- the queue of actions with their arguments;
- the handlers.

**Settings.** In this order:

- i32, the number of the segment;
- the switch and the four numbers of the [random encounters](tables/segment-table.md#the-random-encounters);
- 8 × i32;
- the direction and the place of the four [chessmen](../systems/event-instructions.md#the-chessmen);
- an i32 count and 32 × 32 bytes of beams;
- the eight places of the segment that [hold an item](../systems/event-instructions.md#items);
- the 16 [spawners](../systems/event-instructions.md#spawners) of 0x90 bytes;
- in a level, an i32, 256 × i32 objects and 256 × i32 for the time that each object has left.

**The queue of events.** In this order:

- i32 first event and i32 first free place, −1 for none;
- 128 × i16 and 128 × i16, the place before and the place after each place;
- then, for each entry along the queue, an i32 place, 0x1C bytes of the event and an i32 for the trigger that the event
  belongs to.

## The state of the game

| Type | Meaning |
|---|---|
| i32 | Segment |
| 3 floats | Position of the member that is played. On the overworld it is the middle of the block that the member is in, with a height of 0 |
| i32 | Members in the party |
| 8 × i32 | Places of the members, in the order of the party |
| 8 × i32 | Whether each place is taken |
| 8 × i32 | Set when a member has moved or acted. Nothing reads these values |
| 8 × i32 | Always 0 |
| 8 × i32 | The leader of each group |
| 8 × i32 | What each member is doing |
| 2 × 8 × i32 | Two numbers that go with what the member is doing, such as the item in use |
| 8 × 2 × i16 | **1.5C only.** The items of the quick keys, 1 to 8 (`00443e00`): the place in the pack (−1 for an empty key) and the number of the item. A key also counts as empty once its place holds another item or none. Steam has the quick keys in [the sheet](#the-character-sheet) |
| 8 × i32 | The object that each member has open, such as a chest |
| 8 × i32 | Experience on its way to each member |
| 8 × i32 | The leader that each member follows |
| 3 × i32 | The member that is played: the one at the start, the one now, and the one the camera follows |
| 8 × 3 floats | The view of each member: tilt, 0, turn |
| i32 | 1 |
| 5 × 8 × i32 | Four numbers that the computers of a network game tell each other, and one that is 0 |
| 8 × 12 bytes | An item that each member is about to use |
| i32 | [Whether healing has stopped](../systems/event-instructions.md#a-player), as in the last fight |
| i32 ★ | The clock, in seconds of the game's time (`00540b10`): 86,400 to a day |
| i32 ★ | Milliseconds before another talk or random encounter may begin |
| 160 × i16 ★ | The condition of each NPC by its number. 3 and up means dead |
| 160 × u32 ★ | [`mbits`](../systems/npc-scripts.md#state-a-script-can-read-and-write) of each NPC |
| 64 × 256 × u8 ★ | [State flags](../systems/scene-logic.md) of each segment |
| 32 × i32 ★ | `wtimer`, in milliseconds |
| 256 × i32 ★ | `globalflag` |
| 64 × 40 bytes | [The encounter table of each level](tables/encounter-table.md#which-table-a-place-has) |
| 64 × i32, 64 × 3 floats, 8 × i32, 8 × 3 floats ★ | Always 0: no routine writes them |
| i32 | Fountains |
| 32 bytes each | What drinking from each of them has done (`005163f0`, `00539ee0`) |

## A member

Each member starts at the offset that the header gives. A position is in world units. In a turn, the second number is
the heading, with 1024 to a full turn. The heading is not wrapped to stay below a full turn.

| Type | Meaning |
|---|---|
| 0x8094 or 0xBABE | [The sheet](#the-character-sheet) |
| 2 × 3 floats | Position, turn |
| 0x78 or 0x120 | [Statuses](../systems/statuses.md) |
| u32, i16, i32 | Flags of the creature |
| 3 floats | Position it was last safe at |
| 2 × i32 | The spell that was made ready last: place in the pack and number (`00439e30`, `0044df90`). A key of 1.5C makes it ready again (`00443e00`); nothing in Steam reads it |
| 2 × i32 | 0 |
| 0x12C or 0x160 | Numbers of the creature that change: its condition, what it is doing, whom it fights |
| 3 floats, i32 | Speed |
| 7 × i32 | Timers |
| u8, i16 | Who has damaged it; whom it talks with |
| i16 | Not −1 for a member that others go along with. Then 0x12 more bytes say who they are |
| i16, i16, i32 | Water it stands in; the state of its body |
| 3 floats, i32 | |

### The character sheet

The sheet holds everything that belongs to the character itself. These offsets are known:

| 1.5C | Steam | Type | Meaning |
|---|---|---|---|
| 0x08 | 0x08 | char[0x20] | Name |
| 0x28 | 0x28 | i16 | Gender: 0 male, 1 female |
| 0x2A | 0x2A | i16 | [Race](tables/character-tables.md) |
| 0x2E | 0x2E | 5 × i8 | Classes [by slot](../systems/character-growth.md#the-classes). A class is negative until its quest is done |
| 0x3D | 0x3D | u8 | Hand: 0 left, 1 right |
| 0x3E | 0x3E | 3 × u8 | [Skin, hair style and hair colour](../systems/monsters-and-items.md#the-looks-of-a-player-character), each from 0 |
| 0x41 | 0x41 | i16 | Condition: 0 well, 3 and up dead |
| 0x43 | 0x43 | 6 × 2 × i16 | Each attribute: with gear, and without |
| 0x5B | 0x5B | i16, i16 | Hit points, and the most |
| | 0x5F | i16, i16 | Mana, and the most |
| 0xA9 | 0xBB | i32 | Gold |
| 0xAD | 0xBF | i32 | Experience, all of it |
| | 0xC3 | i32 | Experience not turned into skill points yet |
| 0xB1 | 0xC7 | i32 | Points to spend: on everything in 1.5C, on skills in Steam |
| | 0xCB | i32 | Points for attributes |
| 0xB5 | 0xCF | i16 | Level |
| 0xEF | 0x109 | 64 × 2 × i32 | Each skill: level, and experience towards the next |
| 0x2EF | 0x309 | bits | Heraldries |
| 0x3A0 | 0x3BA | 256 bytes | Quests |
| 0x7C4 | 0x7DE | i32 | The [awards of Talendor](../systems/scene-logic.md#the-relics-of-talendor) that the character has had |
| 0x7C8 | not read | i32, i32 | How tired [mending](../systems/inventory.md#mending) has made the player, and the milliseconds towards the next point that goes off |
| 0x7D0 | not read | i32, i32 | The same for [identifying](../systems/inventory.md#identifying) |
| 0x844 | 0x85E | records | The pack: 256 places of 20 bytes, or 405 of 48. See [an item](tables/item-table.md#item-instances) |
| | 0x550E | 24 × 3 × i32 | The quick slots, two rows of twelve. Each has 1 if it has an item, the place of the item in the pack, and the number of the item. Once the item is gone, the place is −1 and the slot waits for another item with the same number (`004f9530`, `004f95a0`) |

[Character growth](../systems/character-growth.md) says what these numbers do.

## What loading restores

- **The clock, the flags and the timers** are restored twice: from `D6WORLD.DAT` and then from the state of the game.
- **The encounter tables** are restored only for [segments 45 and 49](tables/encounter-table.md#which-table-a-place-has).
- **On the overworld** the members are put inside the blocks that are loaded around the position in the state of the
  game (`00532640`).
- **A network game** takes from the state no more than the world needs. A member's own numbers wait until the player who
  owns that member joins.

### What the other players of a network game lose

Only the host writes the file, on the host's own computer. Two things that belong to the other players are not in it, or
not always:

| | 1.5C | Steam |
|---|---|---|
| What a player has seen of the maps | Lost | Lost |
| What is on a player's quick keys | Lost | Kept |

- **The maps** are files in the folder of each player's own copy of the game, and only the host's maps go into the
  archive. Every new session, joined or hosted, begins by deleting the maps (`00448960` and `004631f0`, `0045a510` and
  `00479270`). Only the host has a file to get them back from.
- **The quick keys** of 1.5C are eight pairs of numbers that belong to the running program (`00a03280`), not to a
  member. So the file has the host's quick keys. A session begins by emptying them (`004dbc50`). In Steam the quick keys
  are part of the sheet, in rows of twelve records of 12 bytes from +0x550E. Before the host writes the file, it asks
  each player for the whole sheet and waits for it (`0050b690`, `004ba2c0`, `004b8070`).

A player of 1.5C has seen both happen. For Steam this is read from the code only.

### The maps

`maps/spokeNNN.map` or `.fow` is i32 count of maps, 8 × i32 offset of each, and for each map
i32 number, i32 bytes in a row, i32 rows and the rows (`00462730`, `00478510`). The overworld
is two maps:

| | 1.5C | Steam |
|---|---|---|
| A cell | 1 bit, set once it was seen | 1 byte: 254 while the cell has never been seen, otherwise mostly 0 to 2 |
| The first map | 192 × 384 cells | 256 × 512 |
| The second | 1024 × 1024 | 1024 × 1024 |
| Both | 140 KB, a third of a saved game | 1.2 MB, two thirds of it |

1.5C uncovers the map along lines that run from the member in the direction of view, up to the first wall (`00466190`).

### Versions

The Collector's Edition reads only version 150. Steam reads versions 200 and 201. For a file of version 200, Steam
empties two things in the sheet: the experience that is not turned into skill points, and two rows of twelve quick keys
(`0053cec0`). Version 200 must have held other things there.

Further on, both versions still test for versions 130 and 560, although they have already refused every file that has
these versions.

## What was checked, and what was not

- **Steam**: the reader reads three files that the game wrote to the last byte, and every offset in their headers
  matches the place where the reader is. The level, the most hit points and the most mana in the files are the same as
  `odl::rules::steam` works out, and their items are all in the item table. All three files are of one character, a
  Rogue of level 1 or 2, on the overworld. Five of the character's quick slots are filled: four with an item of the
  pack, and one that waits for an item.
- **The Collector's Edition**: one file, read to the last byte in the same way, by a reader that was made from the code
  alone. The most hit points in it are the same as `odl::rules::collectors` works out. The file is of one new character
  on the overworld, with nothing on the quick keys.
- **The parts of a level** (its objects, creatures, scripts and conversation) are known only from the code of both
  versions. No file that has one was at hand.

## Open points

- What the 40 or so fields without a meaning in the tables above are, and what most of the 0x4000 bytes of a sheet after
  the pack are.
- Whether Steam still opens a file of version 200. No such file was at hand.

## What this engine does

The reader refuses a file with a version that it does not know, with a part that is not where the header says, or with a
byte left over. It gives out:

- the title, the party and the screenshot;
- the flags and timers of the world;
- which segments the party has been in, and how much each one holds;
- the quick keys of 1.5C;
- what is known of each member.

For a file of version 200 it gives no quick slots and no experience that is not turned into skill points, like Steam.

The engine saves in [a format of its own](engine-saves.md), and it can load a saved game of the original.
