# Scene logic: areas, switches, traps, triggers and events

What the game does with the scene tables and event scripts. Their layouts are in
[../formats/scene-tables.md](../formats/scene-tables.md). Everything here was read from the
Collector's Edition executable. The Steam executable loads the same tables with the same
record sizes, and its routines for the queue, the doors and the moves of the party were set
beside these: [they do the same](#the-steam-release).

| Routine | 1.5C | Steam |
|---|---|---|
| Scan the areas | `0045c170` | |
| Test the specials | `0045c630` | |
| Run triggers whose state flag changed | `0045c090` | |
| Run an event | `004575d0` | `0046f3f0` |
| Queue an instruction that takes time | `00455d40` | `0046a3d0` |
| Carry out the queued instructions | `0045ae10` | `00474c20` |
| Play the sound of a door | `0045acf0` | `0046b9f0` |
| Drop the queued instructions of a door | `00455eb0` | `0046a550` |
| Resume an event after a timed action | `00456190` | `00474bb0` |
| Put the actor elsewhere | `00457060` | `0046b300` |
| Put the party elsewhere | `004571b0` | `0046b470` |
| Change segment | `004442f0` | `00452730` |
| Find what a creature can use | `00442700`, `00494bf0` | |
| Open a prop | `0053c3a0` | |
| Operate a switch | `00454d50` | |
| Set a switch and its ring | `00454830`, `00454a20` | |
| Does a creature carry an item | `0044c3a0` | |
| Roll a trap when first touched | `0053be80` | |
| A trap goes off | `0053c0e0`, `0053bd30` | |
| A trap is dealt with | `0053c130` | |
| Treasure dropped beside a prop | `0053b860` | |

## The pieces

A segment's logic is a small network:

- **State flags** hold what has happened: 256 bytes per segment.
- **Areas**, **specials** and **switches** are the inputs. Each either writes a state flag or
  runs a trigger.
- **Triggers** are calls: an event name and its arguments. A trigger runs when an input
  names it, when the state flag it follows changes, or when an event calls it.
- **Events** are the code: short scripts shared by all segments, such as "open a door, wait,
  close it" or "if a flag is set, make monsters appear".
- **Traps** attach treasure, a trap and an optional ambush to a prop that opens.

## Every update

Each update of the scene logic runs three passes in this order: areas, specials, then
triggers following a flag.

### Areas

For each active area the game lists the watched creatures inside the box. In most watch
modes a creature counts only while its condition word is 0; a special of kind 2 treats a
creature as gone once that word reaches 3. What the values stand for is not traced.

Without a trigger, the area's state flag is set to whether anyone is inside. If someone is
and the repeat mode is not 0, the area switches itself off.

With a trigger, the game goes through the creatures inside and for each one:

1. skips it if the trigger's repeat mode is 2 and this party member has already had its
   turn, or if the trigger is inactive;
2. skips it if the trigger's condition is 1 and this party member was already inside on the
   last update. The area remembers who is inside as one bit per party member, so a creature
   that is no party member runs the trigger on every update;
3. runs the trigger's event with that creature as the actor;
4. applies the repeat modes of the trigger and of the area: mode 1 switches the record off,
   mode 2 clears the party member's bit.

### Specials

For each active special the game tests its condition. Without a trigger the state flag
follows the result, and a special marked `once` switches itself off the first time the
condition holds. With a trigger, the trigger runs while the condition holds and the trigger
is active; afterwards a trigger whose repeat mode is not 0 is switched off, and so is a
special marked `once`.

### Triggers following a flag

For each active trigger the game compares its state flag with the value it saw last. On a
change it runs the event, or with condition 1 only on a change to set, or with condition 2
only on a change to clear. A trigger whose repeat mode is not 0 is then switched off. The
value last seen is 0 when the segment is loaded, so a flag that a switch sets at that moment
counts as a change.

Every trigger takes part, including those that areas and switches run, so all of them hold
a flag number. Those with no flag of their own hold 0, a flag nothing writes.

## Using a prop

A member of the party can use any prop near them whose
[record](../formats/data-tables.md) has flag `0x04` (`00417b50`), and it need not be drawn:
75 of the 368 switches of the levels never are, such as the lock of a door. The reach is
2,048 world units, and 4,096 to speak to a character. Of those in reach with a clear line to
them, the game takes the one with the smallest sum of distance and angle from where the
member looks.

The prop then does what its records say: its [trap](#traps) first, as long as that is
armed, or else its [switch](#switches). Nothing comes of using one with neither. That goes
for 19 of the 324 chests of 1.5C's levels, which never open.

## Switches

A switch record ties a prop to a state flag or a trigger. When a creature operates the prop:

1. A disabled switch does nothing.
2. If the switch has a key and is not unlocked for good, the user must carry the key item.
   This applies when switching on, and with flag `0x20` when switching off too.
3. The switch changes position.
4. With flag `0x02` the key is used up: one is taken from a stack, or the item is removed.
   If flag `0x10` is set as well, the switch stays unlocked from then on.
5. The prop takes the animation of its new position, where the switch has flag `0x01`: it
   [turns on or off](prop-animation.md#actions). Without flag `0x10`, a prop with a second
   model shows that one while the switch is on. With flag `0x08` the key item just taken
   appears on the prop when the switch goes on and is removed when it goes off.
6. The target acts: a state flag takes the switch's position, or a trigger runs.
7. A switch marked `once` is disabled.
8. The prop's sound plays, or the switch's own.
9. Every other switch of the ring takes the same position, with its animation and sound.
   Their state flags are not written and their triggers do not run.

Events set and toggle switches through the same ring routine. It then also writes the state
flag of the switch the event names, and has the triggers that follow it take that for a
change even if the flag was so before (`004549c0`); a trigger target is not run.

When a segment loads, a switch that starts on sets its state flag.

## Traps

A trap record belongs to a prop, mostly a chest. The first time a creature opens the prop
the game rolls the record:

1. With the harmless chance the trap is removed: its effect mask is cleared.
2. If there is no trap, the state flag of the record is set. Then, with the ambush chance,
   and if an ambush monster is given, the treasure drops, the monster appears at the prop
   and the record is done.
3. Otherwise one of the effects in the mask is picked at random and kept.

A prop with a trap then goes through the disarming code, which was read only in part: the
trap can go off against the creature, with the effect picked and the trap's level as
parameters, and a record marked as wearing out gives way after going off more than twice
its level.

When the trap is dealt with, the state flag is set and the prop does what it is for,
according to its `D6PROP.DAT` record: a container (flag `0x10` at offset 0x20) opens and
drops the treasure record beside it, and a switch prop (flag `0x01`) is operated. The record
is done with then: it sets its flag once, and what has opened stays open.

## Events

An event runs with the arguments of the trigger that called it and with an actor, the
creature that set it off or none. Instructions run one after another:

- An instruction names its operands by position in the trigger's arguments, so the same code
  serves every trigger that calls the event.
- A jump instruction tests something and continues at its target when the test passes.
- An instruction that takes time, such as moving a door or waiting, is put on a queue and
  the event stops. When the action finishes, the event resumes at the next instruction. The
  queue holds the trigger's arguments, so several triggers can be in the middle of the same
  event at once.
- Opcode 1 ends the event, and opcode 2 leaves it early.

An event can call another trigger (opcode 55). The called trigger runs at once, inside the
caller, and its repeat mode is applied afterwards.

The queue has room for 128 instructions, and the game stops with `MAX QEVENTS` when it is
full. An entry holds where the event goes on, the actor, and where the trigger keeps its
arguments: an instruction that has something to remember writes it into the trigger's own
record. Each frame the game carries out every entry, and an event goes on in the frame in
which its instruction is done. A wait (opcode 7) is done in the frame whose time is at least
what is left of it.

The meanings of the opcodes read so far are in the format page. The editor's description of
each event, kept in `EVENTS.DCL`, says what it is for; `dltool events` prints them.

## Doors

An instruction that moves a door stays on the queue until the door has arrived. Each frame
it moves the door by the speed × the frame's milliseconds ÷ 35, the way
[level-drawing.md](level-drawing.md#doors) describes, and starts the sound of the door with
the first move. The last four of the trigger's arguments are its own: the sound, the handle
of the sound that plays, whether that has started, and whether the door is on its way back.

- Before an instruction that moves a door is queued, every queued one whose first door is
  the same is dropped. A door does what it was told last, and the event that waited for it
  before does not go on.
- **Open or shut** (opcodes 5 and 6): once the door is at its end, the waypoint named is
  opened or shut and the event goes on.
- **The sound** (`0045acf0`). With the first move the game plays the sound for the way of
  the instruction's [row](../formats/scene-tables.md#the-sounds-of-doors) and keeps its
  handle. On arrival, a row with a sound for the arrival stops the first and plays that one;
  a row without one lets the first play out. A sound is played at the middle of the door's
  box (`00452320`), and not at all when that is more than 24,576 units from the creature
  that the game follows (`0045ac40`).
- When the door has [crushed somebody](party-movement.md#doors), it goes all the way back
  and then comes again.
- **Two doors** (35 and 36) move together. The instruction is done when the first has
  arrived, and both go back when either is blocked.
- **A limited way** (47): the instruction adds the speed to the distance gone once a frame,
  whatever the frame's time, and is done when that reaches the distance asked for. So the
  door goes the whole distance at 35 ms a frame, and less far at a higher frame rate. A door
  that meets its end first has arrived too: the direction among the arguments is then set to
  shut after opening and to open after shutting, so that the trigger sends the door the
  other way the next time. A door that is blocked has its direction turned round at once.
- **While a flag is set** (105): the door moves the way its direction says in every frame in
  which the flag is set, and is put back to where it is shut when it meets its end: towards
  open it goes round and round, and towards shut it stays shut. Nothing turns it back when
  it is blocked. The event goes on once the flag is clear, and the door stays where it is.
  No trigger of either release calls the one event that has this instruction,
  `@STATEROTENT`, so that the game never does any of it.

## Going elsewhere

Opcode 59 puts the actor at a position (`00457060`): it adds the origin of the level named,
looks for a free spot near there, and puts the actor on the ground under it when the last
argument says so. The levels of a segment are all loaded together, and this is how the party
goes from one to another: a door or an area between two of them moves who comes. Opcode 111
does the same with every member of the party (`004571b0`).

Opcode 42 asks for another segment, and the game's main loop changes to it. The arrival is
in [segment-table.md](../formats/segment-table.md#what-the-game-does-with-it). The scene
tables of a segment are read from their files each time it is loaded (`0045c810`): its
areas, switches and triggers are as the files have them again. The state flags of every
segment stay as they were.

## What the code here does

`odl::simulation::SceneEvents` runs the logic of one segment, on whichever of its levels the
party is: the areas, the specials that wait for deaths, switches with their rings, traps as
far as their flag, and triggers with their events. Of what an event does it does all that
concerns flags, the records of the tables and dormant creatures, the waits, the doors of
opcodes 5, 6, 35, 36, 47 and 105, the moves of opcodes 42, 59 and 111, and of opcode 41 the
[change](carried-emitters.md#an-event-changes-a-prop) that shows and hides a prop or starts
and stops its emitter. Opcode 105 is there for the sake of the whole, as no trigger uses it.
It passes over every other instruction. What waits is on a queue as in the game, without its limit. What the
events cannot do themselves they hand on: the doors to move, the waypoints to open or shut
the creatures to put elsewhere and the props to show go to the level that they are on, and
where the party is to go goes to [the program](party-movement.md#the-game-program).
`odl::simulation::WorldFlags` has the state flags, which the [scripts of
characters](npc-scripts.md#state-a-script-can-read-and-write) share.

`odl::simulation::Simulation` is a level or the overworld with all that goes on in it: the
scene logic, the [creatures](creature-behaviour.md#what-the-code-here-does), the
[props](prop-animation.md#what-the-code-here-does) that turn or move and the
[doors](level-drawing.md#doors). It wakes the creatures, turns the props and opens the
containers that the scene logic says, and `use` has a member of the party use a prop. Which
prop that is, it leaves to the caller. `odl::level::MovingDoors` moves each door that an
event sends at the speed of that event, alone or with a second door, and the simulation
tells the events when one has arrived. A long frame is run in steps of a thirtieth of a
second.

Events that call each other in a circle, which no file has, end after 4,096 instructions.

Not there: keys, specials about the clock and about items, the disarming of traps, the sounds
of doors, messages, new monsters and everything else that events do. A door of opcode 47
goes as far as it does in the game at 35 ms a frame, at any frame rate. A creature that an
event sends to another level stays where it is.

One rule of segment 45 is in the game's code and in no table: flag 137 is set once 126 and
136 are. It is not there either.

## The Steam release

The Steam routines of the table at the top were read beside the Collector's Edition's. They
queue, carry out and drop the same instructions case by case, search for a free spot in the
same steps (from 128 units out, 128 at a time, up to 4,096), put the party round a circle of
1,280 units in the same order, and change segment in the same sequence. The interpreter has
the same 113 opcodes, and those that the engine runs do the same. What differs:

- **Who rides a lift.** For a door that slides, both look for what stands on it with a probe
  down from the feet, 4 level units long. The Steam release does otherwise for a door that
  slides up and down: its probe starts 1 level unit above the feet and reaches 32 below
  (`004674e0`).
- **Who is pushed on.** In the Steam release one object of segment 45 does not push others
  on (`0052edb0`).
- **Arriving.** A member that is placed after a change of segment looks 45 units down in the
  Steam release and 60 in the Collector's Edition (`00449380`, `00440d80`).
- The table of [the sounds of doors](../formats/scene-tables.md#the-sounds-of-doors) is
  shorter.

## Not yet known

- Most event opcodes. The interpreter is one routine with a case for each.
- Whether the sound for the way of a door loops.
- The disarming sequence of traps. What a trap launches when it goes off is with [the
  effects](effect-launching.md#props-and-places).
- The Steam routines that scan the areas, test the specials, run the triggers of a state
  flag, and those of the switches, the traps and the opcodes that the engine does not run.
