# Random encounters

How the game makes creatures appear around the player: which ones, how many and where. When it does so is in [the segment
table](../formats/tables/segment-table.md#the-random-encounters), and the lists of monsters are in [the encounter
table](../formats/tables/encounter-table.md).

**Source:** the code of the Collector's Edition, compared with Steam, which has [a few differences](#the-steam-release).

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

## Who asks for creatures

Two callers hand the routine a player character, a position, a monster, the [spawn
flags](monsters-and-items.md#a-monster) of the creatures, a number of cells and a count.

| | A random encounter | Event opcode 27 |
|---|---|---|
| Player | The one the encounter is for | A living player at random |
| Position | Chosen by the routine | The event's, in world units from the origin of its level, or of the world for level −1 |
| Monster | Drawn from the tables | The event's |
| Spawn flags | `0x10` | The event's, and `0x10` |
| Cells | 25 | The event's; 0 stands for 25 |
| Count | None | The event's; 0 stands for none |
| Set on the ground | Yes | Unless the event's last argument is not 0 |

Opcode 27 is the script `@MAKEMONSTER` of `EVENTS.DCL`, "Generate Monsters": 195 triggers
of the Collector's Edition run it, in 13 segments, 53 of them on the overworld. Its
arguments are the monster, the position, the level, the spawn flags, the cells, the count
and the flag that leaves the position as it is.

In a network game only the host spawns creatures.

## Where they are put

**In a level** the routine takes a [waypoint](../formats/level.md#waypoints-nvs-and-l2n) of
the level the player is in. It starts at the waypoint nearest to the player that the player
has a clear line to (`004d6a00`), and goes from waypoint to waypoint by their links
(`004d58a0`), over those that creatures may use and that are 512 wide or have no width. A
waypoint is good (`00464410`) when [its spot is free](#a-free-spot) and no living player
within 28,672 world units of it has a [clear line](creature-behaviour.md) to it. The routine
keeps the good waypoints that are linked to a good one, 10 at the most, and takes one of
them at random. With none there is no encounter. The creatures face the player.

**On the overworld**, and wherever the player is in no level, the spot is 36,864 world
units from the player, in the direction it faces or else at 128, −128, −256, 256, 384, −384
and 512 units of angle from it, of 1024 to a turn, in that order. The first is taken that
lies at least 4,096 units inside the four by four blocks of terrain that are loaded, is
free within 1,024 units once set on the ground, and has no player within 28,672 units. With
none there is no encounter.

A monster with [flag `0x80000`](../formats/tables/data-tables.md#the-flags-of-a-creature), which
can hide in the ground, comes nearer on the overworld: a second spot is looked for in the
same way at 10,240 units, with no least distance from the players, and is taken when there
is one and no box keeps creatures out of it.

An event gives the spot itself, and the creatures face against the player's heading.

Then, for both:

- A spot inside one of [the boxes where none is put](../formats/tables/encounter-table.md#the-boxes)
  ends the encounter.
- The spot is set on the ground, unless the event says not to.
- Whether the spot is in water is noted, and counts only in segments 0, 44, 45, 47, 48 and
  49. Every creature of the encounter is then put in water if the spot is, and out of it
  otherwise.

### A free spot

A spot is free for a creature (`00463bb0`, with a radius of 544) when:

- it is on the map, on the overworld;
- the level there is the one the encounter is in, or there is none on the overworld, and
  the spot is inside the level's solid;
- it is not within the bounds of a prop with [a path map of its
  own](../formats/tables/data-tables.md#the-flags-of-a-prop) (flag `0x80`), unless the prop has flag
  `0x8000000` too and its path map leaves room there (`00463a80`, `00463960`);
- no other object of the cells around it is in the way: a prop that collides, or a creature
  that is not dead. Each counts as an upright cylinder with the radius and the height of its
  record, whatever the shape of its model, and is in the way within the sum of the two radii.
  Its lower end has to be less than 2,048 units above the spot, and its upper end more than 32
  units below it.

## Which monster

A number below 100 is drawn for the column of the table: below 60 the first, below 90 the
second, otherwise the third. Then:

- **In water**, one of the four rows of [a table of the water](../formats/tables/encounter-table.md#the-tables)
  is drawn: table 0 in segment 44, table 1 in segment 49 and table 2 in the others.
- **Elsewhere**, the place has [a table](../formats/tables/encounter-table.md#the-table-of-a-place):
  the block of the overworld, or the level of the segment. One of its six rows is drawn.
  Table 0, or one past 45, ends the encounter.

A row without a monster in the column that was drawn ends the encounter.

## How many

The routine first draws the *strength* of the encounter:

1. 1 with two chances in three, otherwise 0.
2. One more with one chance in ten. For an event, where that fails, one more with 9
   chances in 100.
3. The *size* of the group is the number of players plus a third, rounded down, of the
   creatures that players summoned (`00463900`).
4. Above a size of 1, a number below 2 is added. Above 2, and again above 4, the same is
   added one time in two.
5. Below a [difficulty](../formats/configuration.md#gameoptdat-collectors-edition) factor
   of 1 the strength is halved, rounded down. Above 1 it gains one.

A count above 1 that an event asks for gains a number below the size of the group.

Without a count, an encounter spawns 12 creatures at the most. On the overworld, for a player
of level 1 or 2, it spawns at most the player's level, plus a number below 2, plus the player's
experience divided by 500, plus a number below the number of players, plus one above a
difficulty factor of 1: at least 1, and 12 when that sum is 12 or more. One more is allowed, up
to 12, when the first monster is drawn as [body type](../formats/tables/body-table.md) 21, the rat.

The creatures come in groups. For each group:

1. The first creature of the monster takes the next free cell.
2. The monster's [roll for how many come at once](../formats/tables/data-tables.md#d6monsdat) is
   made. If the most it can give is above 1 and the strength is above 1, one is added, and
   a number below the strength; above a strength of 2, also a number below the strength
   plus the number of players.
3. The others of the group take the cells that follow, each for a living player drawn at
   random, until the group is whole. It ends early at the count or the limit above, at the
   last cell, and at 25 creatures spawned this way that are about.
4. Above a strength of 2, the strength loses a number below 2.
5. Without a count, the encounter ends once the groups spawned are more than the strength. With
   one, it ends once that many creatures are spawned.
6. Another group comes with the monster's chance for it, in percent: 10 more for each group
   that the strength is ahead of those spawned, 10 fewer for each that it is behind, and no
   change to a chance of 100 or of 0. A number below 100 has to be under it. The new group is of the monster that the record names, or
   one time in two of the second it names. Where the chance fails, an encounter with a count
   goes on with the same monster, and one without ends.

An encounter of strength 0 is therefore one group, and one of strength 2 up to three.

### The cells

The creatures stand in a square of five cells by five around the spot, which is the middle
of its middle cell. A cell is 1,280 world units wide, or the monster's radius and 256 more
where that is larger. They take the cells in
[the order the executable gives](../formats/tables/encounter-table.md#the-order-of-the-cells), a
spiral from the middle outwards.

A cell is passed over when its spot, set on the ground from 512 units above, is not
[free](#a-free-spot) or is in water where the encounter is not, or the reverse. For a
creature after the first of a group in a level, the spot also has to have a
[clear line](creature-behaviour.md) to the spot of the encounter. An event's number of
cells ends the encounter at that many cells tried.

The width of the cells, the rat's extra creature and the limit on bystanders below are
taken from the first monster's record only where the game already holds it in memory: on
the overworld always, elsewhere when a creature of the kind was spawned before.

### Each creature

- The factor that [scales a monster with the difficulty](../formats/configuration.md#gameoptdat-collectors-edition)
  is raised for the creature by a tenth of a number below the strength plus one
  (`00603be4`, read by `00492b60`).
  [What it scales](statuses.md#the-strength-of-a-creature) is on a page of its own.
- It gets flag `0x4000000`, by which the game counts the creatures spawned this way. The
  routine that spawns it gives it the player as its target (`00510720`, by `005106e0` and
  `0048f0d0`), so it comes at the player from where it stands. `00463880` then puts it
  among the objects of its cell again.
- On the overworld it joins the list of the overworld's creatures (`00530350`), so that it
  is taken away when the player is far.
- In a network game the host tells the others of it (`004a64b0`).
- The name of the first creature of each group is kept in a list (`030b4d60`, 23 bytes a
  name, counted at `006b0194`) that nothing was found to read.

A monster with [flag `0x800000`](../formats/tables/data-tables.md#the-flags-of-a-creature), a
bystander, starts no encounter while more than two bystanders spawned this way are about.

### When they go

A creature spawned this way is taken away when the player has left it behind (`00497340`,
Steam `004b1110`), unless its monster
[stays](../formats/tables/data-tables.md#the-flags-of-a-creature): on the terrain once no player is
within 98,304 world units of it, and in a level once none is within 49,152 and none has a
[clear line](creature-behaviour.md) to it.

When the player leaves a segment, the routine that writes the segment's state (`00531460`)
strikes those off that do not stay. A saved game has the living ones.

While a player talks with an NPC, [no creature does
anything](creature-behaviour.md#who-does-anything) (`00497230`, Steam `004acd20`). The
same routine holds a creature spawned this way that no player is within 49,152 world units
of for as long as the count of a talk is above 0 (`00778b94`). The talk sets that count to
0 when it ends, so this comes about only where the count runs outside a talk.

## The Steam release

The Steam routine is the same but for this:

- **The size of the group** is the number of players, and one more with one chance in five
  for a player above level 4. Summoned creatures do not count.
- **The difficulty** has four factors there: 0.65, 1, 2 and 3. The strength gains one above
  1 and one more above 2. As the host of a network game the routine goes by the setting of
  the session instead (`0047a720`).
- **Water** counts in segment 1 as well, which gives that segment its only encounters: it
  has [no table for its land](../formats/tables/encounter-table.md#the-table-of-a-place).
- **A monster that hides in the ground** comes nearer in segments 0 to 3, not in segment 0
  alone, and the creatures of those four segments join the list of the overworld's.
- **Five tables** have other monsters: see
  [the tables](../formats/tables/encounter-table.md#the-tables).
- **The monsters are loaded ahead.** When a block of terrain is loaded, the Steam release
  loads every monster of the block's table and of table 2 of the water (`0047c070`); when a
  segment with levels is, every monster of the tables of its levels and of its table of the
  water (`0047c130`). The Collector's Edition loads a monster when the first creature of
  its kind is spawned, in the middle of play.

## What the code here does

`odl::rules::Encounters`, in `engine/rules/encounters.h`, has the rules: the four numbers
with the option's added (`timing`), whether an encounter starts (`starts`), the monster
(`monster`), the strength and the limit (`plan`), how many come at once (`group`) and the
monster of the next group (`companion`). `odl::data::EncounterTable` answers what they ask
of the tables.

`odl::simulation::Simulation` counts the time and the distance of the player, finds the spot
and the cells, and spawns the creatures (`engine/simulation/encounters.cpp`). A scene hands it
the tables for that with `set_spawning`, and takes the spawned ones with `take_spawns`. Each
has a number among the objects from 65,536 on, which nothing placed has, and the player as its
target. It is [taken away](#when-they-go) as in the game.

The overworld and the levels spawn them. In a level `Paths::place_for_an_encounter` finds the
waypoint. A scene adds a creature to the simulation at once and draws it when its models and
animations are loaded, which another thread does: a monster that was not seen before is drawn
a few frames after it is spawned, where the player does not see it or 36,864 units away. One
that cannot be drawn leaves.

An event that runs opcode 27 has its creatures spawned by the same routine, also while the
random ones are held. `SceneEvents` hands the request to the simulation of the level it
names. One for a level that the player is not on waits until the player comes there, where
the game spawns the creatures at once, and a saved game does not have it.

A [saved game](../formats/engine-saves.md#what-became-of-a-segment) has the living ones of every
level that the player has been on, and those that do not stay are struck off when the player leaves
the segment.

An event that runs opcode 104 turns the random encounters of its segment on or off and
gives its levels a table, and the pick-up of an item with
[trigger 2](treasure.md#picking-an-item-up) turns them on
([the switch](../formats/tables/segment-table.md#the-random-encounters)). `SceneEvents` keeps both
for the simulations of the segment, which ask it at each check, and a saved game has them.
The tables that events gave are kept for every segment, where the game puts back those of
segments 45 and 49 alone from a saved game: no event of another segment gives one.

Each creature is made [stronger](statuses.md#what-the-code-here-does) by the tenths that
are drawn for it, and a saved game has them.

While an NPC talks with the player, or has a line for them to read, none starts and the
wait stands still; the rest goes on. Behind [a page](ui/message-box.md#what-stands-still-meanwhile) none
starts either, and no time passes, the rest included.

The wait, the rest and the distance go on from one scene to the next and when a game is
loaded, as in the game, which has one set of them for as long as it runs and saves none.
`open-dlords` keeps them, and gives them to each simulation with `set_encounter_clock`.

A scene spawns none at random until its caller lets it, with `pause_encounters` of the
simulation. `open-dlords` does while no page is open, reads the options `random_encounters` and
`monster_difficulty` of [`settings.json`](../formats/configuration.md#what-the-code-here-does),
and spawns none with [`--no-encounters`](player-movement.md#what-the-code-here-does).

Not as in the game:

- The path map of a prop is not read. Its triangles stand in for it: a prop with flag
  `0x8000000` leaves room where none of them is over the spot, from the height of a step up to
  2,048 units.
- The width of the cells, the rat's extra creature and the limit on bystanders are always
  taken from the first monster's record, as in the Steam release, which has it loaded.
- A creature spawned at random that is far from every player is not held outside a talk: the
  count of a talk never runs outside one here.
- There is one player character, so every encounter is for that one.
- The search for a waypoint goes through each once, nearest first. The game's list can take
  one up again when it finds a shorter way to it, and then counts those next to it twice.

## Open points

- Whether the first group of an encounter in a level can stand out of sight of the spot:
  only the creatures after the first of a group are held to a clear line.
- The level's solid at a spot (`004173f0`) was taken for "inside the level" from its use,
  not read.
