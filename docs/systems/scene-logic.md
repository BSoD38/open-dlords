# Scene logic: areas, switches, traps, triggers and events

This page explains how areas, switches, traps, triggers and events work together in a level or on the overworld. How
they are stored is explained in [the scene tables](../formats/tables/scene-tables.md).

**Source:** the code of the Collector's Edition. Steam loads the same tables. The Steam routines for the event queue,
the doors and moving the player were compared and [do the same](#the-steam-version).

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
| Put the player elsewhere | `004571b0` | `0046b470` |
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

## The parts of the scene logic

A segment's logic is a small network:

- **State flags** record what has happened. There are 256 bytes of them per segment.
- **Areas**, **specials** and **switches** are the inputs. Each of them either writes a state flag or runs a trigger.
- **Triggers** are calls: an event name and its arguments. A trigger runs when an input names it, when the state flag
  that it follows changes, or when an event calls it.
- **Events** are the code: short scripts that all segments share, such as "open a door, wait, close it" or "if a flag is
  set, spawn monsters".
- **Traps** attach treasure, a trap and an optional ambush to a prop that opens.

## What happens in each update

Each update of the scene logic runs three passes in this order: the areas, the specials, and then the triggers that
follow a flag.

### Areas

For each active area the game lists the watched creatures inside the area's box. In most watch modes a creature counts
only while its [condition](creature-behaviour.md#the-modes-of-a-creature) is 0, which means that it is alive and well. A
special of kind 2 treats a creature as gone once its condition reaches 3, which means dead.

Watch modes 0 and 1 have the same effect, except in [Steam's segment 6](#the-steam-version). The eight sheets of player characters and the first eight creature slots have
the same numbers. A player who joins gets the first free number (`0049fe80`), and the player list has the numbers in use
in the order of joining. So the only difference is which of two players inside runs the trigger first.

In segment 45, a player counts in the areas 255 to 266 whatever the player's condition. This rule is in the code and in
no table.

The boxes that carry, throw, pull or push a player are not areas of the scene tables. They are
[force areas](force-areas.md), which a table of the executable has, and a petrified player counts in them too.

Without a trigger, the area's state flag is set according to whether anyone is inside. If someone is inside and the
repeat mode is not 0, the area switches itself off.

With a trigger, the game goes through the creatures inside the area and does this for each one:

1. skips the creature if the trigger's repeat mode is 2 and this player character has already had a turn, or if the
   trigger is inactive;
2. skips the creature if the trigger's condition is 1 and this player character was already inside on the last update.
   The area remembers who is inside as one bit per player character, so a creature that is not a player character runs
   the trigger on every update;
3. runs the trigger's event with that creature as the actor;
4. applies the repeat modes of the trigger and of the area: mode 1 switches the record off, mode 2 clears the player
   character's bit.

### Specials

For each active special the game tests the special's condition:

- Without a trigger, the state flag follows the result. A special that is marked `once` switches itself off the first
  time the condition holds.
- With a trigger, the trigger runs while the condition holds and the trigger is active. Afterwards, a trigger whose
  repeat mode is not 0 is switched off, and so is a special that is marked `once`.

### Triggers following a flag

For each active trigger the game compares the trigger's state flag with the value that it saw last. On a change it runs
the event. With condition 1 it runs the event only when the flag changes to set, and with condition 2 only when the flag
changes to clear. A trigger whose repeat mode is not 0 is then switched off. When a segment is loaded, the value last
seen is 0, so a flag that a switch sets at that moment counts as a change.

Every trigger takes part, including the triggers that areas and switches run, so every trigger holds a flag number. A
trigger without a flag of its own holds 0, a flag that nothing writes.

## Using a prop

A player character can use any prop nearby whose [record](../formats/tables/data-tables.md) has flag `0x04` (`00417b50`,
Steam `0041d900`). The prop does not have to be drawn: 75 of the 368 switches of the levels never are, such as the lock
of a door.

The props compete with the items on the ground, with the [NPCs](npc-scripts.md#who-can-be-spoken-to) and, in Steam, with
the [corpses that hold something](treasure.md). The game takes one thing of all these (`00494bf0`, Steam `004aa4a0`):
the one with the smallest sum of distance and angle from where the player looks, with 1,024 to a full turn. No angle is
too large. A thing behind the player counts 512 more than a thing ahead. Of two things with the same sum, the game takes
the one that comes first in its list.

**The distance** (`004178b0`, Steam `0041d600`) is at most 2,048 world units to a prop or an item, and 4,096 to an NPC
or a corpse. It is measured along the ground, from the feet of the player to the position of the thing.

- The height counts only where the two do not overlap. For a prop or an item the player reaches from the feet to 1,536
  above them, and for a creature no higher than the feet. A prop is twice as tall as the half height of its record,
  which is 512 without flag `0x02`.
- What the radius of a creature or of the prop's record has over 512 is taken off the distance.
- A prop that nothing collides with (flag `0x80000`) is the exception: the player has to come within 2,048 of the middle
  of such a door, however wide the door is.

**The line** (`00494140`, Steam `004a9700`) is clear when nothing solid of the level, doors included, is between the
middles of the two or between their tops. Props never block the line. On the overworld only the ground between the
middles blocks it. The middle of a prop is its half height above its position. For a prop with
[an emitter](effects/carried-emitters.md), the height of the middle is the radius of its model's
[bounding sphere](model-drawing.md#the-lights-of-an-object) instead. That is how a player can use the gate of kind 284,
whose record is taller than the room that the gate stands in.

Four things change the choice:

- An item on the ground that is less than 512 units away goes before everything else.
- A container (record flag `0x10`) and a prop with object flag `0x20000` can only be used from the front: from up to 90°
  to either side of the direction that they face, or up to 34° in segment 46.
- A prop with object flag `0x100000` needs no clear line.
- A prop or an item with object flag `0x40000` cannot be used at all. An item that was shot or thrown has this flag from
  then on (`0048c4e0`).

The object flags come from [the options of a placed prop](../formats/level.md#props), and
[an event](effects/carried-emitters.md#an-event-changes-a-prop) sets and clears `0x40000`. Props of kind 504 that stand
on the overworld have `0x100000` too (`00530c70`, Steam `005628d0`).

The prop that is used then does what its records say. Its [trap](#traps) comes first, as long as the trap is armed.
Otherwise its [switch](#switches) is operated. [A prop that breaks](prop-animation.md#a-prop-that-breaks) is attacked.
Using any other prop that has neither a trap nor a switch does nothing. That is the case for 19 of the 324 chests in the
levels of 1.5C, which never open.

The player plays no action while operating a switch: the key that uses what is ahead asks for the prop and does nothing
more (`00443640`, `004acb90`, `004aca40`; Steam `00453920`, `004c6cb0`, `004c6b70`). Over a lock or a trap the player
[bends](#traps).

## Switches

A switch record connects a prop to a state flag or a trigger. When a creature operates the prop, this happens:

1. A disabled switch does nothing.
2. If the switch has a key and is not unlocked for good, the user must carry the key item. This applies when switching
   on, and with flag `0x20` when switching off too. A user who got here by dealing with the [lock or the trap](#traps)
   of the prop needs no key if the switch has flag `0x40`.
3. The switch changes position.
4. With flag `0x02` the key is used up: one is taken from a stack, or the item is removed. If flag `0x10` is set as
   well, the switch stays unlocked from then on. It also stays unlocked when flag `0x40` has stood in for the key. With
   flag `0x04`, the user gets the key item back when the switch goes off (message `0x2b`), unless the user got here by
   dealing with a lock or a trap. One switch of the files has flag `0x04`, and eleven have `0x40`.
5. Where the switch has flag `0x01`, the prop takes the animation of its new position: it
   [turns on or off](prop-animation.md#actions). Without flag `0x10`, a prop with a second model shows that model while
   the switch is on. With flag `0x08`, the key item that was just taken appears on the prop when the switch goes on, and
   is removed when the switch goes off.
6. The target acts: a state flag takes the position of the switch, or a trigger runs.
7. A switch marked `once` is disabled.
8. The prop's sound plays, or the switch's own.
9. Every other switch of the ring takes the same position, with its animation and sound. The state flags of these
   switches are not written and their triggers do not run.

Events set and toggle switches through a ring routine of their own (`00454a20`). This routine differs in these ways:

- It also writes the state flag of the switch that the event names. It makes the triggers that follow the flag take this
  as a change, even if the flag already had this value (`004549c0`). A trigger target is not run.
- The prop of a switch with flag `0x01` does not turn: it is
  [in the animation of its new position at once](prop-animation.md#actions).
- In 1.5C the prop also shows its second model while the switch is on, whatever flag `0x10` says.

When a segment loads, a switch that starts on sets its state flag.

## Traps

A record of the trap table belongs to a prop, mostly a chest, and makes the prop a plain container, a locked one or a
trapped one. A player who is free to act uses the prop, and the host of a network game answers (`0053c3a0`). The host is
asked when a player opens a container, operates a switch or picks an item up, so no other creature sets a trap off. The
first time, the host rolls the record (`0053be80`):

1. With the harmless chance, the effect mask is cleared.
2. If no effect is left, the state flag of the record is set. Then, with the ambush chance, and if an ambush monster is
   given:
   - The prop opens and drops its treasure, as it does when the record is dealt with.
   - The monster is spawned, and the record is done.
   - The monster stands exactly where the prop is, 160 units higher if the record has flag `0x01`, and looks where the
     prop looks (`00465340`, Steam `0047b770`).
   - The monster is spawned with the [spawn flags](monsters-and-items.md#a-monster) `0x18`. Like a creature of a
     [random encounter](random-encounters.md#each-creature), it has the player as its target and has the flag by which
     the game counts such creatures and takes them away.

   Four records have an ambush, all in segment 48, each with a treasure, a chance of 100 and flag `0x01`.
3. Otherwise, one of the effects in the mask is picked at random and kept.

A record with no effect left is dealt with at once. A record whose effect is 0 is **a lock**, and any other effect makes
it **a trap**: the player bends over the prop (`0053c350`) and [the screen](#the-screen-of-a-lock-or-a-trap) opens with
the effect, the level of the record and whether the lock is jammed. Of the 398 records of each version:

- 54 are plain containers, with effect 0 alone and a harmless chance of 100,
- 28 are locks, with effect 0 alone, no harmless chance and a level from 1 to 10,
- 315 are traps,
- one has no effect.

A player who carries the key of the switch on the prop does not see the lock or the trap: the record is dealt with at
once and the switch is operated with the key (`004551c0`).

When the record is dealt with (`0053c130`), its effect mask and its count are cleared and the state flag is set. The
prop then does what it is for, according to its `D6PROP.DAT` record:

- a container (flag `0x10` at offset 0x20) opens and drops the treasure record beside it,
- a switch prop (flag `0x01`) is operated.

The record is then finished: it sets its flag once, and what has opened stays open.

One rule is in the code and in no table: in segment 6, the props with the object ids 100,005 to 100,010 do not open
while state flag 21 is clear.

### The screen of a lock or a trap

The screen (`0043f9c0`) shows a ring of seven places. Each place has one of nine symbols, all different. The screen also
shows the symbols to find among them. How each version draws the screen is explained in [the UI](ui/lock-screen.md).

- **How many** symbols there are to find depends on the level of the record: one at level 1 or less, two at 2 and 3,
  three at 4 to 6, four at 7 to 10 and five above. For a lock the symbols are drawn at random. Each effect of a trap has
  five symbols of its own, and the first ones of these are taken. So a kind of trap always asks for the same symbols
  (`0043eda0`; [the table](../formats/tables/scene-tables.md#tables-of-the-executable) has a word of nine bits for each
  effect).
- **The chance** of the player is 50, plus 25 for each level that the player's skill is above the record's. The skill is
  Pick Locks (23) for a lock and Disarm Trap (25) for a trap.
  - Three heraldries add to the chance (`004eb3e0`): 10 for the Thief (17), 10 for the Jester (27) and 5 for the Knave
    of Cups (39).
  - A [lockpick](../formats/tables/item-table.md#kinds) that is chosen on the screen adds 25 for each of its levels.
  - The chance is held between 0 and 100.
  - Nothing but a lockpick can be chosen. From a lock, 1.5C opens the pack with the items of category 20 alone
    (`004ed063`, `004dbe80`), and these are the three lockpicks. Steam has a place on the screen for each of the three.
- **The pointer.** Three seconds after the player starts, a pointer runs along the ring. Its speed is 120 units a second
  less 1.12 for each point of the chance, and at least 16. The ring is 195 units long, so the pointer takes 1.6 seconds
  at a chance of 0 and 12 at a chance of 100.
- Until the pointer starts, the symbols of the ring show through by a second chance. It is counted the same way from
  Inspect (24).
- A click on a symbol to find, while the pointer is on that symbol's place in the ring, finds the symbol. When all are
  found, that is outcome 0.
- A click on a symbol while the pointer is not on its place ends the attempt, and so does the pointer reaching the end
  of the ring. For a trap that is outcome 2. For a lock a number below the chance is drawn: if it is above the level and
  5 more, it is outcome 1, otherwise outcome 2.
- **The automatic attempt**, which the button BASH starts, makes the player try without any clicks. Its chance is the
  player's Intellect, plus 5, plus twice the amount by which the player's Strength is above five times the level. The
  chance is between 1 and 90. A player has two numbers for each attribute, and these are the second ones (0x49 and 0x45
  of the player's sheet). The pointer starts at once, at the speed of that chance. Each symbol to find that the pointer
  reaches is found with that chance in percent. When all are found, that is outcome 4. The first symbol that is missed
  ends the attempt with outcome 3. For a lock it is outcome 2, unless a number drawn below the chance is above the level
  and 5 more.
- Leaving the screen gives no outcome, and the record stays as it is.
- **The player at the prop.** As the screen opens, the player character goes into a [mode](creature-behaviour.md) of its
  own, 16, and starts action 57 (`0053c350`, Steam `0056f5d0`). The player bends over the prop in a looping animation of
  the whole body, `…_idle_disarm_trap`, eased in over 0.3 seconds. In that mode the player does not walk, and can
  neither attack, raise a guard nor use an item, because the game allows these in the modes 0 and 1 alone (`0048ed70`).
  A hit that staggers the player puts the player into mode 12 as at any other time. When the stagger is over, the player
  stands, with the screen still open. Leaving the screen sets the mode to 0, and the player stands again.

The numbers of the skills and the heraldries are the numbers of
[their names in `D6STRING.DAT`](event-instructions.md#gifts-to-the-player).

### The results of an attempt

The outcome goes to the host in a message, with the object, the effect and the lockpick that was chosen (message `0x8b`,
sent by `004ac8d0`). The host answers it (`0053c650` for outcome 0, `0053c7a0` for the others):

| Outcome | A trap | A lock |
|---|---|---|
| 0 | It is dealt with. Disarm Trap and Inspect each gain a number of points, from the level and 5 up to twice that less one, as long as the skill is below the level and 2 more (`004eb2d0`) | It is dealt with |
| 1 | | Nothing |
| 2 | It goes off. A record that wears out counts it | The lock jams |
| 3 | It goes off | Nothing |
| 4 | It goes off, and is dealt with | It is dealt with |

A trap that goes off (`0053c0e0`) launches [a missile with a spell of its effect](effects/launching.md#props-and-places)
at the player, from 512 units above the prop. The spell is cast at the level of the record, 1 at the least, which the
missile carries as a negative number. The spell does not use that number: its damage and its times are
[those of the spell's own level](spells.md#how-a-spell-scales) (`0041c680`, `0041c980`). The trap stays armed.

A record that wears out is dealt with when it goes off by outcome 2 with a count above twice its level. That is the next
time it goes off after it has gone off twice its level and once more.

A lock that is jammed has a count of −1. The screen then offers nothing but to leave, so the prop stays shut.

**The lockpick that was chosen is used.** For the outcomes 0 and 2 of the player's own attempt, the message carries the
place of the lockpick among what the player carries. A miss at a lock, outcome 1, sends no message, and the automatic
attempt sends no place (`0043f000`; Steam `0044cde0`, for its Bash as well).

Before the host answers, it takes one off that lockpick (`004ac7d0`, Steam `004c6910`). It does this with the routine
that takes what is used off a stack, which [a use](inventory.md) of an item goes by too (`00422c30`, Steam `00424840`).
The record of a lockpick has a quantity of 3, so a pack of lockpicks is a stack of three, and the pack is gone with the
third.

## Events

An event runs with the arguments of the trigger that called it and with an actor, which is the creature that set it off,
or none. Instructions run one after another:

- An instruction names its operands by position in the trigger's arguments, so the same code serves every trigger that
  calls the event.
- A jump instruction tests something and continues at its target when the test passes.
- An instruction that takes time, such as moving a door or waiting, is put on a queue and the event stops. When the
  action finishes, the event resumes at the next instruction. The queue holds the trigger's arguments, so several
  triggers can be in the middle of the same event at once.
- Opcode 1 ends the event, and opcode 2 leaves it early.

An event can call another trigger (opcode 55). The called trigger runs at once, inside the
caller, and its repeat mode is applied afterwards.

The queue has room for 128 instructions, and the game stops with `MAX QEVENTS` when it is full. An entry holds:

- where the event goes on,
- the actor,
- where the trigger keeps its arguments. An instruction that has something to remember writes it into the trigger's own
  record.

Each frame the game carries out every entry, and an event goes on in the frame in which its instruction is done. A wait
(opcode 7) is done in the frame whose time is at least what is left of the wait.

What the instructions that work neither doors nor flags do is explained in
[event-instructions.md](event-instructions.md). The format page has
[a table](../formats/tables/scene-tables.md#event-scripts-eventsdcl-and-eventscod) of all instructions. `EVENTS.DCL`
keeps the editor's description of each event, which says what the event is for; `dltool events` prints the descriptions.

## Doors

An instruction that moves a door stays on the queue until the door has arrived. Each frame it moves the door by the
speed × the frame's milliseconds ÷ 35, the way [level drawing](level-drawing.md#doors) describes, and it starts the
sound of the door with the first move. The last four of the trigger's arguments belong to the instruction itself: the
sound, the handle of the sound that plays, whether that sound has started, and whether the door is on its way back.

- Before an instruction that moves a door is queued, every queued instruction with the same first door is dropped. A
  door does what it was told last, and the event that waited for the door before does not go on.
- **Open or shut** (opcodes 5 and 6): once the door is at its end, the waypoint that is named is opened or shut and the
  event goes on.
- **The sound** (`0045acf0`). With the first move the game plays the movement sound of the instruction's
  [row](../formats/tables/scene-tables.md#the-sounds-of-doors), once and without a loop, and keeps its handle. On
  arrival, a row with a sound for the arrival stops the first sound and plays that one. A row without one lets the first
  sound play out. A sound is played at the middle of the door's box (`00452320`). It is not played at all when that
  point is more than 24,576 units from the creature that the game follows (`0045ac40`).
- When the door has [crushed somebody](player-movement.md#doors), it goes all the way back
  and then comes again.
- **Two doors** (35 and 36) move together. The instruction is done when the first door has arrived, and both doors go
  back when either is blocked.
- **A limited way** (47): the instruction adds the speed to the distance gone once a frame, whatever the frame's time,
  and is done when that distance reaches the distance asked for. So the door goes the whole distance at 35 ms a frame,
  and less far at a higher frame rate. A door that meets its end first has arrived too. The direction among the
  arguments is then set to shut after opening and to open after shutting, so that the trigger sends the door the other
  way the next time. A door that is blocked has its direction turned round at once.
- **While a flag is set** (105): the door moves the way its direction says in every frame in which the flag is set. When
  it meets its end, it is put back to where it is shut. So towards open it goes round and round, and towards shut it
  stays shut. Nothing turns the door back when it is blocked. The event goes on once the flag is clear, and the door
  stays where it is. No trigger of either version calls the one event that has this instruction, `@STATEROTENT`, so the
  game never does any of this.

## Moving to another place

Opcode 59 puts the actor at a position (`00457060`). It adds the origin of the level that is named, looks for a free
spot near that position, and puts the actor on the ground under it when the last argument says so. The levels of a
segment are all loaded together, and this opcode is how the player goes from one level to another: a door or an area
between two levels moves whoever comes. Opcode 111 does the same with every player character (`004571b0`).

Opcode 42 asks for another segment, and the game's main loop changes to it. The routine that does this (`004442f0`)
unloads the segment (`0043d4d0`), runs the loader (`0043a630`) and places the player. It does no fading itself. The
arrival is explained in [segment-table.md](../formats/tables/segment-table.md#changing-segment).

The scene tables of a segment are read from their files each time the segment is loaded (`0045c810`). For a segment that
the player has been in, [what became of it](../formats/saved-games.md#the-state-of-a-segment) is read next (`00515fd0`)
and overrides the tables: the areas, switches and triggers are as the player left them. The state flags of every segment
stay as they were.

## The relics of Talendor

Segment 12 is the shrine of Talendor. It has five pedestals, one for each of the five relics of the story. A relic that
a player puts on its pedestal stays there, and every player of the game gets an award for it. The pedestals work by the
tables of the segment. The award is a rule in the code of the game, and no table has it.

**Placing a relic.** The pedestals are the props 4 to 8 of the level. Each has a [switch](#switches) with a key item and
a state flag:

| Prop | Key item | State flag |
|---|---|---|
| 4 | 115, [Galdryn's Horn](inventory.md#galdryns-horn) | 3 |
| 5 | 215, a rod | 4 |
| 6 | 305, a shield | 5 |
| 7 | 277, robes | 6 |
| 8 | 309, a ring | 7 |

The five switches have the flags `0x02` and `0x08`, and are marked `once`. A player who uses a pedestal with its relic
in the pack loses the relic. The relic shows on the pedestal, the state flag is set, and the pedestal is disabled. Flag
13 turns the five switches off (triggers 18 to 22), and the relics go from the pedestals.

**Asking for the award.** [Script 9](npc-scripts.md) runs the NPC that speaks in the shrine. For each of the flags 3 to 7
that is set, the script moves its NPC over that pedestal once, and sets flag 11 of the segment.

**The award.** In each update of the scene logic, before the areas are scanned, the game looks at flag 11 in segment 12
(`0045d1e0` and `004ece90`, Steam `0046c410` and `004fe1c0`). When the flag is set, the game clears it and gives an
award to every player character that is in the game, alive or dead. The two versions differ only in where the points
go.

Each player character counts its own awards, and [a saved game keeps the count](../formats/saved-games.md#the-character-sheet)
with the character. What an award gives goes by that count and not by the relic:

| Award | Gives | Effect | Cue |
|---|---|---|---|
| The first to the fourth | 25,000 points × the count, and 3 on each of the six attributes | Kind 96 | 34 |
| The fifth and any later one | Nothing | Kind 125 | 38 |

So the four awards give 25,000, 50,000, 75,000 and 100,000 points, whatever the order of the relics. A character that
joins later starts with the first award.

- **The points** do not count towards [the level](character-growth.md) in either version. In the Collector's Edition
  they are points to spend. In Steam they go to the bank, which buys skill points.
- **The attributes** go up in both of their numbers, the one in use and the one without gear. Steam then works the sheet
  out again (`004c4860`). The Collector's Edition does not (`004aa5f0`). *Inferred:* there the most hit points stay
  as they were until the sheet is worked out next, as when the character page opens (`004ec760`).
- **The effect** is [put at the body](effects/launching.md#hits-and-what-they-do) of the player character, three quarters
  up, and stays with it (`0041b340`). The sound is at the position of the player character, in
  [category 4](audio.md#categories).
- The rule shows no text. The lines about the award are those of script 9.
- In a network game the host runs the rule, and sends each award to the machine of its player as message `0xE5`
  (`004aa6a0`, Steam `004c4950`).

## What this engine does

`odl::simulation::SceneEvents` runs the logic of one segment, on whichever of its levels the player is: the areas, the
specials that wait for deaths, switches with their rings, the locks and the traps of props, and triggers with their
events. Which instructions of an event it carries out, and which it skips, is listed in
[event-instructions.md](event-instructions.md#what-this-engine-does). Instructions that wait are on a queue as in the
game, but without its limit.

`SceneEvents` hands on what the events cannot do themselves:

- The doors to move, the waypoints to open or shut, the creatures to spawn or to put elsewhere, and the props to show,
  to turn or to move go to the level that they are on.
- The place where the player is to go goes to [the program](../playing.md).

`odl::simulation::WorldFlags` has the state flags, which the
[scripts of NPCs](npc-scripts.md#state-a-script-can-read-and-write) share.

`odl::simulation::Simulation` is a level or the overworld with everything that goes on in it: the scene logic, the
[creatures](creature-behaviour.md#what-this-engine-does), the [props](prop-animation.md#what-this-engine-does) that
turn or move and the [doors](level-drawing.md#doors). It wakes the creatures, turns the props and opens the containers
as the scene logic says, and `use` makes a player character use a prop. It leaves the choice of that prop to the caller.
`odl::level::MovingDoors` moves each door that an event sends at the speed of that event, alone or with a second door,
and the simulation tells the events when a door has arrived. A long frame is run in steps of a thirtieth of a second.

For a prop that an event moves, the code keeps how far the prop is from where it was placed
(`SceneEvents::prop_offset`), and the scene that has the prop says where that place is. A prop that was
[swapped](event-instructions.md#props) counts from where the other prop was placed, so two props of a level where nobody
has been yet can be swapped too. A prop that [goes round a point](event-instructions.md#objects-that-move) is kept by
its circle. The scene draws a prop where the events have it, with its emitter, and creatures collide with it there: the
player goes under a gate that has gone up. The light of the prop stays where it was, as in the game. On a level, an item
that lies there moves in the same way.

`SceneEvents::state` gives [what became of the segment](../formats/engine-saves.md#what-became-of-a-segment), and a
`SceneEvents` that is made with this state goes on from there. What the state says of switches, traps and props goes to
each level as an outcome once more, and `Simulation::settle` makes a level show it as long over. A prop of the overworld
is made after that outcome, when its block is loaded, and `SceneEvents::has_turned_on` tells `Simulation::add_prop` how
the tables have left it.

`odl::rules::LockAttempt` is [the attempt at a lock or a trap](#the-screen-of-a-lock-or-a-trap) by the rules of either
version, apart from any screen. It covers:

- the chances of the player,
- the ring and the symbols to find,
- the countdown and the pointer,
- a click on a symbol,
- the lockpick,
- the button BASH, which makes the player try without clicks under the rules of the Collector's Edition, and adds to the
  progress under Steam's.

It gives each outcome by its number and says where the pointer is, in places of the ring, so that either screen can show
it. A step can be longer than a frame of the game: the pointer takes only what is left of the step once the countdown is
over, and a player that tries without clicks tries every place that the pointer has passed.

`SceneEvents::operate` rolls the record of a prop at its first use. A record that is left without an effect is dealt
with at once. With the ambush chance it names its monster, which the `Simulation` spawns at the prop as it spawns the
creatures of an encounter. A lock or a trap waits: each use gives it out (`take_attempt`) until an outcome deals with it
(`conclude`). `conclude` does to the record what [the table above](#the-results-of-an-attempt) says for the version.
`Simulation::conclude` adds the experience of the skills, with that of Bash for Steam's outcome 4, and takes one off the
stack of a lockpick that helped the player's own attempt. A trap that goes off sends its missile at the player from
above its prop.

The game program makes the attempt when the prop is used (`Play::use`), steps it every frame, gives it the lockpick that
the player chooses (`Play::choose_for_lock`) and gives each outcome to `conclude`. The attempt is over:

- with an outcome that ends it,
- when the player leaves,
- when the player dies,
- when the player is turned to stone under Steam's rules,
- when the player is put elsewhere.

For as long as the attempt lasts, the player bends over the prop (`PlayerCharacter::set_working_at_prop`): the player plays
action 57 and neither walks, turns nor acts. A medium or heavy stagger and a hold end that, and the attempt goes on.

[The lock screen](ui/lock-screen.md#the-lock-screen) of the Collector's Edition plays the attempt, as does
[that of Steam](ui/lock-screen.md#the-lock-screen-of-steam) or [a plain window](../playing.md#the-windows). The viewer
answers every attempt with outcome 0. A player with the key of the switch on the prop passes the lock or the trap.

The game can also open the screen for an item that lies on the ground (1.5C `004a95c0`), but no record of either version
is on one. Here a lock or a trap on such an item would be dealt with as the item is picked up, without the screen.

What a record has rolled is saved with the segment, as the game saves it: a lock or a trap that waits keeps its effect,
stays jammed and has gone off as often as before when the player comes back or a game is loaded.

The keys of [the switches](#switches) follow the rules above, for the player character. A switch that lacks its key
stays as it is. `SceneEvents::take_notices` tells the player that a key is asked for, used or given back, as the game
does. A key that a switch holds is one of `odl::simulation::GroundItems` that nobody can pick up.

The pedestals of [the relics of Talendor](#the-relics-of-talendor) are such switches. `Simulation::give_relic_award`
(`engine/simulation/relic_awards.cpp`) answers flag 11, and `rules::Growth::give_relic_award` gives the award to the
player character. The award goes by the version that is played, as
[the growth of a character](rulesets.md#what-the-settings-do-not-change) does. `data::Character::relic_awards` is the
count of the awards. It is in [a saved game](../formats/engine-saves.md#the-character-of-a-player), and a saved game of
the original gives its count. The most hit points follow the attributes at once, in the Collector's Edition too.

Events that call each other in a circle end after 4,096 instructions. No file has such events.

Not there:

- specials about the clock and about items,
- messages and everything else that events do,
- the sound of a switch that is a part of the level. Such a switch is silent here: the game would play the sound of its
  record at the door, and every record has 0.

A door of opcode 47 goes as far as it does in the game at 35 ms a frame, at any frame rate. A creature that an event
sends to another level stays where it is.

Two rules of segment 45 are in the game's code and in no table: flag 137 is set once 126 and 136 are, and
[some areas](#areas) count a player whatever the player's condition. `SceneEvents` has both. The areas are the ones
far under the isles, and their trigger is a [fire that kills](event-instructions.md#pools-and-fires): so the fire also finds a player who is dead
already, and puts the body at the start of the first level, as it does for one whom it kills.

## The Steam version

The Steam routines of the table at the top were compared with those of the Collector's Edition. These things match:

- They queue, carry out and drop the same instructions case by case.
- They search for a free spot in the same steps (from 128 units out, 128 at a time, up to 4,096).
- They put the player round a circle of 1,280 units in the same order.
- They change segment in the same sequence.
- The interpreter has the same 113 opcodes, and the opcodes that the engine runs do the same.

The routines for the areas, the specials, the triggers of a state flag, the use of a prop and the switches do the same,
except for the first two points in the list below. These things differ:

- **Areas of segment 6.** Watch mode 0 counts only the characters of the player whose machine asks. The Steam version
  has two areas there with mode 0 where the Collector's Edition has mode 1.
- **Specials of kind 2.** When no creature of the level has an object id, the game looks for it among the creatures of
  the overworld. The Collector's Edition does this in segment 0 alone, and the Steam version in segments 0 to 3.

- **A trap that is forced.** The automatic attempt is gone. In its place, the player forces the lock or the trap, press
  after press.
  - The chance is 25, plus 15 for each level that Bash (36) is above the record's, held between 5 and 95.
  - A press adds to a progress: half the chance plus a number below that half, divided by the number of symbols.
  - Past 75, the attempt succeeds when a number below 25 is under the amount by which the progress is above 75. That is
    outcome 4, and Bash gains from the level and 2 up to twice that less one.
  - Otherwise, the press fails in 10 cases out of (the chance plus 40). It then has the outcome of a miss of the
    automatic attempt, drawn with the chance of Bash. The screen stays open after it, and the player can press again
    unless the lock has jammed.
  - At the host, outcome 4 deals with a trap and **does not set it off**, and outcome 3 counts for wearing out as
    outcome 2 does (`0056f9f0`).
- **The screen** (`004530d0`) differs:
  - It holds the chance between 1 and 99.
  - It takes the lockpick from three places on the screen itself.
  - It has a ring 272 units long.
  - It closes once [the condition](creature-behaviour.md#the-modes-of-a-creature) of the player is not 0: when the
    player is dead or turned to stone, as a trap that a Bash has set off can leave the player. The screen of the
    Collector's Edition does not look at the condition.
  - A lockpick can be chosen or put back until the pointer runs, and makes the chance five times its level at the least.
  - The skills are the same, under other numbers: 29 for a lock, 30 for a trap and 28 for the second chance.
  - A lock is shown as jammed once the state of the player at `03412760` is 2, which is the outcome that the host
    answered (`004c68c0`).
- **The levels of the records.** 105 of the 398 trap records have another level in the Steam version, and for 99 of them
  the level is lower.
- **The treasure** that is dropped beside the prop is given the level of the record as well (`0056eaa0`), and
  [that level makes it better](treasure.md#quality-and-bonuses-of-found-items).
- **Who rides a lift.** For a door that slides, both versions look for what stands on it with a probe down from the
  feet, 4 level units long. The Steam version does otherwise for a door that slides up and down: its probe starts 1
  level unit above the feet and reaches 32 below (`004674e0`).
- **Who is pushed on.** In the Steam version one object of segment 45 does not push others on (`0052edb0`).
- **Arriving.** A player that is placed after a change of segment looks 45 units down in the Steam version and 60 in the
  Collector's Edition (`00449380`, `00440d80`).
- The table of [the sounds of doors](../formats/tables/scene-tables.md#the-sounds-of-doors) is
  shorter.

## Open points

- Whether the loader of a segment (`0043a630`) draws anything while it loads.
- A petrified player. The engine counts one in every area, where the game counts only a player whose condition is 0.
  The fires of kinds 2 and 4 skip a petrified player here. Both were seen while the rules of segment 45 were read, and
  neither has been followed up.
- Four props of level 1 of segment 47 (objects 59, 14, 18 and 263) act on the player who uses them (`00460500`): two
  heal and cure, and two give an effect that lasts 60 seconds. The engine does not have them.
