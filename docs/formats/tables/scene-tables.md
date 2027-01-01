# Scene tables and event scripts

The game world is cut into *segments*: the overworld, or a group of levels loaded
together. The game log calls loading one `LOAD SEGMENT`. Each segment has a two-digit
number and six tables named after it, which hold everything in the segment that reacts to
the player. Two more files hold the scripts the tables call.

The files sit in the install root in the Collector's Edition and in `SceneData/` in the
Steam release. Both have all 64 slots of every table; 31 slots hold records (0, 4 to 12, 14
to 16, 32 and 34 to 50). How the game uses the tables is in
[../systems/scene-logic.md](../../systems/scene-logic.md).

| File | Record | Most records | Contents | Reader |
|---|---|---|---|---|
| `D6BOUNnn.DAT` | 38 bytes | 279 | Areas: boxes that report who is inside them | `SceneBounds` |
| `D6SPECnn.DAT` | 26 bytes | 127 | Specials: conditions tested every frame | `SceneSpecials` |
| `D6SWITnn.DAT` | 21 bytes | 254 | Switches: props the player turns on and off | `SceneSwitches` |
| `D6TRAPnn.DAT` | 36 bytes | 255 | Trap and treasure of props that open | `SceneTraps` |
| `D6TRIGnn.DAT` | 184 bytes | 511 | Triggers: calls of event scripts | `SceneTriggers` |
| `D6LINKnn.DAT` | 8 bytes | | Waypoint links; empty in every slot | none |
| `EVENTS.DCL`, `EVENTS.COD` | | 1024 events | Event scripts: declarations and code | `EventScripts` |

The readers parse every slot of both installs. The real-data test also checks that every
reference stays inside its segment: triggers named by areas, specials and switches, rings of
switches, event names, argument counts, and every event argument declared as a state flag,
switch, trigger or area.

## Common layout

Each table is an array of fixed-size records. Record 0 holds the record count in its first
four bytes; record `n` starts at `n × size`. The game reads the count and then seeks to each
record, so two things are harmless and occur in the shipped files:

- An empty table is often cut to its four count bytes.
- Thirteen files of the Collector's Edition and fourteen of the Steam release carry leftover
  bytes or whole records after the counted ones, and the rest of record 0 is not always
  zero.

A count above the limit in the table stops the game with an error (`MAX TRIGGERS EXCEEDED`
and the like).

### Values the tables share

- **State flags.** A segment has 256 flags of one byte each, kept for every segment at once.
  Flag 0 is an ordinary flag to the code, but nothing in the shipped data writes it; records
  that need no flag hold 0.
- **Level slot.** The levels of a segment are numbered from 1 in the order the segment
  loader loads them, up to 15 (see [segment-table.md](segment-table.md)). Terrain is −1 in
  areas and 0 in object ids.
