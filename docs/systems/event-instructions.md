# Event instructions

An event is a short script that a trigger starts. This page explains the instructions that give, take, move, hurt and
test things. [Scene logic](scene-logic.md#events) explains how events run, and the instructions for doors, flags,
switches, waiting and travelling. The operands are listed in
[the table of opcodes](../formats/tables/scene-tables.md#event-scripts-eventsdcl-and-eventscod).

**Source:** the code of both versions, the Collector's Edition (`004575d0`) and Steam (`0046f3f0`), instruction by
instruction. They do the same, with [a few exceptions](#the-steam-version).

| Routine | 1.5C | Steam |
|---|---|---|
| Does an object id name something | `00457590` | `0046b940` |
| Launch an effect for an event | `004545a0` | `00469120` |
| Move the listed objects, each frame | `004540a0` | `0046eea0` |
| One frame of a walk, of a circle | `00453cb0`, `00453e30` | `0046ed10`, `00468a70` |
| Push a creature out of a box | `00457330` | `0046b6c0` |
| Is a door on the queue | `00456010` | `0046a6b0` |
| Add a beam of light, end one, draw them | `0045e300`, `0045e370`, `0045e3c0` | `0046d520`, `0046d590`, `0046d5f0` |
| A pool, a fire | `00456200`, `004564c0` | `0046a830`, `0046ef20` |
| Spawn a creature with the tests of the spot, or exactly there | `00465220`, `00465340` | `0047b660`, `0047b770` |
| Set a spawner up, run it for a frame | `0045ca10`, `0045cec0` | `0046bca0`, `0046c110` |
| Move a chessman, set it free, put the puzzle back | `0045e0d0`, `0045e060`, `0045df00` | `0046d310`, `0046d2a0`, `0046d130` |
| The push of an attack | `00426890` | `00425d20` |
| Take an item out of a pack | `0044c250` | `0045f0c0` |
| Give a player an item (message `0x2b`) | `004a93f0`, `004a9140` | `004c3510`, `004c32a0` |
| Drop an item near a spot, make one at a place | `0053d2d0`, `0053d650` | `00570700`, `00570af0` |
| Show a text | `004abda0` | `004c5f10` |
| Set the game's status or end it | `004a7ce0` | `004c1e30` |

What they share:

- **The actor** is the number of a creature: the one inside the area, or the one that used the switch. A trigger that
  follows a flag has no actor, and neither does a special. Creatures 0 to 7 are the player characters. An instruction
  that acts on a player does nothing for any other actor.
- An **object id** that names nothing ends the instruction. The Collector's Edition then shows a line of text and waits
  for the Return key.
- A **position** counts from the origin of the level that is named with it. With −1 as the level, it is a position of
  the world. A level that is not loaded stops the game.

## Items

An instruction looks only at the pack of the actor. An item that another player carries does not count.

- **Has the actor the item** (opcode 30): any entry of the actor's pack will do.
- **Take it** (48, and 49 which is the same): the game empties the first entry with the item, including the whole stack
  in it. An item that is worn or held is taken off first. Two triggers of segment 46 ask for an item (30) and take it.
- **Swap one for another** (80): the old item is taken the same way. The new item is given like any found item, into a
  stack or a free entry, with the line of text for it. A sword that was held is no longer in the hand.
- **Make an item at a bone of a prop** (99): the bone is a [socket](../formats/tables/attachment-table.md#sockets) bone,
  20 for `GemBase` in all fifteen triggers, and the item takes the bone's place and rotation. The item can be picked up
  like any other. The angle among the operands is not read.

**A place for an item.** Each segment has eight slots that can each hold an item that an event has placed (`030d0740`,
Steam `032e56e0`, 64 segments of 8 numbers). The operand `!WOCC…` of the editor is one of these slots. A slot holds the
number of the object, or −1:

- Opcode 72 places an item at an offset from a prop, turned by an angle and not set down on the ground, and keeps the
  item in a slot. If the slot is taken already, the instruction gives a message and does nothing else. Opcode 52 does
  the same at a position, and lets the item fall there.
- Opcode 50 asks whether a slot is free, and empties a slot whose object is gone. Opcode 51 asks whether a slot holds an
  item, or a given item.
- Opcode 53 takes the item out of the world and empties the slot. Opcode 110 says whether the item can be picked up.
- Picking the item up empties the slot too. The slots of a segment are emptied when the segment is loaded, and then read
  back from the state that the game keeps of the segment.

The game uses one slot of one segment, for the Totem of the Tree over a prop of the overworld. There script 92 asks for
the slot with the flags 16 and 17. The slot knows the item only by its place in the list of objects. The overworld makes
its items again when the player comes back to them, so the slot may then name another object or none.

## Effects, sounds and lights

Opcodes 38, 54, 66, 75, 78 and 97 [launch an effect](effects/launching.md#props-and-places)
with a sound and a spell:

- The effect is [a kind of effect](effects/README.md#every-kind-of-effect). A negative number launches nothing.
- The sound is a number of `MONSOUND.DAT`, played where the effect goes to. 0 and below means no sound. The game does
  not load the sound for the event, as it does for opcodes 68 and 113, so the sound is only heard when something else
  has loaded it.
- The spell is given by the number that the spell's record starts with, not by the record's place in the table. 0 and
  below means no spell.

| Opcode | From | To |
|---|---|---|
| 38 | A prop | A number of units above it |
| 54, 75 | A place | A number of units above a prop |
| 66 | A number of units above a prop | The actor, at three quarters of its height |
| 78 | A place | Another place. On the overworld the first is put on the ground and the second counts from there |
| 97 | The bone `EmitBase` of a prop | 2,048 units from it along an angle, level with it |

Opcode 68 plays a sound that has no place: everybody hears it in full. Opcode 113 plays a sound at a prop, at the middle
of the prop's height. That sound is in full within 1,024 units and fades out to 49,152 (`00401a20`). The sounds of both
opcodes are loaded with the segment, like [the sounds of doors](../formats/tables/scene-tables.md#the-sounds-of-doors).

Opcode 90 gives a prop with an emitter the light that the game gives a torch, placed at the emitter. It is two lights:
one [for the models](model-drawing.md#the-lights-that-props-carry), with a range of 16 world units for each unit of its
radius, and one [painted on the walls](level-drawing.md#the-light-that-props-paint). The light stays until the segment
is loaded again. All 17 triggers give a radius of 160.

**Beams of light.** Opcode 103 connects a [socket](../formats/tables/attachment-table.md#sockets) of one prop to a
socket of another with a beam that stays. Both ends are raised by a number of units. The beam keeps the two places, so
it does not follow the props. The type of the beam picks a row of a table (`00611fe8`, Steam `00756498`):

| Type | Half its width | Colour | Opacity |
|---|---|---|---|
| 0 | 32 | 80, 80, 255 | 145 |
| 1 | 52 | 255, 224, 0 | 145 |

The beam is drawn as [the beams of the effects](effects/beams.md#beams) are, with effect texture 101 added to what is
behind it. It is made of quads of equal length: one for every 128 half widths of its length, and at least one. The beam
lights nothing and hurts nobody. There is room for 32 beams, and a saved game keeps them. A type of −1 ends the first
beam with the number that the trigger names. No trigger of the game does this, so 9 beams of segment 45 and 2 of segment
48 stay until the segment is loaded again.

## Pools and fires

Opcodes 39 and 40 act on the actor when it is a player character. An area runs these opcodes in every frame for each
player inside, and a timer of the player's own makes a pool or a fire act only once in an interval. What a pool or a
fire does is given by a row of one of two tables in the executable:

| Pool | What it does | Damage | Every |
|---|---|---|---|
| 0 | Heals fully, and brings back who is dead or turned to stone | | 5 s |
| 1 | Hurts | 1d4 + 4 | 3 s |
| 2 | Poisons at level 15 and hurts as poison | 6d6 + 6 | 2 s |

| Fire | What it does | Damage | Every |
|---|---|---|---|
| 0 | Burns | 1d3 | 0.5 s |
| 1 | Burns, the same at any distance | 3d2 | 0.5 s |
| 2 | Heals by the roll | 1d3 | 0.5 s |
| 3 | Burns | 3d3 + 3 | 0.5 s |
| 4 | Poisons at level 15 and hurts as gas | 3d3 + 3 | 0.25 s |
| 5 | Hurts by 32 and sets the player burning for 8 s; in segment 45, carries who is dead to a place of the first level | | 0.25 s |

- The tables are at `00611218` and `00611498` (Steam `007558e8` and `00755b68`). Each has 32 rows of 20 bytes:
  - the number of dice, their sides and what is added, as three i32,
  - the kind and the level, as two i16,
  - the interval in milliseconds, as an i32.

  Both versions have the same rows, and the remaining rows are 0. The kinds of a pool are 0 heal, 1 hurt and 2 poison.
  The kinds of a fire are 0 burn, 1 heal, 2 burn at any distance, 3 poison and 4 kill.
- With a radius, the damage is full within that distance from the centre and falls to nothing at twice the distance.
  Without a radius, the damage is full everywhere.
- A pool acts for the first time two seconds after the player came in, and a fire acts at once. The timer starts again
  for a player who was outside for a frame.
- Fires 0, 1 and 3 do nothing to a player with [status 13](statuses.md#the-statuses). A fire that is not of kind 2 or 4
  does nothing to a player who is not well.
- The heal of a fire does not get weaker with distance.
- Fire 5 always hurts by 32. Its row says 8d8 + 32, but neither version rolls the dice.

The triggers use pool 1 and fire 5 in segment 45, fire 1 in segment 9, and fires 3 and 4 in segment 47. How much damage
this comes to is explained in [area damage](combat/damage.md#area-damage) and in
[fire and poison](statuses.md#fire-and-wounds).

## Props

An "object" here is a prop or an item that lies in the world. The same instructions move both.

- **Play an action** (64): the prop does one of the [eight actions](prop-animation.md#actions) and then plays its own
  sound, which is heard as far as the sound of opcode 113. The triggers ask for actions 19 and 21, on and off.
- **Swap two** (65): the two objects take each other's position at once. Nothing else is swapped. An emitter goes with
  its prop.

### Objects that move

Two instructions write an object into a list that the game goes through each frame, before it scans the areas. The list
has 128 entries at `030cf420` (Steam `032fadc0`), which a saved game keeps. A moving object tests nothing on its way,
neither walls nor creatures. It takes nobody along, except in the one case below.

- **A walk** (86) takes the object to a position in a straight line, at a speed in world units a second. With −2 for the
  level, which all 37 triggers give, the position is an offset from where the object is, or from where its current walk
  would end. The entry is removed when less than one unit is left. A new walk replaces what the object was doing.
- **A circle** (91) takes the object round a point, at a height, a radius and a starting angle. The speed is a number of
  1,024ths of a turn a second, and its sign gives the direction. Angle 0 is towards +z and 256 towards +x. The object is
  turned by the angle of the circle about the up axis. It is also tilted by that angle, and by 128 more for each entry
  before its own in the list. A circle never ends by itself.

In segment 45, two props of kind 285, isles of shadow, circle with the player. A player character that touches one of
them is moved with it, without a test of the walls (message 199, `004a78a0`). Circling objects have
[lights](level-drawing.md#lights-on-circling-objects) there and in segment 40.

### An area that goes with a prop

Opcode 95 moves the box of an area up or down, so that the bottom of the box is a number of units above the prop. The
height of the box and its place on the map stay the same.

## Pushing creatures out of a doorway

Opcode 89 pushes the actor out of an area while a door moves. 63 triggers use it. Each of them is run by the very area
that it names, a box round a doorway that watches every creature. So nobody stands under a gate that comes down.

- A door counts as moving for as long as an instruction that has it as its first door is on
  [the queue](scene-logic.md#events).
- The push goes away from the middle of the box. It goes along z for a direction of 0 and along x for any other
  direction. In all 63 triggers this is the short side of the box.
- Let H be half the size of the box and d the distance of the creature from its middle, both along that axis. The speed
  of the push is `speed × (H / d − 0.5)`. That is half the speed at the edge of the box, and more and more towards the
  middle. The push never takes the creature past the edge.
- The creature is moved as if it had walked, so [walls stop it](player-movement.md#collisions). A creature exactly in
  the middle is not moved.

## Creatures

### Spawned by an event

Opcode 76 spawns one creature of a kind at a spot. It has its own routines and does not use those of the
[random encounters](random-encounters.md). The creature's target is the actor, or a living player at random when there
is no actor. The operand of [spawn flags](monsters-and-items.md#a-monster) has one extra bit that is not a spawn flag:

- With `0x80` the creature is spawned exactly at the spot, whatever the other bits say.
- Without `0x80`, nothing is spawned where a [box keeps encounters out](../formats/tables/encounter-table.md), or where
  the spot is not [free](random-encounters.md#a-free-spot) within the radius. The creature has noticed the player from
  the start.

### Spawners

Opcode 94 spawns nothing itself. It fills one of 16 records (`030b8ec0`, Steam `032ec420`), which the game then runs in
each frame, after the queue, and keeps in a saved game. 83 triggers use it. A spawner repeats these steps:

1. It waits for its timer.
2. With a limit on its creatures, 1 to 25, it waits while that many of them live.
3. It waits while any creature at all, the player included, stands in its area.
4. It launches its effect, if it has one, and waits the delay.
5. When the area is empty again, it spawns the creature, as opcode 76 does without an actor, and sets the timer to its
   pause.

How a spawner ends depends on two operands: whether it counts, and a state flag.

- **It counts**: once it has spawned as many creatures as its limit and all of them are dead, it sets the flag and ends.
- **It does not count, and has a flag**: it runs for as long as the flag is set.
- **It does not count, and has no flag**: it spawns as many creatures as the most that the kind's roll of
  [how many come at once](../formats/tables/data-tables.md#monsters-d6monsdat) can give. A failed attempt counts too.

Each time, the next kind of creature is drawn from the record of the last kind. With the chance given there, it is one
of the two kinds that [come along](random-encounters.md#how-many) with the last one. When the trigger names a prop, the
effect starts from that prop. For a prop of kind 506, a `Demon Gate Wall`, the creature too appears at the prop's height
plus the offset above it.

One of the 83 spawners never spawns anything. The spawner of trigger 128 of segment 49 has its spot among the beds of
the barracks, where there is [no room](random-encounters.md#a-free-spot) for a creature of that size. Nothing waits for
its flag.

### Making a creature invulnerable

Opcode 93 sets or clears creature flag `0x40` of a creature that is well. A creature with the flag loses no hit points
(`00418630`, Steam `0041e4d0`). The script instruction `vulnerable` writes the same flag. 26 triggers set the flag of
one of their creatures on one state flag and clear it on another.

### Pushing creatures away

Opcode 108 pushes everybody near a point away from that point, the player too, except for one creature. The event that
has this opcode repeats it for as long as a flag is set.

- The strength of the push is the value × 128, plus 3,072, and 5,120 at most.
- Large body types take less of it:

  | Body types | Share of the push |
  |---|---|
  | 8 | a half |
  | 16 | a quarter |
  | 25, 40, 44 and 73 | an eighth |
  | 35, 46, 51, 63, 69, 74, 83, 147 to 150 and 152 | a sixteenth |

  Body types 36, 61, 72, 79 and 146 are not pushed. Monsters 500, 501, 544, 552, 569, 605, 606 and 740 are not pushed
  either, nor is monster 744 while it lives.
- The strength that is left then loses 0.08% for each unit of the creature's weight. The weight counts up to 200.
- The strength is a speed in units a second. Each frame moves the creature by this speed, 819.2 units at most, and takes
  twice the distance moved off the speed. The push ends in the frame that would move the creature by less than 16. So
  the creature travels a little under half of the strength in units, and less far at a higher frame rate.
- A push that comes on top of another push adds to it, up to a speed of 8,192.

### The chessmen

Opcodes 98 and 100 are one puzzle of segment 45 and work nowhere else. Four creatures, the chessmen, each go to and fro
along a row of four squares.

- A square is a state flag: 50 + row × 4 + place. A trigger that follows the flag moves one of the four men a square on,
  whichever row the square belongs to.
- A man whose next square is stepped on is **set free**: it stops ignoring the player and fights. The same happens to a
  man that has moved and then has somebody on the next square of its row, or beside that square in the row before or
  after. Flag 48 is then set, and no man moves any more.
- Flags 40 to 43 say which men have moved, and flags 44 to 47 which were set free.
- Opcode 100 puts everything back. The men go to their starting places, men that died are made again, and the player
  characters are put on eight places before the board. Each character gets effect 123 both where it was and where it
  arrives.

The men do not walk to the board. Once flag 67 is set, their script, 42, teleports each of them to a place 2,509 units
before the first square of its row. There the man fades in, with effect 123 at both ends.

The squares, the starting places and the places of the player characters are tables of positions of the first level:
`00611f28`, `00611e98` and `00611ec8` (Steam `007563d8`, `00756348` and `00756378`). The squares are 2,560 units apart.

## A player

### Gifts to the player

Opcode 23 gives one thing to the actor, if the actor is a player who is well:

| Type | |
|---|---|
| 0 | All hit points and nine cures. The Steam version also fills the mana |
| 1 | Maximum hit points by a number, which may be negative |
| 2 | One more of an attribute, 0 to 5, or of one at random for any other number |
| 3 | A heraldry. One time in two it is Honor (attribute 5) instead. A player who has the heraldry already gets type 0 |
| 4 | One more level of a skill |

The names of the attributes, the skills and the heraldries are in `D6STRING.DAT`, from the numbers 1100, 1800 and 2400
on. The two versions number the skills differently.

When the trigger names a quest value, the gift is given once. The value goes from 0 to 1 with the gift, and a player
whose value is not 0 is healed instead. All three triggers of the game only heal. The editor's description speaks of
spells, but there is no such type.

### Quests

Each player has 256 quest values, which the [scripts of NPCs](npc-scripts.md#state-a-script-can-read-and-write) call
`qflag`: 0 not begun, 1 under way, 2 done.

- Opcode 83 gives a quest value of the actor a new number, if the value has the old number that the trigger names.
  Opcode 106 jumps when a quest value of the actor is a given number. Neither opcode does anything for a creature that
  is not a player character, or without an actor.
- Values 120 and 121 are not quests: segments 47 and 50 use them as the state of a pair of teleporters.

One more rule is in the code and in no table. When one of the monsters below dies (`0041ab40`, Steam `00420390`), two
things happen, wherever the player is:

- the value of the monster's quest goes from 1 to 2 for every player character,
- a state flag **of segment 0** is cleared.

| Monster | Quest | Flag | | Monster | Quest | Flag |
|---|---|---|---|---|---|---|
| 647 | 24 | 70 | | 663 | 48 | 87 |
| 648 | 25 | 71 | | 664 | 49 | 88 |
| 649 | 26 | 72 | | 665 | 50 | 89 |
| 650 | 27 | 73 | | 666 | 51 | 90 |
| 651 | 29 | 74 | | 667 | 52 | 91 |
| 652 | 30 | 75 | | 668 | 53 | 92 |
| 653 | 31 | 76 | | 669 | 54 | 93 |
| 654 | 32 | 77 | | 670 | 55 | 94 |
| 655 | 35 | 79 | | 671 | 56 | 95 |
| 656 | 36 | 80 | | 672 | 62 | 96 |
| 657 | 37 | 81 | | 673 | 63 | 97 |
| 658 | 41 | 82 | | 674 | 64 | 98 |
| 659 | 42 | 4 | | 746 | 77 | |
| 660 | 43 | 84 | | 752 | 78 | 194 |
| 661 | 44 | 85 | | 797 | 80 | |
| 662 | 47 | 86 | | 807 | 81 | |

The Steam version has other quests for two of these monsters, 32 and 85 for monster 648 and 88 for monster 654. It has
more than one quest for four of them: 36 and 89 for 656, 48 and 84 for 663, 53 and 90 for 668, 63, 86 and 87 for 673,
and 64 and 91 for 674.

The death of a monster that was summoned settles nothing. It makes no difference who killed a monster.

The events of the overworld spawn most of these monsters. When a player with the quest under way comes into an area, the
flag is set and the monster is spawned. Nothing is spawned while the flag is set. All of these monsters
[stay](../formats/tables/data-tables.md#the-flags-of-a-creature), so a monster is not lost when the player goes away
from it. The flag of monster 807 is 201, which its death does not clear. Monster 675 of quest 40 is spawned in the same
way with flag 99, and its death settles nothing: the quest is done once the painting that the monster stole, item 341,
is brought back.

## Tests of flags

- **Is a switch on** (67): when the switch is on, the event goes on at the place that the instruction names.
- **A number of four flags** (58): the four flags are read as the digits of a number. When it is the wanted number, a
  fifth flag gets a value.
- **Runes** (96): when the first few of five flags are all 1, a sixth flag gets a value. A rune sets its own flag and
  then tests all flags up to it, so that stepping on a rune before its turn shows.
- **Five places in turn** (101): one of five flags is set. When the named place is the one that is set, the flag moves
  on to the next place. Any other place puts it back to the first. Nothing happens once the last flag is set, or while
  state flag 98 of the segment is clear. The rule about flag 98 is in the code.

Opcodes 58 and 96 only ever write the value for "yes". Something else has to clear it.

## Showing a text and ending the game

- **A text** (28) of the [text pak](../formats/text-and-scripts.md#text-pak), for the player who is the actor, or for
  all players when there is no actor. The time among its operands is not read. In the Collector's Edition the text is a
  window that holds the game until a key or its button is pressed. In the Steam version it is a panel over the game
  until it is closed, and `QUESTTEXT.PAK` has the texts. There is only one such window or panel: a second text takes the
  place of the first. All the triggers that have this opcode are
  [blank records](../formats/tables/scene-tables.md#triggers-d6trignndat), so no event of the game shows a text this
  way. The text of an item that is picked up or used is shown the same way.
- **The end of the game** (84): the player leaves the world, state flag 7 of segment 14 is set, and `endgame.bik` and
  the credits play. The operand of the instruction is not read. Two triggers have this opcode, the same in both
  versions:
  - **Segment 14** is the end of the story. At the end of the last conversation of Galdryn, script 104 sets flag 34 of
    segment 0. Trigger 101 there loads segment 14 a second later. In that segment script 107, Galdryn again, says a
    farewell to a player who comes near and sets flag 6, which trigger 20 follows.
  - **Segment 35** ends the game when a chest is opened, prop 19 of its one level (`DUNGC180AT512`). The chest's record
    in the [table of props that open](../formats/tables/scene-tables.md#traps-d6trapnndat) sets flag 28, which trigger
    42 follows. No trigger of either version loads that segment.

  The Steam version puts a letter for the language before the name of the film, always `E` (`00755728`), so it plays
  `Eendgame.bik`. It ships the same film for `F` and `G`.
- **The status of the game** (109): type 2 ends the game like opcode 84, and type 3 ends it without the film. Type 1
  sets or clears a number (`006a33a4`, Steam `007dab08`) that stops healing. While the number is set:
  - no creature gets hit points back by an amount (a player still [heals by itself](statuses.md#healing-by-itself)),
  - no cure works on a player,
  - a player who dies comes back whole only by item number 600, when it is worn.

  Loading a segment clears the number, and a saved game keeps it. Segment 48 sets it until four creatures of its last
  fight are dead.

## Instructions that no trigger runs

31 of the opcodes that the event scripts use are only in events that no trigger of either version calls. This table says
what those do that are not explained above:

| Opcode | |
|---|---|
| 18 | Drops an item 32 to 64 units from a spot in a random direction |
| 33, 34 | Move the actor to another level, at the same place from its origin, with two waypoints for its route |
| 44 | Asks whether the actor has readied an item from its pack. Nothing was found that sets the player mode that the instruction waits for, so it never jumps |
| 45 | Hurts the actor by four thirds of a number less a random one below half of it, and may poison it |
| 46 | Reads a text and drops it |
| 56 | Sets a flag to the opposite of a number |
| 57, 69 | Look up a waypoint and do nothing with it, so the events that were meant to move somebody there do not |
| 60 | Jumps when a creature is inside an area. The code takes three operands and the one event that uses it gives two, so the code would read the wrong operands |
| 61 | Turns the actor to a waypoint |
| 62, 63 | Give a switch the position of a flag, and a flag that of a switch |
| 70, 74, 87 | Nothing |
| 71 | Gives every object with one number a different number, as for a mask that changes. The object keeps its model |
| 73 | Puts a creature elsewhere, as opcode 59 does with the actor |
| 77 | Shuts or opens a waypoint for creatures |
| 79 | Leaves the world as at the end of the game, without a film |
| 81 | Asks whether the actor wears or holds an item |
| 82 | Puts a prop elsewhere at once |
| 85 | Asks whether a creature of a kind is about, alive or turned to stone |
| 92 | Stops an object that an event has moving |
| 102 | Adds a beam of light between two places, or ends one |
| 107 | Lets one creature pass through one prop, or stops it again |

## The Steam version

- "The overworld" is segment 0 in the Collector's Edition and segments 0 to 3 in the Steam version. This matters for
  setting a spot on the ground (76, 78) and for the list of what the overworld holds (52, 53, 72, 76).
- An object id that names nothing gives no message.
- Opcode 23 of type 2 raises both numbers of the attribute, where the Collector's Edition raises only the first. The
  player's other numbers are then worked out again.
- The other players of a network game are told about opcode 93.
- Opcode 64 passes one more number, 1.0, to the routine that plays the action.
- Opcode 81 looks only at the entries 120 to 139 of the pack.
- Opcode 28 shows its text in a panel, as above, and a monster's death settles [other quests](#quests).

## What this engine does

`odl::simulation::SceneEvents` carries out every instruction that a trigger runs. Of the
[changes of a prop](effects/carried-emitters.md#an-event-changes-a-prop) (41) it does only the first, which shows and
hides a prop or starts and stops its emitter.

Of the instructions that no trigger runs, it carries out only opcode 105. An event may use opcode 93 on a creature, or
opcode 99 to make an item at a prop, on a level where the player is not. The code keeps this and does it when the player
comes there.

What an event says about a prop, or about an item that lies in the world, is kept in `data::SegmentState::Prop`: whether
it is shown, on, or can be used, whose place it has, its walk and its circle. `Simulation::sync_with_events` puts the
prop where the events have it, and carries the player who stands on an isle of shadow. Not as in the game:

- Opcode 64 does only actions 19 and 21, which are all that the triggers ask for.
- An item of the overworld that an event moves would stay where it was placed. No trigger does this.

`Simulation::launch_event_effect` launches the effects of opcodes 38, 78 and 97, and the effects with a spell as
[flights](spells.md) that nobody casts. An effect on a level where the player is not is dropped, and so is a sound at a
prop there. [The audio](audio.md#the-parts) takes the sounds from the simulation. Opcode 90 keeps a light in
`SegmentState::Prop`, and both scenes light the models with it. In a level it lights the walls as a
[moving light](level-drawing.md#moving-lights) without a widening does, which comes to the same as painting it.
`Simulation::beams` places the beams of opcode 103 between their props for every frame, and `scene::show_beams` has them
drawn. Not as in the game:

- Such a light and such a beam are saved, and are still there when the player comes back to the segment. So are the
  torch and the crystal that they belong to.
- Both would go with their props. No trigger moves those props.
- A beam joins only the sockets 7 and 20, the two that the triggers name.

`Simulation::apply_hazard_to_the_player` does the pools and the fires, by the rows that the importer has
[read](../formats/tables/scene-tables.md#tables-of-the-executable). `Simulation::push_away` does the blast, and
`Simulation::fully_heal_the_player` does the healing of a gift. Opcode 109 stops `Simulation::heal` and the cures of a
player. Not as in the game:

- A pool of kind 0 does not bring back the dead, and a player who dies of the burning
  between two turns of fire 5 is not carried away.
- No shield stops the damage of a pool or a fire. The game asks for the way from the player's feet to those same feet,
  so in the game a raised shield stops the damage for a player who happens to look one certain way.
- A gift of type 1 gives nothing, because the code works out the maximum hit points of a player from the player's sheet.
  No trigger has this type.
- The end of the game does not set state flag 7 of segment 14, which nothing reads after that. The film, the credits and
  [the main menu](ui/main-menu.md#what-this-engine-does) follow as in the game.
- A blast pushes only along the ground, and equally far at any frame rate.

`SceneEvents` keeps what the slots hold, as `data::SegmentState::PlacedItem`: the item itself and the prop that the item
is over. `Simulation::sync_placed_items` makes the item lie there once the prop is known. Not as in the game: the slot
always finds its item again, also after the player was away.

`SceneEvents` moves the chessmen from square to square, and `Simulation::move_chessman` and `Simulation::reset_chess`
make the creatures follow. Everything else that the men do comes from their script. Not as in the game:

- Neither the men nor the player fade in.
- The one player character is put on the first of the eight places.
- The men lack the shadow stones that the script has them carry, because [`equipitem`](npc-scripts.md) is skipped. Each
  stone is the key to one pair of doors of the segment.

`SceneEvents` keeps the spawners, and `odl::simulation::Simulation::update_spawners` runs the spawners of the level that
the player is on. The other spawners stand still until the player is there. Not as in the game: opcodes 48, 49 and 80
take one item of a stack and not all of it. No trigger names an item that stacks.

What the death of a monster settles is in `odl::rules::kill_quests_of`, and `odl::simulation::Simulation` does it when
the creature dies.

## Open points

- Whether the Totem of the Tree is found by its slot after the player was away. Only the running game can say.
- What a radius of 0 lets through in the test of a spot (76). Two triggers give this radius.
- Whether walls stop a creature that is blasted away.
