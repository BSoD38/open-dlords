# Random encounters

This page describes how the game makes creatures appear around the player: which creatures, how many and where. [The
segment table](../formats/tables/segment-table.md#the-random-encounters) describes when the game does this, and [the
encounter table](../formats/tables/encounter-table.md) has the lists of monsters.

**Source:** the code of the Collector's Edition, compared with Steam, which has [a few differences](#the-steam-version).

| Routine | 1.5C | Steam |
|---|---|---|
| Decides on an encounter | `004653f0` | `0047b810` |
| Spawns the creatures | `00464540` | `0047a870` |
| Counts the creatures spawned this way | `004637e0` | `004799e0` |
| The table of a place | `00463350` | `00479430` |
| Whether a box where no encounter starts holds the player | `00463690` | `00479840` |
| Whether a box where none is put holds a spot | `00463540` | `004796a0` |
| A spot on the overworld | `004641f0` | `0047a3c0` |
| A spot in a level | `004d5b60` | `004f2fd0` |
| Whether a spot is free | `00463bb0` | `00479d80` |
| Whether a spot is in water | `004644d0` | `0047a6c0` |
| A living player character at random | `00463f30` | `0047a100` |
| Spawns one creature | `00510720` | `005323f0` |

"Random below `n`" means an integer from 0 to `n − 1`, each equally likely.

## What starts a spawn