- **Object id.** `level slot × 100000 + record number`, where the record number counts the
  records of that level's `.bol` file from 1 (see [level.md](../level.md#objects-bol)). The
  game also treats slot 16 as terrain. A number below 100000 names the object of that number
  among all that are loaded (`0050ddf0`): one of the
  [terrain](../terrain.md#placed-objects-terrdatalst) in segment 0, and one of the first level in any
  other, where one event of segment 49 names four creatures so.
- **Repeat mode.** 0 keeps the record active, 1 switches it off after it has acted once, 2
  lets it act once for each player character. For mode 2 the `active` byte is a mask with
  one bit per player character, set to `0x3F` when the segment loads.

## Areas: `D6BOUNnn.DAT`

| Offset | Type | Field | |
|---|---|---|---|
| 0 | i16 | state | Flag that follows the occupancy, used when there is no trigger |
| 2 | i16 | level | Level slot, or −1 for terrain |
| 4 | i16 | trigger | Above 0: trigger run for the creatures inside. −1 for none |
| 6 | u8 | active | The game skips the area while this is 0 |
| 7 | u8 | | 0 in the files; at run time, the player characters already inside |
| 8 | u8 | repeat | Repeat mode |
| 9 | u8 | watch | Who counts, see below |
| 10 | f32 × 3 | min | Low corner of the box |
| 22 | f32 × 3 | max | High corner |
| 34 | u32 | creature | Object id, for watch mode 4 |

The box is in world units. For a level it is measured from the level's origin, which the
game adds at load; for terrain it is in world coordinates. A point is inside when
`min ≤ p < max` on every axis. Two areas of segment 48 have `min.x` above `max.x` and can
never be occupied.

| Watch | Who counts |
|---|---|
| 0 | A player character. In segment 6 of the Steam release, only those of the player at this machine |
| 1 | A creature in slots 0 to 7, which are the player characters [as well](../../systems/scene-logic.md#areas) |
| 2 | Any creature |
| 3 | A creature in slot 8 or above |
| 4 | The one creature named by the object id |
| 5 | Any creature, including those flagged `0x10000000`, which the other modes skip |
| 6 | The whole party: occupied only while every player character is inside |

170 areas have neither trigger nor flag and are inactive. They exist to be tested by events
that take an area number.

## Specials: `D6SPECnn.DAT`

| Offset | Type | Field | |
|---|---|---|---|
| 0 | i16 | state | Flag that follows the condition, used when there is no trigger |
| 2 | i16 | level | Level slot of the objects named; the game does not read it |
| 4 | i16 | trigger | Above 0: trigger run when the condition holds |
| 6 | u8 | kind | Which condition |
| 7 | u8 | active | |
| 8 | u8 | | 0 |
| 9 | u8 | once | Switch the special off once the condition has held |
| 10 | u32 × 4 | values | Meaning depends on the kind |

| Kind | Condition |
|---|---|
| 1 | The game clock is between `values[0]` and `values[1]`; the window may wrap round |
| 2 | Every creature named by an object id in `values` is dead or absent |
| 3 | A player character carries item `values[0]` |

All 20 specials in the files are of kind 2.

## Switches: `D6SWITnn.DAT`

| Offset | Type | Field | |
|---|---|---|---|
| 0 | u32 | object | Object id of the prop |
| 4 | u32 | next | Next switch of a ring that changes together, or 0 |
| 8 | i16 | target | 0 and up: flag that follows the switch. Below 0: minus the trigger it runs |
| 10 | i16 | sound | Replaces the prop's own sound when not 0; 0 in every file |
| 12 | i16 | key | Item needed to operate the switch, 0 for none |
| 14 | i16 | | Zeroed at load; at run time, the key that has unlocked the switch for good |
| 16 | u8 | kind | 0 prop. 1: the id names a part of a level instead; not used in the files |
| 17 | u8 | flags | See below |
| 18 | u8 | enabled | The switch ignores the player while this is 0 |
| 19 | u8 | on | Starting position; 0 in every file |
| 20 | u8 | once | Disable the switch after one use |

| Flag | Meaning |
|---|---|
| `0x01` | The prop plays its animation when the switch changes |
| `0x02` | The key is taken from the player |
| `0x04` | The user is given the key back when the switch goes off. One switch has it |
| `0x08` | The key item is placed on the prop while the switch is on and removed when it goes off |
| `0x10` | Once opened with the key, the switch needs no key again |
| `0x20` | The key is needed to switch it off as well |
| `0x40` | Dealing with the lock or the trap of the prop stands in for the key. Eleven switches have it, all with `0x10` |

Ten switches are blank records, all zero.

## Traps: `D6TRAPnn.DAT`

Despite the name this is the table of props that open, mostly chests: what they yield, and
the lock or the trap on them if any. Trap numbers start at 0, so file record 1 is trap 0.

| Offset | Type | Field | |
|---|---|---|---|
| 0 | u32 | object | Object id of the prop |
| 4 | u32 | effects | One bit for each of 14 effects; the game picks one of the set bits |
| 8 | u32 | | 0 in the files; at run time, the effect picked |
| 12 | i16 | status | 1 armed, 0 done; 2 at run time once the trap has been rolled |
| 14 | i16 | treasure | `D6TREAS.DAT` record dropped beside the prop when it opens, 0 for none |
| 16 | i16 | state | Above 0: flag set once the trap is dealt with |
| 18 | i16 | | 0 in the files; at run time, how often the trap has gone off, or −1 for a lock that is jammed |
| 20 | i8 | level | Level of the lock or the trap: how hard it is to open, and the level its spell is cast at |
| 21 | u8 | wears out | When set, the trap gives way after going off more than twice its level |
| 22 | 6 bytes | | 0 in the files; cleared again at run time |
| 28 | i8 | harmless chance | Percent chance that there is no trap after all |
| 29 | i8 | ambush chance | Percent chance of an ambush, rolled only when there is no trap |
| 30 | i16 | ambush monster | Number given to the creature spawner; 0 for none |
| 32 | u8 | flags | Bit 0 raises the spot where the ambush appears by 160 units |
| 33 | 3 bytes | | 0 |

Effect 0 is [a lock](../../systems/scene-logic.md#traps): a mask of `0x0001` with a harmless
chance of 100 marks a prop that only holds treasure, and one with no such chance a prop to
pick. The other effects fall into four groups by the routine they end in (1, 2, 13; 3 to
6; 7, 10, 12; 8, 9, 11), each of which [launches a missile with a spell of its
own](../../systems/effects/launching.md#props-and-places). The largest treasure number in the
files, 293, is the last record of `D6TREAS.DAT`. The two releases have the same records but
for the level of 105 of them.

## Triggers: `D6TRIGnn.DAT`

| Offset | Type | Field | |
|---|---|---|---|
| 0 | char[40] | event | Name of the event script, starting with `@` and ending in NUL |
| 40 | u32 | | 162 in every record; replaced at load by the event's code offset |
| 44 | i16 | | 3 in every record; replaced at load by the event's number |
| 46 | i16 | state | The trigger runs when this flag changes |
| 48 | u8 | active | |
| 49 | u8 | | 0 in the files; at run time, the flag's value when last looked at |
| 50 | u8 | repeat | Repeat mode |
| 51 | u8 | argument count | Replaced at load by the count the event declares |
| 52 | u8 | condition | See below |
| 53 | 3 bytes | | 0 |
| 56 | i32 × 32 | arguments | As many as the event declares; the rest 0 |

Bytes after the NUL of the name are leftovers of longer names. The two stale values at 40
and 44 are those of the event `@TEXTMSG`, the content of a blank record; 91 such blank,
inactive triggers exist.

| Condition | Run by an area | Following a flag |
|---|---|---|
| 0 | For every creature inside, every frame | On every change |
| 1 | For a player character who has just entered, and for any other creature every frame | Only when the flag becomes set |
| 2 | As 0 | Only when the flag becomes clear |

The door instructions use the last four argument slots as working space, so an event with
doors can take 28 arguments at most. The largest count declared is 20.

## Waypoint links: `D6LINKnn.DAT`

Records of 8 bytes, record 0 holding the count as in the other tables: two waypoint ids and
the level slot of each, −1 for terrain. The game turns each into a link between a waypoint
of the terrain and one of a level. Every file is empty in both releases, and the Steam
executable no longer opens them.

## Event scripts: `EVENTS.DCL` and `EVENTS.COD`

Both files are identical in the two releases and define 182 events.

`EVENTS.DCL` is a set of tables with room for 1024 events, of which the game accepts 1023:

| Offset | Size | Contents |
|---|---|---|
| 0 | 4 | i32 event count |
| 4 | 4096 | u32 per event: offset of its code in `EVENTS.COD` |
| 4100 | 43008 | char[42] per event: its name |
| 47108 | 4096 | u32 per event: index of its first argument name |
| 51204 | 4096 | u32 per event: argument count |
| 55300 | 4096 | u32 per event: offset of its description in the text block |
| 59396 | 4 | u32 size of the text block |
| 59400 | size | Descriptions, each ending in NUL |
| then | 4 | u32 count of argument names in use |
| then | 86016 | char[42] × 2048: argument names |

The game reads the first five tables and stops at offset 55300. The rest serves the editor
the tables were made with: a sentence describing each event and a name for each argument.
An argument name starting with `!` marks a reference: `!STATE…` and `!XSTATE` a state flag,
`!WOCC…` one of eight [slots for an item](../../systems/event-instructions.md#items), `!SWITCH…` a
switch, `!EVENT…` a trigger, `!BOUNDNUM` an area, `!ITEM…` an item.
Every such argument in the shipped triggers is inside its table.

`EVENTS.COD` is the code of all events end to end, with no header. An instruction is:

| Type | |
|---|---|
| u16 | Opcode. Bit `0x8000` marks an action that takes time |
| i16 | Argument count `n` |
| u16 × `n` | Each picks an argument of the trigger running the event |
| u32 | Only with bit `0x8000`: the offset where the event resumes, always the next instruction |
| u32 | Only for the jump opcodes: offset of the jump target |

The jump opcodes are 3, 4, 30, 43, 44, 50, 51, 60, 67, 81, 85 and 106. Every event ends with
opcode 1. Walking all 182 events with these rules covers the file exactly, byte for byte,
and every jump lands on an instruction of its own event. The files use 103 opcodes, 31 of
them only in events that no trigger of either release calls. What each does is in
[scene-logic.md](../../systems/scene-logic.md) and
[event-instructions.md](../../systems/event-instructions.md), which also has [the ones missing
here](../../systems/event-instructions.md#instructions-that-no-trigger-runs):

| Opcode | | Arguments |
|---|---|---|
| 1 | End of the event | |
| 2 | Stop here | |
| 3 | Jump | |
| 4 | Jump if a state flag is set | flag |
| 5, 6 | Open, shut a [door](../level.md#doors) | door, speed, waypoint, sound |
| 7 | Wait | milliseconds |
| 8 | Set a state flag | flag, value |
| 9 | Toggle a state flag | flag |
| 10 | Set a switch and its ring | switch, position |
| 11 | Toggle a switch and its ring | switch |
| 12, 13 | Enable, disable a trigger | trigger |
| 14, 15 | Enable, disable an area | area |
| 16, 17 | Enable, disable a switch | switch |
| 18 | Drop an item near a spot; no trigger runs it | item, x, y, z, level |
| 23 | Give the actor [hit points, an attribute, a heraldry or a skill](../../systems/event-instructions.md#a-gift) | what, value, quest value |
| 25 | Store a weather, from clear to rain and snow, that [nothing reads](../../systems/sky-drawing.md#the-steam-releases-sky-of-models) | weather |
| 27 | [Spawn creatures](../../systems/random-encounters.md#who-asks-for-creatures) at a spot, as a random encounter does | monster, x, y, z, level, spawn flags, cells, count, 0 for a spot set on the ground |
| 28 | Show a [text](../../systems/event-instructions.md#the-text-and-the-end) | text, a time that is not read |
| 30 | Jump if the actor carries an [item](../../systems/event-instructions.md#items) | item |
| 35, 36 | Open, shut two doors together | door, door, speed, waypoint, sound |
| 37 | [Wake](../../systems/creature-behaviour.md#waking) dormant creatures | up to four object ids, 0 for none |
| 38 | Launch an [effect](../../systems/event-instructions.md#effects-sounds-and-lights) at a prop | effect, sound, spell, prop, height |
| 39, 40 | Have a [pool or a fire](../../systems/event-instructions.md#pools-and-fires) act on the actor | its row, level, radius, x, y, z |
| 41 | [Change a prop](../../systems/effects/carried-emitters.md#an-event-changes-a-prop): show or hide it, stop or start its emitter, fade it and more | prop, change, value, second number |
| 42 | Go to another segment | segment, level, switch, its position, area, x, y, z |
| 43 | Jump if every player character slot in use is inside an area | area |
| 47 | Move a door a limited way | door, speed, waypoint, distance, distance so far, direction, sound |
| 48, 49 | Take an [item](../../systems/event-instructions.md#items) from the actor | item |
| 50 | Jump if a [slot for an item](../../systems/event-instructions.md#items) is free | slot |
| 51 | Jump if a slot holds an item | slot, item or −1 for any |
| 52 | Place an item and keep it in a slot; no trigger runs it | item, x, y, z, level, slot, angle, whether it stays where it is |
| 53 | Take the item of a slot out of the world | slot |
| 54, 75 | Launch an effect from a place to a prop; no trigger runs them | effect, sound, spell, prop, height, x, y, z, level |
| 55 | Run a trigger, unless the argument is 0 | trigger |
| 58 | Set a flag if four others make a [number](../../systems/event-instructions.md#tests-of-flags) | flag, flag, flag, flag, number, flag, value |
| 59 | Put the actor elsewhere | x, y, z, level, onto the ground |
| 64 | Have a [prop](../../systems/event-instructions.md#props) play an action | prop, action |
| 65 | Swap the places of two props | prop, prop |
| 66 | Launch an effect from a prop at the actor; no trigger runs it | effect, sound, spell, prop, height |
| 67 | Jump if a switch is on | switch |
| 68 | Play a [sound](../../systems/event-instructions.md#effects-sounds-and-lights) that has no place | sound |
| 72 | Place an item at a prop and keep it in a slot | item, prop, x, y, z, slot, angle, whether it stays where it is |
| 76 | Spawn a [creature](../../systems/event-instructions.md#spawned-by-an-event) | monster, x, y, z, level, angle, radius, spawn flags, sound, instance |
| 78 | Launch an effect from a place to another | effect, sound, spell, x, y, z, x, y, z, level |
| 80 | Swap an item of the actor's for another | item, item |
| 83 | Change a [quest value](../../systems/event-instructions.md#quests) of the actor | value's number, old, new |
| 84 | [End the game](../../systems/event-instructions.md#the-text-and-the-end) | a number that is not read |
| 86 | Send a prop [on a walk](../../systems/event-instructions.md#objects-that-move) | prop, x, y, z, level or −2 for an offset, speed |
| 88 | Say whether a prop can be used | prop, 0 for one that cannot |
| 89 | Push the actor [out of an area](../../systems/event-instructions.md#out-of-the-doorway) while a door moves | door, area, speed, direction |
| 90 | Give a prop with an emitter a [light](../../systems/event-instructions.md#effects-sounds-and-lights) | prop, radius, red, green, blue |
| 91 | Send a prop [round a point](../../systems/event-instructions.md#objects-that-move) | prop, x, y, z, level, speed, radius, angle |
| 93 | Say whether a creature [can be hurt](../../systems/event-instructions.md#what-cannot-be-hurt) | creature, 0 for one that can |
| 94 | Start a [spawner](../../systems/event-instructions.md#spawners) | area, monster, x, y, z, level, angle, radius, spawn flags, sound, effect, its sound, prop, height, delay, pause, flag, limit, whether it counts |
| 95 | Move the box of an area to the [height of a prop](../../systems/event-instructions.md#an-area-that-goes-with-a-prop) | prop, area, height |
| 96 | Set a flag if one of the first few of five is not 1 | how many, flag × 5, flag, value |
| 97 | Launch an effect from a bone of a prop along an angle | effect, sound, spell, prop, angle |
| 98 | Move a [chessman](../../systems/event-instructions.md#the-chessmen) | creature, which of four, a number that is not read |
| 99 | Make an item at a [bone of a prop](../../systems/event-instructions.md#items) | item, prop, socket, an angle that is not read |
| 100 | Put the chessmen back | creature × 4 |
| 101 | Hand on the one set of [five flags](../../systems/event-instructions.md#tests-of-flags), or start again | which of them, flag × 5 |
| 103 | Join two props with a [beam of light](../../systems/event-instructions.md#effects-sounds-and-lights), or end one | type or −1 to end, its number, prop, socket, prop, socket, height |
| 104 | Turn the [random encounters](segment-table.md#the-random-encounters) on or off, and give a level another table of them | 1 for on and 0 for off, table, level; −1 leaves either as it is |
| 105 | Move a door while a state flag is set | door, speed, flag, direction, sound |
| 106 | Jump if a quest value of the actor is a number | value's number, number |
| 108 | [Blast](../../systems/event-instructions.md#a-blast) who is near a point away | x, y, z, level, radius, value, a creature that is spared |
| 109 | Set the [status of the game](../../systems/event-instructions.md#the-text-and-the-end) | what, value |
| 110 | Say whether an item that an event placed can be used | its slot, 0 for one that cannot |
| 111 | Put the whole party elsewhere | x, y, z, level, onto the ground |
| 112 | Swap in the second model of a prop, as for a crate that breaks | prop |
| 113 | Play a sound at a prop | sound, prop |

The door instructions take time: the game moves the door a little each frame until it has
arrived (`0045ae10`), as [scene-logic.md](../../systems/scene-logic.md#doors) describes. The
door is an object id made of the level's slot and the door's `d6entid`, and the speed is what
the door moves in 35 ms. Once the door has opened the game clears bit 0 of the flags of the
waypoint named, and sets it once the door has shut; a waypoint of 0 names none. The second
door of opcodes 35 and 36 is looked up in the level of the first. The sound is a row of [a
table in the executable](#the-sounds-of-doors), which gives a sound for the movement and one
for the arrival.

Opcode 47 moves a door by the distance at most. A direction of 0 is towards open and any
other towards shut. The instruction keeps how far the door has gone in the argument after
the distance, and writes the direction itself when the door meets its end or somebody.
Opcode 105 moves a door the way its direction says for as long as the state flag is set. Of
the two events with opcode 47 only `@FALLENTITY` is called, by four triggers of segment 50,
and no trigger of either release calls the one event with opcode 105.

#### The sounds of doors

The table has rows of three i16: the sound for the movement, a number that is 0 in every
row, and the sound for the arrival, both numbers of
[`MONSOUND.DAT`](data-tables.md#monsounddat). Row 0 is no sound. The Collector's Edition has
90 rows (`00611718`) and the Steam release rows 0 to 5 alone (`007558bc`), the same six.

| Row | Movement | Arrival | The files | Triggers |
|---|---|---|---|---|
| 0 | | | | 15 |
| 1 | 402 | 403 | `susdoor-a.wav`, `gatestop.wav` | 239 |
| 2 | 404 | 405 | `dooropen.wav`, `mine-e-2.wav` | 59 |
| 3 | 406 | 407 | `crusher1-a.wav`, `crusher1-b.wav` | 40 |
| 4 | 408 | 409 | `woodgearlift.wav`, `liftstop.wav` | 17 |
| 5 | 119 | 412 | `statue_fall.wav`, `pillarfallnew.wav` | 4 |
| 34 | 457 | 458 | Two arrows that hit | 18, all of segment 32 |

The triggers of both releases name these seven rows. The Steam release has no row 34 and the
bytes there are 0, so the doors of segment 32 make no sound in it. When the events of a
segment are loaded the game goes through every instruction and loads both sounds of each row
that one names (`00455300`, `004552d0`).

Opcode 42 names the segment, the level of it that the position is in or −1, a switch of the
new segment with the position it is given or −1, an area, and where the party is put. The
area is kept and nothing that was read looks at it. Opcodes 59 and 111 take a position and
its level likewise, and whether who is moved is put on the ground under it. Positions are in
world units from the origin of the level. The tables of each release hold 63 triggers that
change segment, none of them to its own, and 227 that move the actor; in a segment with
levels each of these names a level. All 8 that move the party are of the overworld.

`EventScripts::parse` joins the two files, turns jump offsets into instruction indices and
refuses code that uses an argument its event does not declare.

## Tables of the executable

What some instructions and the screen of a trap go by is in no file of the install but in
tables of the executable:

| Table | 1.5C | Steam | Layout |
|---|---|---|---|
| [The pools](../../systems/event-instructions.md#pools-and-fires) | `00611218` | `007558e8` | 32 rows of 20 bytes, 3 of them used |
| The fires | `00611498` | `00755b68` | 32 rows of 20 bytes, 6 of them used |
| [The symbols of the traps](../../systems/scene-logic.md#the-screen-of-a-lock-or-a-trap) | `0068374c` | `007aeee4` | A u16 for each of 14 effects, a bit for each of nine symbols |
| [The beams of light](../../systems/event-instructions.md#effects-sounds-and-lights) | `00611fe8` | `00756498` | 2 rows of 20 bytes: half the width and three parts of the colour as floats, the opacity as a byte and 3 bytes of 0; −1 ends them |
| [The sounds of doors](#the-sounds-of-doors) | `00611718` | `007558bc` | Rows of three i16 |
| [The places of the chessmen](../../systems/event-instructions.md#the-chessmen) | `00611e98` | `00756348` | 28 positions of three floats: 4 where the men start, 8 for the party, 4 squares for each of the men |
| [The ladders](../../systems/player-movement.md#ladders) | `00604d60` | `00754ca8` | 22 rows of 60 bytes; −1 ends them |
| [The names of passages](#the-names-of-passages) | `006052c8` | `00755210` | 96 rows of 12 bytes; −1 ends them |

But for the sounds of doors the two releases have the same rows. The importer finds each
table by the shape of its rows and takes it only where the code holds its address, and
writes them all to `scene_rules.odl`. It stops at an executable in which one of them is
missing or could be in two places.

The file starts as every [imported file](../README.md) does, with the magic `ODLR`. Then come
the pools and the fires, the symbols, the beams, the sounds of doors, the places, the
ladders and the passages. Each table but the symbols and the places starts with the number of its
rows as a u16. A ladder is its segment and the number of its props as a byte each, the props as a
u32 each, and its three places as three floats each. A passage is its segment as a byte, its prop
as a u32 and its string as a u16; after the passages come the six other strings as a u16 each.

A row of the ladders holds, in 4 bytes each:

| Offset | Holds |
|---|---|
| 0 | The segment, 0 for the overworld |
| 4 | The number of the level in the segment, −1 on the overworld |
| 8 | Up to four props that are the ladder, one over the other, 0 for none. In a level these are object ids, on the overworld numbers of placements |
| 24 | The bottom: three floats |
| 36 | The top, straight over the bottom |
| 48 | The place beside the top where a player leaves the ladder |

The places are those of the feet of a player, from the origin of the level. On the
overworld the heights count from the first prop. Twelve ladders are in levels of the segments 15,
36, 38, 44, 49 and 50, of which 15 and 36 have the same level, and ten are on the overworld.

### The names of passages

A door, a gate or a stair of this table is named by where it leads, where any other prop has the
name of its kind (1.5C `00439980`, `004e6900`, steam `00446350`, `00446520`). A row holds three
i32:

| Offset | Holds |
|---|---|
| 0 | The segment, 0 for the overworld, or 99 for another string |
| 4 | The prop: an object id in a level, the number of a placement on the overworld. For another string its number, 1 to 6 |
| 8 | The string, counted from 3500 of `D6STRING.DAT` |

90 rows name a prop, 23 of them on the overworld, and each prop is one that a player can
[use](../../systems/scene-logic.md#using-a-prop). In segments 4 to 12 the prop is 1, the first object
of the first level; the importer writes the whole object id, 100001.

The other six strings stand in for the string of a passage by the flags of its segment, which the
code of both versions tests by the number of the prop (1.5C `00439950`, steam `00446310`):

| Segment | Prop | While | Shown |
|---|---|---|---|
| 0 | 421 | Flag 33 is 0 | Nothing |
| 0 | 121 | Flag 1 is 0 | The name of its kind |
| 0 | 201, 202, 212 | Flag 2, 3, 5 is 0 | Other string 1, 2, 3 |
| 6 | 100005 to 100010 | Flag 21 is 0 | Other string 6 |
| 16 | 100002 | Flag 37 is 0 | Other string 4 |
| 43 | 100004 | Always | Other string 5 |
| 49 | 100001 | Flag 67 is 1 | Other string 1 |

`SceneRules::passages` and `SceneRules::other_strings_of_passages` hold the table. Nothing shows
the names yet, and the conditions are not in the engine.

## Differences between the releases

Of the 384 table files, 365 are identical. The Steam release:

- changes the level of 105 traps in 13 segments and nothing else in them;
- gives segment 0 seven more areas, each running a trigger that tests a quest value before
  it runs another trigger. Trigger 401 is rewritten for the first of them and seven records
  are added to each table, one of them blank;
- changes one argument in five triggers of segments 0, 12 and 44, the repeat mode of one
  trigger of segment 6, and the watch mode of two areas of segment 6.

Record sizes, limits and the loading code are the same in both executables.

## Where the game loads them

| Routine | 1.5C | Steam |
|---|---|---|
| Load a segment | `0043a630` | `0044e0b0` |
| Load events and the area, special, switch and trigger tables | `0045c810` | `004742d0` |
| Read `EVENTS.DCL` | `00453670` | `004683b0` |
| Read `EVENTS.COD` | `0045bf40` | `0046bb10` |
| Read triggers | `00453780` | `004684c0` |
| Read areas | `004538b0` | `00468610` |
| Read specials | `00453a40` | `00468800` |
| Read switches | `00453b40` | `00468900` |
| Read traps | `0053c210` | `0056f470` |
| Read waypoint links | `004d35f0` | |
| Object id to object handle | `0050ddf0` | `00531520` |

Which levels a segment loads, and which object file each level gets, is written into the
code of the segment loader. [segment-table.md](segment-table.md) lists them and describes
how the importer takes them out. With that table, every object id in the scene tables of
the segments that have levels names a record of the right kind in the right object file.

The scene tables of segments 32 and 39 are shipped, but the loader gives those segments no
levels, so nothing in the game reaches them.

## Tools

```sh
dltool events <folder>            # every event with its description
dltool events <folder> <event>    # one event: arguments and instructions
dltool scene <folder> <segment>   # the five tables of a segment, triggers with named arguments
dltool scenerules <scene_rules.odl>   # the tables of the executable
```

`<folder>` is the install root of the Collector's Edition or `SceneData` of the Steam
release.
