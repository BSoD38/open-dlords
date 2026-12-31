# Scene logic: areas, switches, traps, triggers and events

What the game does with the scene tables and event scripts. Their layouts are in
[../formats/scene-tables.md](../formats/scene-tables.md). Everything here was read from the
Collector's Edition executable. The Steam executable loads the same tables with the same
record sizes, and its routines for the queue, the doors and the moves of the party were set
beside these: [they do the same](#the-steam-release).

| Routine | 1.5C | Steam |
|---|---|---|
| Each update: areas, specials, triggers, queue | `0045d250` | `00475e40` |
| Scan the areas | `0045c170` | `00472e50` |
| Test the specials | `0045c630` | `00474110` |
| Run triggers whose state flag changed | `0045c090` | `00472d60` |
| Run an event | `004575d0` | `0046f3f0` |
| Queue an instruction that takes time | `00455d40` | `0046a3d0` |
| Carry out the queued instructions | `0045ae10` | `00474c20` |
| Play the sound of a door | `0045acf0` | `0046b9f0` |
| Drop the queued instructions of a door | `00455eb0` | `0046a550` |
| Resume an event after a timed action | `00456190` | `00474bb0` |
| Put the actor elsewhere | `00457060` | `0046b300` |
| Put the party elsewhere | `004571b0` | `0046b470` |
| Change segment | `004442f0` | `00452730` |
| Find what a creature can use | `00442700`, `00494bf0` | `0044b450`, `004aa4a0` |
| Open a prop | `0053c3a0` | `0056f620` |
| Operate a switch | `00454d50` | `00474740` |
| Has the user the key of a switch | `00454ba0` | `00469730` |
| Has the user the key of the switch on a locked prop | `004551c0` | `00469890` |
| Set the ring of a switch, for a user and for an event | `00454830`, `00454a20` | `004693a0`, `00469590` |
| Does a creature carry an item | `0044c3a0` | `0045ec50` |
| Roll a trap when first touched | `0053be80` | `0056f0b0` |
| A trap goes off | `0053c0e0`, `0053bd30` | `0056f340`, `0056ef70` |
| A trap is dealt with | `0053c130` | `0056f390` |
| The screen of a lock or a trap | `0043f9c0` | `004530d0` |
| The symbols of that screen | `0043eda0` | `0044cb80` |
| An attempt has ended, at the host | `0053c650`, `0053c7a0` | `0056f8b0`, `0056f9f0` |
| Treasure dropped beside a prop | `0053b860` | `0056eaa0` |

## The pieces

A segment's logic is a small network:

- **State flags** hold what has happened: 256 bytes per segment.
- **Areas**, **specials** and **switches** are the inputs. Each either writes a state flag or
  runs a trigger.
- **Triggers** are calls: an event name and its arguments. A trigger runs when an input
  names it, when the state flag it follows changes, or when an event calls it.
- **Events** are the code: short scripts shared by all segments, such as "open a door, wait,
  close it" or "if a flag is set, spawn monsters".
- **Traps** attach treasure, a trap and an optional ambush to a prop that opens.

## Every update

Each update of the scene logic runs three passes in this order: areas, specials, then
triggers following a flag.

### Areas

For each active area the game lists the watched creatures inside the box. In most watch
modes a creature counts only while its condition word is 0; a special of kind 2 treats a
creature as gone once that word reaches 3. What the values stand for is not traced.

Watch modes 0 and 1 come to the same. The eight sheets of the party's members and the first
eight creature slots have the same numbers, a member who joins gets the first free one
(`0049fe80`), and the party list has the numbers in use in the order of joining. So the
only difference is which of two members inside runs the trigger first.

In segment 45 a member counts whatever its condition for the areas 255 to 266. That is in
the code and in no table.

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
member looks, 1,024 to a full turn. Three things change that (`00494bf0`):

- An item on the ground less than 512 units away goes before everything else.
- A prop with object flag `0x20000` can only be used from its front: from up to 90° to
  either side of where it faces, or up to 34° in segment 46.
- A prop with object flag `0x100000` needs no clear line.

Both flags come from [the options of a placed prop](../formats/level.md#props).

The prop then does what its records say: its [trap](#traps) first, as long as that is
armed, or else its [switch](#switches). [One that breaks](prop-animation.md#a-prop-that-breaks)
is struck at. Nothing comes of using any other with neither. That goes for 19 of the 324 chests
of 1.5C's levels, which never open.

The member plays no action as it operates a switch: the key that uses what is ahead asks
for the prop and nothing more (`00443640`, `004acb90`, `004aca40`; Steam `00453920`,
`004c6cb0`, `004c6b70`). Over a lock or a trap it [bends](#traps).

## Switches

A switch record ties a prop to a state flag or a trigger. When a creature operates the prop:

1. A disabled switch does nothing.
2. If the switch has a key and is not unlocked for good, the user must carry the key item.
   This applies when switching on, and with flag `0x20` when switching off too. A user who
   got here by dealing with the [lock or the trap](#traps) of the prop needs no key where
   the switch has flag `0x40`.
3. The switch changes position.
4. With flag `0x02` the key is used up: one is taken from a stack, or the item is removed.
   If flag `0x10` is set as well, the switch stays unlocked from then on, and so it does
   when flag `0x40` has stood in for the key. With flag `0x04` the user is given the key
   item back when the switch goes off (message `0x2b`), unless a lock or a trap was dealt
   with to get here. One switch of the files has that flag, and eleven have `0x40`.
5. The prop takes the animation of its new position, where the switch has flag `0x01`: it
   [turns on or off](prop-animation.md#actions). Without flag `0x10`, a prop with a second
   model shows that one while the switch is on. With flag `0x08` the key item just taken
   appears on the prop when the switch goes on and is removed when it goes off.
6. The target acts: a state flag takes the switch's position, or a trigger runs.
7. A switch marked `once` is disabled.
8. The prop's sound plays, or the switch's own.
9. Every other switch of the ring takes the same position, with its animation and sound.
   Their state flags are not written and their triggers do not run.

Events set and toggle switches through a ring routine of their own (`00454a20`). It also
writes the state flag of the switch the event names, and has the triggers that follow it take
that for a change even if the flag was so before (`004549c0`); a trigger target is not run.
The prop of a switch with flag `0x01` does not turn then: it is [in the animation of its new
position at once](prop-animation.md#actions). In 1.5C it also shows its second model while
the switch is on whatever flag `0x10` says.

When a segment loads, a switch that starts on sets its state flag.

## Traps

A record of the trap table belongs to a prop, mostly a chest, and makes it a plain
container, a locked one or a trapped one. A member who is free to act uses the prop, and
the host of a network game answers (`0053c3a0`). It is asked for a member who opens a
container, operates a switch or picks an item up, so no other creature sets a trap off. The first time, it rolls the record
(`0053be80`):

1. With the harmless chance the effect mask is cleared.
2. With no effect left, the state flag of the record is set. Then, with the ambush chance,
   and if an ambush monster is given, the prop opens and drops its treasure as it does when
   the record is dealt with, the monster is spawned and the record is done. The monster stands
   exactly where the prop is, 160 units higher with flag `0x01` of the record, and looks
   where the prop looks (`00465340`, Steam `0047b770`). It is spawned with the
   [spawn flags](monsters-and-items.md#a-monster) `0x18` and, as a creature of a
   [random encounter](random-encounters.md#each-creature) is, with the member as its target
   and the flag by which the game counts such creatures and takes them away. Four records
   have an ambush, all in segment 48, each with a treasure, a chance of 100 and the flag.
3. Otherwise one of the effects in the mask is picked at random and kept.

A record with no effect left is dealt with at once. One whose effect is 0 is **a lock**, and
any other effect is **a trap**: the member bends over the prop (`0053c350`) and
[the screen](#the-screen-of-a-lock-or-a-trap) opens with the effect, the level of the
record and whether the lock is jammed. Of the 398 records of each release, 54 are plain
containers, with effect 0 alone and a harmless chance of 100; 28 are locks, with effect 0
alone, no harmless chance and a level from 1 to 10; 315 are traps, and one has no effect.

A member who carries the key of the switch on the prop does not see the lock or the trap:
the record is dealt with at once and the switch is operated with the key (`004551c0`).

When the record is dealt with (`0053c130`), its effect mask and its count are cleared, the
state flag is set and the prop does what it is for, according to its `D6PROP.DAT` record: a
container (flag `0x10` at offset 0x20) opens and drops the treasure record beside it, and a
switch prop (flag `0x01`) is operated. The record is done with then: it sets its flag once,
and what has opened stays open.

One rule is in the code and in no table: in segment 6, while state flag 21 is clear, the
props with the object ids 100,005 to 100,010 do not open.

### The screen of a lock or a trap

The screen (`0043f9c0`) shows a ring of seven places, each with one of nine symbols, all
different, and the symbols to find among them. How each version draws it is in
[the UI](ui.md#the-screen-of-a-lock-or-a-trap).

- **How many** goes by the level of the record: one at level 1 or less, two at 2 and 3,
  three at 4 to 6, four at 7 to 10 and five above. For a lock they are drawn at random.
  Each effect of a trap has five symbols of its own, of which the first ones are taken, so
  a kind of trap always asks for the same (`0043eda0`; [the
  table](../formats/scene-tables.md#tables-of-the-executable) has a word of nine bits for
  each effect).
- **The chance** of the member is 25 for each level that its skill is above the record's,
  and 50 more: Pick Locks (23) for a lock and Disarm Trap (25) for a trap. Three
  heraldries add to it (`004eb3e0`): 10 for the Thief (17), 10 for the Jester (27) and 5
  for the Knave of Cups (39). A
  [lockpick](../formats/item-table.md#kinds) chosen on the screen adds 25 for each of its
  levels. The chance is held between 0 and 100. An item of another kind can be chosen as
  well, and leaves the chance as it is: after a lockpick, with what the lockpick added.
- **The pointer.** Three seconds after the player starts, a pointer runs along the ring, by
  120 units a second less 1.12 for each point of the chance, and by 16 at the least. The
  ring is 195 units long: 1.6 seconds at a chance of 0 and 12 at a chance of 100.
- Until then the symbols of the ring show through by a second chance, counted the same way
  from Inspect (24).
- A click on a symbol to find, while the pointer is on its place in the ring, finds it.
  All found is outcome 0.
- A click on one whose place the pointer is not on ends the attempt, and so does the
  pointer at the end of the ring. For a trap that is outcome 2. For a lock a number below
  the chance is drawn: above the level and 5 more it is outcome 1, otherwise outcome 2.
- **The automatic attempt**, which the button BASH starts, has the member try by itself.
  Its chance is the member's Intellect, and 5, and twice what its Strength is above five
  times the level; between 1 and 90. Of the two numbers that a member has for each
  attribute, these are the second ones (0x49 and 0x45 of its sheet). The pointer starts at
  once at the speed of that chance, and each symbol to find that it comes to is found with
  that chance in percent. All found is outcome 4. The first one missed ends the attempt
  with outcome 3; for a lock it is outcome 2 unless a number drawn below the chance is
  above the level and 5 more.
- Leaving the screen has no outcome, and the record stays as it is.

The numbers of the skills and the heraldries are those of [their names in
`D6STRING.DAT`](event-instructions.md#a-gift).

### What an attempt comes to

The outcome goes to the host with the object, the effect and the lockpick that was chosen
(message `0x8b`, sent by `004ac8d0`), which answers it (`0053c650` for outcome 0,
`0053c7a0` for the others):

| Outcome | A trap | A lock |
|---|---|---|
| 0 | It is dealt with. Disarm Trap and Inspect each gain a number of points from the level and 5 up to twice that less one, as long as the skill is below the level and 2 more (`004eb2d0`) | It is dealt with |
| 1 | | Nothing |
| 2 | It goes off. A record that wears out counts it | The lock jams |
| 3 | It goes off | Nothing |
| 4 | It goes off, and is dealt with | It is dealt with |

A trap that goes off (`0053c0e0`) launches [a missile with a spell of its
effect](effect-launching.md#props-and-places) at the member, from 512 units above the
prop. The spell is cast at the level of the record, 1 at the least, which the missile
carries as a negative number. The spell makes nothing of it: its harm and its times are
[those of the spell's own level](spells.md#how-a-spell-grows) (`0041c680`, `0041c980`). The trap
stays armed.

A record that wears out is dealt with when it goes off by outcome 2 with a count above
twice its level, which is the time after it has done so twice its level and once more.

A lock that is jammed has a count of −1. The screen then offers nothing but to leave, so
the prop stays shut.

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

What the instructions do that work neither doors nor flags is in
[event-instructions.md](event-instructions.md), and the format page has [a
table](../formats/scene-tables.md#event-scripts-eventsdcl-and-eventscod) of them all. The
editor's description of each event, kept in `EVENTS.DCL`, says what it is for; `dltool events` prints them.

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

Opcode 42 asks for another segment, and the game's main loop changes to it. The routine
that does (`004442f0`) unloads the segment (`0043d4d0`), runs the loader (`0043a630`) and
places the party, and fades nothing itself. The arrival is
in [segment-table.md](../formats/segment-table.md#what-the-game-does-with-it). The scene
tables of a segment are read from their files each time it is loaded (`0045c810`). For one
that the party has been in, [what became of it](../formats/saved-games.md#the-state-of-a-segment)
is read next (`00515fd0`) and goes over them: its areas, switches and triggers are as the party
left them. The state flags of every segment stay as they were.

## What the code here does

`odl::simulation::SceneEvents` runs the logic of one segment, on whichever of its levels the
party is: the areas, the specials that wait for deaths, switches with their rings, the locks
and the traps of props, and triggers with their events. Of what an event does it does all that
concerns flags, the records of the tables and dormant creatures, the waits, the doors of
opcodes 5, 6, 35, 36, 47 and 105, the moves of opcodes 42, 59 and 111, the
[walk](event-instructions.md#objects-that-move) of opcode 86, the
[area](event-instructions.md#an-area-that-goes-with-a-prop) of opcode 95, the
[creatures](random-encounters.md#who-asks-for-creatures) of opcode 27, the
[creature](event-instructions.md#spawned-by-an-event) of opcode 76, the
[spawners](event-instructions.md#spawners) of opcode 94, the
[items](event-instructions.md#items) of opcodes 30, 48, 49, 80 and 99, the
[switch of the random encounters](../formats/segment-table.md#the-random-encounters) of
opcode 104, the [quest values](event-instructions.md#quests) of opcodes 83 and 106, the
[tests of flags](event-instructions.md#tests-of-flags) of opcodes 58, 67, 96 and 101, [who
cannot be hurt](event-instructions.md#what-cannot-be-hurt) by opcode 93, and of opcode 41
the [change](carried-emitters.md#an-event-changes-a-prop) that shows and hides a prop or
starts and stops its emitter. Opcode 105 is there for the sake of the whole, as no trigger
uses it. It passes over every other instruction. What waits is on a queue as in the game,
without its limit. What the events cannot do themselves they hand on: the doors to move, the
waypoints to open or shut the creatures to spawn or to put elsewhere and the props to show go
to the level that they are on, and where the party is to go goes to [the
program](party-movement.md#the-game-program).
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

A prop on a walk is kept as how far it is from where it was made
(`SceneEvents::prop_offset`), and the scene that has the prop says where that is. The
overworld draws a prop that is placed by hand where its walk has it, and has it block there:
the party goes under a gate that has gone up. A walk does not take the lights and the
emitters of its prop along. On a level the walk is counted and the prop stays, and as nobody
says where the props of a level were made, opcode 95 and a walk to a place of the level do
nothing there.

`SceneEvents::state` gives [what became of the segment](../formats/engine-saves.md#what-became-of-a-segment),
and one that is made with it goes on from there. What it says of switches, traps and props goes to
each level as an outcome once more, and `Simulation::settle` has a level show it as long over.
A prop of the overworld is made after that outcome, when its block is loaded, and
`SceneEvents::has_turned_on` tells `Simulation::add_prop` how the tables have left it.

`odl::rules::LockAttempt` is [the attempt at a lock or a trap](#the-screen-of-a-lock-or-a-trap)
by the rules of either version, apart from any screen: the chances of the member, the ring
and the symbols to find, the countdown and the pointer, a click on a symbol, the lockpick,
and the button BASH, which has the member try by itself under the rules of the Collector's
Edition and adds to the progress under Steam's. It gives each outcome by its number and
says where the pointer is in places of the ring, so that either screen can show it. A step
can be longer than a frame of the game: the pointer takes only what is left of the step
once the countdown is over, and a member that tries by itself tries every place that the
pointer has passed. No screen plays it yet.

`SceneEvents::operate` rolls the record of a prop at its first use. One that is left without
an effect is dealt with at once, and with the ambush chance it names its monster, which the
`Simulation` spawns at the prop as it spawns the creatures of an encounter. A lock or a trap
waits: each use gives it out
(`take_attempt`) until an outcome deals with it (`conclude`), which does to the record what
[the table above](#what-an-attempt-comes-to) says for the version. `Simulation::conclude`
adds the practice of the skills, with that of Bash for Steam's outcome 4, and a trap that
goes off sends its missile at the leader from above its prop. Until a screen is there the
game program answers every attempt with outcome 0, so every lock opens and every trap is
disarmed at the first use. A member with the key of the switch on the prop passes the lock or
the trap. Not there: the screen for an item that lies, whose lock or trap is dealt with as
the item is picked up. What a record has rolled is saved with the segment, as the game
saves it: a lock or a trap that waits keeps its effect, stays jammed and has gone off as
often as before when the party comes back or a game is loaded.

The keys of [the switches](#switches) follow the rules above, for the member that the party
is played with. A switch that lacks its key stays as it is, and so far nothing tells the
player why: the game shows a line of text. A key that a switch holds is one of
`odl::simulation::LyingItems` that nobody can pick up.

Events that call each other in a circle, which no file has, end after 4,096 instructions.

Not there: specials about the clock and about items, the screen of a lock or a trap, the sounds
of doors and of props, messages and everything else that events do. A door of opcode 47
goes as far as it does in the game at 35 ms a frame, at any frame rate. A creature that an
event sends to another level stays where it is.

Two rules of segment 45 are in the game's code and in no table: flag 137 is set once 126
and 136 are, and [some areas](#areas) count a member whatever its condition. Neither is
there.

## The Steam release

The Steam routines of the table at the top were read beside the Collector's Edition's. They
queue, carry out and drop the same instructions case by case, search for a free spot in the
same steps (from 128 units out, 128 at a time, up to 4,096), put the party round a circle of
1,280 units in the same order, and change segment in the same sequence. The interpreter has
the same 113 opcodes, and those that the engine runs do the same. The routines for the
areas, the specials, the triggers of a state flag, the use of a prop and the switches do the
same but for the first two of these points. What differs:

- **Areas of segment 6.** Watch mode 0 counts only the members of the player whose machine
  asks. The Steam release has two areas there with that mode where the Collector's Edition
  has mode 1.
- **Specials of kind 2.** An object id that no creature of the level has is looked for among
  the creatures of the overworld in segment 0 alone in the Collector's Edition, and in
  segments 0 to 3 in the Steam release.

- **A trap that is forced.** The automatic attempt is gone. In its place the player forces
  the lock or the trap, press after press, with a chance of 25 and 15 for each level that
  Bash (36) is above the record's, between 5 and 95. A press adds to a progress half the
  chance and a number below that half, divided by the number of symbols. Past 75 the
  attempt succeeds when a number below 25 is under what the progress is above 75: that is
  outcome 4, and Bash gains from the level and 2 up to twice that less one. Otherwise,
  with 10 chances in the chance and 40 more, the press fails with the outcome that a miss
  of the automatic attempt has, drawn with the chance of Bash. The screen stays open
  after it, and the player can press again unless the lock has jammed. At the host
  outcome 4 deals with a trap and **does not set it off**, and outcome 3 counts for
  wearing out as outcome 2 does (`0056f9f0`).
- **The screen** (`004530d0`) holds the chance between 1 and 99, takes the lockpick from
  three places on the screen itself, has a ring 272 units long, and ends when the member's
  state says so. A lockpick can be chosen or put back until the pointer runs, and makes
  the chance five times its level at the least. The skills are the same, by other
  numbers: 29 for a lock, 30 for a trap and 28 for the second chance. A lock is shown as
  jammed once the state of the member at `03412760` is 2, which is the outcome that the
  host answered (`004c68c0`).
- **The levels of the records.** 105 of the 398 trap records have another level in the
  Steam release, 99 of them a lower one.
- **The treasure** dropped beside the prop is given the level of the record as well
  (`0056eaa0`), and [is made the better by it](treasure.md#how-a-find-is-made).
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

- Whether the loader of a segment (`0043a630`) draws anything while it loads.
- Whether the sound for the way of a door loops.
- Of the screen of a lock or a trap: whether a lockpick wears out. The host puts the item
  back as it came.