Two callers ask the routine for creatures: a random encounter and event opcode 27. Each hands it a player character, a
position, a monster, the [spawn flags](monsters-and-items.md#a-monster) of the creatures, a number of cells and a count.

| | A random encounter | Event opcode 27 |
|---|---|---|
| Player | The one the encounter is for | A living player at random |
| Position | Chosen by the routine | The event's, in world units from the origin of its level, or of the world for level −1 |
| Monster | Drawn from the tables | The event's |
| Spawn flags | `0x10` | The event's, and `0x10` |
| Cells | 25 | The event's; 0 stands for 25 |
| Count | None | The event's; 0 stands for none |
| Set on the ground | Yes | Unless the event's last argument is not 0 |

Opcode 27 is the script `@MAKEMONSTER` of `EVENTS.DCL`, "Generate Monsters". 195 triggers of the Collector's Edition run
it, in 13 segments, and 53 of them are on the overworld. Its arguments are the monster, the position, the level, the
spawn flags, the cells, the count and the flag that leaves the position as it is.

In a network game only the host spawns creatures.

## Where they are put

**In a level** the routine picks a [waypoint](../formats/level.md#waypoints-nvs-and-l2n) of the level that the player is
in.

1. It starts at the waypoint nearest to the player that the player has a clear line to (`004d6a00`).
2. It goes from waypoint to waypoint by their links (`004d58a0`). It uses only waypoints that creatures may use and that
   are 512 wide or have no width.
3. A waypoint is good when [its spot is free](#a-free-spot) and no living player within 28,672 world units of it has a
   [clear line](creature-behaviour.md) to it (`00464410`).
4. The routine keeps the good waypoints that are linked to a good one, 10 at the most, and takes one of them at random.

If there is none, there is no encounter. The creatures face the player.

**On the overworld**, and wherever the player is in no level, the spot is 36,864 world units from the player. The
routine first tries the direction that the player faces, and then the directions at 128, −128, −256, 256, 384, −384 and
512 units of angle from it, in that order, where 1024 units are a full turn. It takes the first spot that meets all of
this:

- it lies at least 4,096 units inside the four by four blocks of terrain that are loaded;
- once set on the ground, it is free within 1,024 units;
- no player is within 28,672 units of it.

If no spot does, there is no encounter.

A monster with [flag `0x80000`](../formats/tables/data-tables.md#the-flags-of-a-creature), which can hide in the ground,
comes nearer on the overworld. The routine looks for a second spot in the same way at 10,240 units, with no least
distance from the players. It takes the second spot if there is one and no box keeps creatures out of it.

An event gives the spot itself, and the creatures face against the player's heading.

Then the following happens for both a random encounter and an event:

- A spot inside one of [the boxes where none is put](../formats/tables/encounter-table.md#areas-without-encounters)
  ends the encounter.
- The spot is set on the ground, unless the event says not to.
- The routine notes whether the spot is in water. This counts only in segments 0, 44, 45, 47, 48 and 49. There every
  creature of the encounter is put in water if the spot is in water, and out of water otherwise.

### A free spot

A spot is free for a creature (`00463bb0`, with a radius of 544) when:

- on the overworld, it is on the map;
- the level there is the one that the encounter is in (or, on the overworld, there is no level there), and the spot is
  inside the level's solid;
- it is not within the bounds of a prop with [a path map of its
  own](../formats/tables/data-tables.md#the-flags-of-a-prop) (flag `0x80`), unless the prop has flag
  `0x8000000` too and its path map leaves room there (`00463a80`, `00463960`);
- no other object of the cells around it is in the way. Such an object is a prop that collides, or a creature that is
  not dead. Each counts as an upright cylinder with the radius and the height of its record, whatever the shape of its
  model. It is in the way if it is within the sum of the two radii, its lower end is less than 2,048 units above the
  spot and its upper end is more than 32 units below the spot.

## Which monster

The routine draws a number below 100 to pick the column of the table: below 60 the first column, below 90 the second,
otherwise the third. Then:

- **In water**, one of the four rows of [a table of the water](../formats/tables/encounter-table.md#the-tables-of-monsters) is
  drawn. The table is table 0 in segment 44, table 1 in segment 49 and table 2 in the other segments.
- **Elsewhere**, the place has [a table](../formats/tables/encounter-table.md#which-table-a-place-has): the block of the
  overworld, or the level of the segment. One of its six rows is drawn. Table 0, or a table past 45, ends the encounter.

If the row has no monster in the column that was drawn, the encounter ends.

## How many

The routine first draws the *strength* of the encounter:

1. The strength is 1 with two chances in three, otherwise 0.
2. It gains one with one chance in ten. For an event, if that fails, it gains one with 9 chances in 100.
3. The *size* of the group is the number of players plus a third, rounded down, of the number of creatures that players
   summoned (`00463900`).
4. If the size is above 1, a number below 2 is added to the strength. If the size is above 2, such a number is added one
   time in two, and again one time in two if the size is above 4.
5. With a [difficulty](../formats/configuration.md#gameoptdat-collectors-edition) factor below 1 the strength is halved,
   rounded down. With a factor above 1 it gains one.

If an event asks for a count above 1, a number below the size of the group is added to the count.

Without a count, an encounter spawns 12 creatures at the most. On the overworld, for a player of level 1 or 2, the limit
is lower. It is the sum of:

- the player's level;
- a number below 2;
- the player's experience divided by 500;
- a number below the number of players;
- one, with a difficulty factor above 1.

The limit is at least 1, and it is 12 when the sum is 12 or more. One more creature is allowed, up to 12, when the first
monster that is drawn has [body type](../formats/tables/body-table.md) 21, the rat.

The creatures come in groups. For each group:

1. The first creature of the monster takes the next free cell.
2. The game makes the monster's [roll for how many come at once](../formats/tables/data-tables.md#monsters-d6monsdat). If the
   highest result of that roll is above 1 and the strength is above 1, the game adds one and a number below the
   strength. With a strength above 2, it also adds a number below the strength plus the number of players.
3. The other creatures of the group take the cells that follow, each for a living player drawn at random, until the
   group is complete. The group ends early when the count or the limit above is reached, at the last cell, and when 25
   creatures spawned this way are about.
4. If the strength is above 2, a number below 2 is taken from it.
5. Without a count, the encounter ends once the number of groups spawned is greater than the strength. With a count, it
   ends once that many creatures have been spawned.
6. Another group comes with the monster's chance for it, in percent: a number below 100 has to be under the chance.
   - The chance is 10 higher for each group by which the strength is ahead of the number of groups spawned, and 10 lower
     for each group by which it is behind. A chance of 100 or of 0 does not change.
   - The new group is of the monster that the record names, or one time in two of the second monster that it names.
   - If the chance fails, an encounter with a count goes on with the same monster, and an encounter without a count
     ends.

An encounter of strength 0 is therefore one group, and an encounter of strength 2 has up to three groups.

### The cells

The creatures stand in a square of five by five cells around the spot, and the spot is the middle of the middle cell. A
cell is 1,280 world units wide, or the monster's radius plus 256 where that is larger. The creatures take the cells in
[the order that the executable gives](../formats/tables/encounter-table.md#where-creatures-stand), a spiral from the
middle outwards.

A cell is skipped when its spot, set on the ground from 512 units above, is not [free](#a-free-spot), or when it is in
water and the encounter is not, or the reverse. In a level, the spot for any creature after the first of a group also
has to have a [clear line](creature-behaviour.md) to the spot of the encounter. An event's number of cells ends the
encounter once that many cells have been tried.

The width of the cells, the rat's extra creature and the limit on bystanders below are taken from the first monster's
record only where the game already holds that record in memory. On the overworld it always does. Elsewhere it does when
a creature of the kind has been spawned before.

### Each creature

- The factor that [scales a monster with the difficulty](../formats/configuration.md#gameoptdat-collectors-edition) is
  raised for the creature by a tenth of a number below the strength plus one (`00603be4`, read by `00492b60`). [What the
  factor scales](statuses.md#difficulty-and-monster-strength) is on a page of its own.
- The creature gets flag `0x4000000`, by which the game counts the creatures spawned this way.
- The routine that spawns it gives it the player as its target, so it comes at the player from where it stands
  (`00510720`, by `005106e0` and `0048f0d0`). `00463880` then puts it among the objects of its cell again.
- On the overworld it joins the list of the overworld's creatures (`00530350`), so that it is taken away when the player
  is far.
- In a network game the host tells the other players about it (`004a64b0`).
- The name of the first creature of each group is kept in a list (`030b4d60`, 23 bytes a name, counted at `006b0194`).
  It is not known whether anything reads the list.

A monster with [flag `0x800000`](../formats/tables/data-tables.md#the-flags-of-a-creature) is a bystander. It starts no
encounter while more than two bystanders spawned this way are about.

### When spawned creatures are removed

A creature spawned this way is taken away when the player has left it behind, unless its monster
[stays](../formats/tables/data-tables.md#the-flags-of-a-creature) (`00497340`, Steam `004b1110`):

- on the terrain, once no player is within 98,304 world units of it;
- in a level, once no player is within 49,152 units and none has a [clear line](creature-behaviour.md) to it.

When the player leaves a segment, the routine that writes the segment's state strikes off the creatures spawned this way
that do not stay (`00531460`). A saved game has the living ones.

While a player talks with an NPC, [no creature does anything](creature-behaviour.md#which-creatures-are-active) (`00497230`,
Steam `004acd20`). The same routine also holds a creature that was spawned this way and that no player is within 49,152
world units of, for as long as the count of a talk is above 0 (`00778b94`). A talk sets that count to 0 when it ends, so
this happens only where the count runs outside a talk.

## The Steam version

The Steam routine is the same, except for the following:

- **The size of the group** is the number of players, and one more with one chance in five for a player above level 4.
  Summoned creatures do not count.
- **The difficulty** has four factors in Steam: 0.65, 1, 2 and 3. The strength gains one with a factor above 1, and one
  more with a factor above 2. As the host of a network game the routine uses the setting of the session instead
  (`0047a720`).
- **Water** counts in segment 1 as well. This gives that segment its only encounters, because it has [no table for its
  land](../formats/tables/encounter-table.md#which-table-a-place-has).
- **A monster that hides in the ground** comes nearer in segments 0 to 3, not only in segment 0, and the creatures of
  those four segments join the list of the overworld's creatures.
- **Five tables** have other monsters: see
  [the tables](../formats/tables/encounter-table.md#the-tables-of-monsters).
- **The monsters are loaded ahead.** When Steam loads a block of terrain, it loads every monster of the block's table
  and of table 2 of the water (`0047c070`). When it loads a segment with levels, it loads every monster of the tables of
  the segment's levels and of its table of the water (`0047c130`). The Collector's Edition loads a monster when the
  first creature of its kind is spawned, in the middle of play.

## What this engine does

`odl::rules::Encounters`, in `engine/rules/encounters.h`, has the rules:

- the four numbers, with those of the option added (`timing`);
- whether an encounter starts (`starts`);
- the monster (`monster`);
- the strength and the limit (`plan`);
- how many come at once (`group`);
- the monster of the next group (`companion`).

`odl::data::EncounterTable` answers what these rules ask of the tables.

`odl::simulation::Simulation` counts the time and the distance of the player, finds the spot and the cells, and spawns
the creatures (`engine/simulation/encounters.cpp`). A scene hands it the tables for that with `set_spawning`, and takes
the spawned creatures with `take_spawns`. Each spawned creature has a number among the objects from 65,536 on, which no
placed object has, and has the player as its target. It is [taken away](#when-spawned-creatures-are-removed) as in the game.

Both the overworld and the levels spawn creatures. In a level `Paths::find_encounter_waypoint` finds the waypoint. A
scene adds a creature to the simulation at once, and draws it when its models and animations have been loaded, which
another thread does. So a monster that has not been seen before is drawn a few frames after it is spawned, where the
player does not see it or 36,864 units away. A creature that cannot be drawn leaves.

An event that runs opcode 27 has its creatures spawned by the same routine, also while the random encounters are held.
`SceneEvents` hands the request to the simulation of the level that the request names. A request for a level that the
player is not on waits until the player comes there, and a saved game does not have it. The game instead spawns the
creatures at once.

A [saved game](../formats/engine-saves.md#what-became-of-a-segment) has the living spawned creatures of every level that
the player has been on. Those that do not stay are struck off when the player leaves the segment.

An event that runs opcode 104 turns the random encounters of its segment on or off and gives its levels a table. Picking
up an item with [trigger 2](treasure.md#picking-an-item-up) turns the encounters on ([the
switch](../formats/tables/segment-table.md#the-random-encounters)). `SceneEvents` keeps both for the simulations of the
segment, which ask it at each check, and a saved game has them. The tables that events gave are kept for every segment.
The game puts back only those of segments 45 and 49 from a saved game, but no event of another segment gives a table.

Each creature is made [stronger](statuses.md#what-this-engine-does) by the tenths that are drawn for it, and a saved
game has them.

While an NPC talks with the player, or has a line for the player to read, no encounter starts and the wait stands still;
the rest carries on. Behind [a page](ui/message-box.md#what-pauses-while-a-box-or-page-is-open) no encounter starts either, and no
time passes, also not for the rest.

The wait, the rest and the distance carry over from one scene to the next. `open-dlords` keeps them, and gives them to
each simulation with `set_encounter_clock`. They start anew with each game that begins or is loaded. In the game they
carry over there too: it has one set of them for as long as it runs, and saves none of them.

A scene spawns nothing at random until its caller allows it, with `pause_encounters` of the simulation. `open-dlords`
allows it while no page is open. As a game begins or is loaded, it takes the options `random_encounters` and
`monster_difficulty` of [`settings.json`](../formats/configuration.md#what-this-engine-does). It spawns nothing at
random with [`--no-encounters`](player-movement.md#what-this-engine-does).

Not as in the game:

- The path map of a prop is not read. The prop's triangles stand in for it: a prop with flag `0x8000000` leaves room
  where none of its triangles is over the spot, from the height of a step up to 2,048 units.
- The width of the cells, the rat's extra creature and the limit on bystanders are always taken from the first monster's
  record, as in Steam, which has the record loaded.
- A creature spawned at random that is far from every player is not held outside a talk, because the count of a talk
  never runs outside a talk here.
- There is one player character, so every encounter is for that one.
- The search for a waypoint goes through each waypoint once, nearest first. The game's list can take a waypoint up again
  when it finds a shorter way to it, and then counts the waypoints next to it twice.

## Open points

- Whether the first group of an encounter in a level can stand out of sight of the spot. Only the creatures after the
  first of a group have to have a clear line.
- Whether the test of the level's solid at a spot (`004173f0`) means "inside the level". This meaning was taken from how
  the test is used, and the test itself was not read.
