# Saved games

A saved game is one file: `save/gameNN.sav` in the Collector's Edition, where the player picks
a slot, and `save/<name>.svg` in the Steam release, which makes the name up. The two releases
write the same parts in the same order, with a few that differ in size, and neither reads the
other's. Every number is little-endian, texts are in the game's code page, and nothing is
compressed or signed.

Where two sizes or addresses stand together, the first is the Collector's Edition's.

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
| 0x20 | i32 | Its size |
| 0x24 | 8 × i32 | Whether each of the eight places for members is taken |
| 0x44 | 8 × i32 | Offset of the [member](#a-member) in each |

The header is 100 bytes. The parts follow it without a gap, in the order of the sections
below, and the last member ends the file.

## Title, party and screenshot

This is what the list of saved games shows.

| Type | Meaning |
|---|---|
| char[0x50] | Title. In 1.5C the player types it; Steam puts the place, the name of the member and its level together (`00505430`) |
| char[0x40] | Date and time of saving, spelled out in the game's language |
| i32 | 1 for a network game |
| i32 | Members in the party |
| 52 bytes each | char[0x20] name, then five i32: place, level, race, gender, condition |
| i32, i32 | Width and height of the screenshot |
| pixels | Rows from the top. 1.5C: 64 × 64, u16 in 5-6-5 bits. Steam: 256 × 256, four bytes: blue, green, red and one that means nothing |

The screenshot is the screen as it was, made smaller without smoothing (`0052cb10`, `00550b20`).

## The archive

While it runs, the game keeps the state of what the party has left behind in files of its own
folder: one for each segment and one for the world. A saved game holds a copy of them, and
loading one first writes the archive to `RESTARCH.$$$` and unpacks it into those files.

The header is 0x50C or 0x554 bytes. Offsets count from the start of the archive.

| Offset | Type | Meaning |
|---|---|---|
| 0x000 | i32 | Version, as that of the file |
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

1. **`D6WORLD.DAT`**, 19,656 bytes: from the state of the game below, the parts marked with a
   star, in the same order.
2. **The objects of the overworld**: `D6SEGnn.LST` and `D6SEGnn.NFO`, the game's own copy of
   [the placed objects](terrain.md#scenery-terrdataobj). Only there once the party has been
   on the overworld and something of it was written.
3. **The segments**: [`D6SEGnn.GAM`](#the-state-of-a-segment) of each that the party has been
   in, the one it stands in included.
4. **The fog maps** (`00462e20`, `00478e80`): i32 count, that many i32 sizes, then for each
   char[0x20] name and the bytes. They are `maps/spokeNNN.map` or `.fow`, what the player has
   seen of each segment's map. 64 at the most.
5. **`ROSTER.DAT`**, the characters that the player has made. Unpacking writes it as
   `ROSTER.SAV`, and nothing opens that file.

## The state of a segment

The game writes this file when the party leaves the segment (`004442f0`, `00452730`) and into
a saved game, and reads it when the party comes back. The overworld, segment 0 in 1.5C and 0
to 3 in Steam, has no objects, creatures, scripts or conversation in it.

The header is 27 × i32: an offset and a count for each part.

| Header | Part | One record |
|---|---|---|
| 6, 7 | Objects (`00512b60`, `00536490`) | See below |
| 8, 9 | One i32, always 0 | |
| 12, 13 | Creatures (`005141d0`, `00537af0`) | See below |
| 10, 11 | Scripts (`005134e0`, `00536dd0`) | See below |
| 26 | The conversation that is going on (`00513e90`, `005377b0`) | |
| 4, 5 | Doors that events move (`00455990`, `0046a030`) | 20 bytes: number, height, and how it moves |
| 0, 1 | Switches that are not as at the start (`005126d0`, `00536030`) | i32 number of the prop, i32 its state |
| 2, 3 | Props with a trap that are not as at the start (`005127f0`, `00536150`) | i32 number of the prop, i16 state, u8 its lock is open, u8 its trap is gone |
| 16, 17 | Triggers | i32 number, i16, 3 × u8, and its 32 arguments, i32 each |
| 18, 19 | Areas | i32 number, i16, 3 × u8 |
| 20, 21 | Specials | i32 number, i16, 3 × u8 |
| 22, 23 | Switches | i32 number, i16, 3 × u8, i16 |
| 24, 25 | Traps | i32 number, then of [the record](tables/scene-tables.md) the effects, the effect picked, the status, the state, how often the trap has gone off, and the 6 bytes at 22 |
| 14, 15 | Settings and the queue of events | See below |

The parts stand in the file in the order of this table. The five
[tables of the scene](tables/scene-tables.md) begin with their count again, and hold for every record
what the game changes of it as it runs (`00515020`, `00538860`).

**Objects.** i32 number of the next one, i32 how many there are, i32, 16 × i32 where each
level's objects begin, 4,336 × u32 what each number stands for, and then a record for each
object:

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

After them come i32 count and as many records of 0x24 bytes: the objects that
[an event moves](../systems/event-instructions.md#objects-that-move).

**Creatures.** Up to 32 pairs of numbers as i32 count, 32 × i32 and 32 × i32. The rest is not
there for the overworld: i32 the number after the last one, and for each creature its number,
its position and turn, its copy of the [monster record](tables/data-tables.md) (0xC8 or 0x1E0 bytes),
its [statuses](../systems/statuses.md) (0x78 or 0x120), the block of numbers that a member has
too (0x12C or 0x160), its timers, and where it is on its way. An i16 that is not −1 has 0x12
bytes after it: the creatures that go together with it.

**Scripts.** i32 count, 128 × i32 which script is whose, and for each everything that
[an NPC script](../systems/npc-scripts.md#what-a-saved-game-has) has: the stock of a trader in
[records of an item](tables/item-table.md#item-instances) with a price each, flags, timers, the queue
of actions with their arguments, and the handlers.

**Settings.** i32 number of the segment; the switch and the four numbers of the
[random encounters](tables/segment-table.md#the-random-encounters); 8 × i32; the direction and the
place of the four [chessmen](../systems/event-instructions.md#the-chessmen); i32 count and 32
× 32 bytes of beams; the eight places of the segment that
[hold an item](../systems/event-instructions.md#items); the 16
[spawners](../systems/event-instructions.md#spawners) of 0x90 bytes; and in a level i32, 256 ×
i32 objects and 256 × i32 the time each has left.

**The queue of events.** i32 first event and i32 first free place, −1 for none; 128 × i16 and
128 × i16, the place before and the place after each; then along the queue i32 place, 0x1C
bytes of the event and i32 the trigger that it is of.

## The state of the game

| Type | Meaning |
|---|---|
| i32 | Segment |
| 3 floats | Position of the member that is played. On the overworld the middle of the block that it is in, with a height of 0 |
| i32 | Members in the party |
| 8 × i32 | Places of the members, in the order of the party |
| 8 × i32 | Whether each place is taken |
| 8 × i32 | Set when a member has moved or acted. Nothing reads it |
| 8 × i32 | Always 0 |
| 8 × i32 | The leader of each group |
| 8 × i32 | What each member is doing |
| 2 × 8 × i32 | Two numbers that go with it, such as the item in use |
| 8 × 2 × i16 | **1.5C only.** The items of the quick keys, 1 to 8 (`00443e00`): place in the pack, −1 for an empty key, and number. A key is empty too once its place has another item or none. Steam has them in [the sheet](#the-sheet) |
| 8 × i32 | The object that each member has open, such as a chest |
| 8 × i32 | Experience on its way to each member |
| 8 × i32 | The leader that each member follows |
| 3 × i32 | The member that is played: at the start, now, and as the camera has it |
| 8 × 3 floats | The view of each member: tilt, 0, turn |
| i32 | 1 |
| 5 × 8 × i32 | Four numbers that the computers of a network game tell each other, and one that is 0 |
| 8 × 12 bytes | An item that each member is about to use |
| i32 | [Whether healing has stopped](../systems/event-instructions.md#a-player), as in the last fight |
| i32 ★ | The clock, in seconds of the game's time (`00540b10`): 86,400 to a day |
| i32 ★ | Milliseconds before another talk or random encounter may begin |
| 160 × i16 ★ | The condition of each NPC by its number, 3 and up for a dead one |
| 160 × u32 ★ | [`mbits`](../systems/npc-scripts.md#state-a-script-can-read-and-write) of each NPC |
| 64 × 256 × u8 ★ | [State flags](../systems/scene-logic.md) of each segment |
| 32 × i32 ★ | `wtimer`, in milliseconds |
| 256 × i32 ★ | `globalflag` |
| 64 × 40 bytes | [The encounter table of each level](tables/encounter-table.md#the-table-of-a-place) |
| 64 × i32, 64 × 3 floats, 8 × i32, 8 × 3 floats ★ | Always 0: no routine writes them |
| i32 | Fountains |
| 32 bytes each | What drinking from each of them has done (`005163f0`, `00539ee0`) |

## A member

Each stands at the offset that the header gives. A position is in world units, and of a turn
the second number is the heading, 1024 to a full turn. It is not kept below one.

| Type | Meaning |
|---|---|
| 0x8094 or 0xBABE | [The sheet](#the-sheet) |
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
| i16 | Not −1 for a member that others go along with: 0x12 more bytes say who |
| i16, i16, i32 | Water it stands in; the state of its body |
| 3 floats, i32 | |

### The sheet

Everything that belongs to the character itself. The offsets that have been read:

| 1.5C | Steam | Type | Meaning |
|---|---|---|---|
| 0x08 | 0x08 | char[0x20] | Name |
| 0x28 | 0x28 | i16 | Gender: 0 male, 1 female |
| 0x2A | 0x2A | i16 | [Race](tables/character-tables.md) |
| 0x2E | 0x2E | 5 × i8 | Classes in the order taken, negative until the quest for it is done |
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
| 0x7C8 | not read | i32, i32 | How tired [mending](../systems/inventory.md#mending) has made the player, and the milliseconds towards the next point that goes off |
| 0x7D0 | not read | i32, i32 | The same for [identifying](../systems/inventory.md#identifying) |
| 0x844 | 0x85E | records | The pack: 256 places of 20 bytes, or 405 of 48. See [an item](tables/item-table.md#item-instances) |
| | 0x550E | 24 × 3 × i32 | The quick slots, two rows of twelve: 1 for one with an item, the place in the pack, and the number of the item. The place is −1 once the item is gone, and the slot waits for another of the same number (`004f9530`, `004f95a0`) |

[Character growth](../systems/character-growth.md) says what these numbers do.

## What is read back

- **The clock, the flags and the timers** come back, twice: from `D6WORLD.DAT` and then from
  the state.
- **The encounter tables** come back only for [segments 45 and
  49](tables/encounter-table.md#the-table-of-a-place).
- **On the overworld** the members are put inside the blocks that are loaded around the
  position of the state (`00532640`).
- **A network game** takes from the state no more than the world needs. The members' own
  numbers wait until the player whose they are joins.

### What the other players of a network game lose

The host alone writes the file, on its own computer. Two things of the other players are not,
or not always, in it:

| | 1.5C | Steam |
|---|---|---|
| What a player has seen of the maps | Lost | Lost |
| What is on a player's quick keys | Lost | Kept |

- **The maps** are files in the folder of each player's own copy of the game, and only the
  host's go into the archive. Every new session, joined or hosted, begins with deleting them
  (`00448960` and `004631f0`, `0045a510` and `00479270`), and only the host has a file to get
  them back from.
- **The quick keys** of 1.5C are eight pairs of numbers of the running program (`00a03280`)
  and not of a member, so the file has the host's. A session begins with emptying them
  (`004dbc50`). In Steam they are part of the sheet, in rows of twelve records of 12 bytes
  from +0x550E, and before it writes the file the host asks each player for the whole sheet
  and waits for it (`0050b690`, `004ba2c0`, `004b8070`).

A player of 1.5C has seen both happen. For Steam this is read from the code only.

### The maps

`maps/spokeNNN.map` or `.fow` is i32 count of maps, 8 × i32 offset of each, and for each map
i32 number, i32 bytes in a row, i32 rows and the rows (`00462730`, `00478510`). The overworld
is two maps:

| | 1.5C | Steam |
|---|---|---|
| A cell | 1 bit, set once it was seen | 1 byte: 254 while it was never seen, and else 0 to 2 for the most part |
| The first map | 192 × 384 cells | 256 × 512 |
| The second | 1024 × 1024 | 1024 × 1024 |
| Both | 140 KB, a third of a saved game | 1.2 MB, two thirds of it |

1.5C uncovers what lies on the lines from the member along its view up to the first wall
(`00466190`).

### Versions

The Collector's Edition reads version 150 alone, and Steam 200 and 201. For a file of version
200 Steam empties the experience not turned into skill points and two rows of twelve quick
keys in the sheet (`0053cec0`), which that version must have held other things in. Both still
ask for versions 130 and 560 further on, after they have refused every file that has them.

## What was checked, and what was not

- **Steam**: three files that the game wrote are read to the last byte, and every offset in
  their headers is where the reader stands. The level, the most hit points and the most mana
  in them are those that `odl::rules::steam` works out, and their items are ones that the item
  table has. All three are of one character of level 1 or 2, a Rogue, on the overworld. Five of
  its quick slots are filled, four with an item of the pack and one that waits.
- **The Collector's Edition**: one file, read to the last byte in the same way, by a reader
  that was made from the code alone. The most hit points in it are those that
  `odl::rules::collectors` works out. It is of one new character on the overworld, with nothing
  on the quick keys.
- **The parts of a level**, which are its objects, creatures, scripts and conversation, come
  from the code of both releases alone: no file with one was at hand.

## Open points

- The 40 or so fields without a meaning in the tables above, and most of the 0x4000 bytes of a
  sheet that follow the pack.
- Whether the Steam release still opens a file of version 200. No such file was at hand.

## What the code here does

The reader refuses a file with a version it does not know, with a part that is not where the
header says, or with a byte left over. It gives out the title, the party, the screenshot, the
flags and timers of the world, which segments the party has been in and how much each holds,
the quick keys of 1.5C, and what is known of each member. Of version 200 it gives no quick slots
and no experience that is not turned into skill points, as Steam. The engine saves in [a format of its own](engine-saves.md),
which such a file can be loaded into.
