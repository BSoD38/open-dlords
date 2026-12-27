# What a creature does by itself

What a creature of a level or of the overworld does while no member of the party is near it:
a monster strolls about, a character does what its script has it do, and both stand and walk
by the actions of [creature-animation.md](creature-animation.md). Where a monster is placed
and what it is drawn as is in [monsters-and-items.md](monsters-and-items.md).

Read from `dlords.exe` 1.5C; addresses are of that file. The Steam executable has the same
speeds, the same reach of a stroll and the same tests of a waypoint's flags (`004f2110`,
`004b1d43`); the rest of it was not compared. What a creature does once it has seen somebody
is not here.

## Who does anything

The main loop (`0049b520`) goes through the creatures. A member of the party gets a routine
of its own (`0049a4a0`), any other creature `00497f80`, by the state it is in:

- **Dormant**, state 13: a creature placed with [spawn flag](monsters-and-items.md#a-monster)
  `0x01`, and one that hides. It stands and is only tested for what wakes it. More than half
  of the monsters that the levels show are dormant: 135 in each release.
- State 17: it is passed over. Only a script puts a character in it.
- Otherwise it is awake: 111 creatures of the Collector's Edition and 113 of the Steam
  release, 93 and 94 of them characters with a script.

A creature whose record has a speed of 0 stays where it is, 19 of those that are awake.

The overworld shows 92 monsters in each release. Of these 23 are dormant, and the other 69
are all characters with a script, seven of them with a speed of 0.

The small movements of somebody waiting, looking around and shifting the weight (actions 32
to 39), are those of the player's own character (`00490760`). No monster has them.

Ten monsters of one level are **statues**: a creature of body 35 with the instance number 99
starts in action 81, and one with 98 in action 83, in the pose at once (`0049c220`).

## Strolling

A creature that is awake, has no target and was not sent anywhere picks a place to go to
(`00495e70`), again and again: it looks once a second, and picks the next when it is within
1024 world units of the last. So it hardly ever stands.

The place is a [waypoint](../formats/level.md#waypoints-nvs-and-l2n) of its level
(`004d5dc0`):

1. It starts from the nearest waypoint (`004d6a00`): of the three nearest, adding up the
   distances along the three axes, the first in a clear line, or the nearest if none is.
2. From there it follows links at random (`004d5c10`), never to a waypoint it has passed or
   could have taken before. It ends where no link is left, or once the way is longer than
   18,432 world units.

It goes by the waypoints' flags:

| Flag | Meaning |
|---|---|
| `0x01` | At a door that is shut. No stroll starts there, and none goes there |
| `0x02` | In lava. Only a creature that starts from such a waypoint uses it. The loader sets it for one whose leaf of the `.bsp` is lava as well (`0050fba0`) |
| `0x04` | In water, set by the loader and never in a file. A creature whose record has flag `0x800` uses these alone, one with `0x2000` all, and any other none of them |
| `0x10`, `0x20` | Not picked on a stroll, but used on the way to somewhere. The loader sets the second where the first is |

A fourth number of a waypoint, 0 in every file, would keep out what is wider than it.

On the overworld, which has no waypoints, it picks a [place in the
open](#on-the-overworld).

## The way there

A route goes over the links, the shortest by distance (`004d6b80`, `004d5690`), with the
same rules but for the last. The creature goes straight to the next waypoint, and on to the
one after when it is within its own radius and 512 world units of it, and at least within
384. Where a door is shut on its way it waits up to 5 seconds. The game has it go around
other creatures and props that stand in between, and slides it along walls.

The routine that moves it (`00497f80`) goes by these rules:

- It walks 28 world units a second for each unit of its record's
  [speed](../formats/data-tables.md#d6monsdat), and runs 1.75 times as fast. One by itself
  runs only when its script says so, and never when its record has flag `0x08`.
- It has arrived within 32 world units. It stands a quarter of a second later.
- It turns towards its way as it walks (`00493560`), up to 1536 units of angle a second,
  where 1024 are a full turn. The speed grows from nothing to that in the first second of a
  turn, and starts anew when it turns the other way. While it faces 45 degrees or more away
  from its way it turns without a step.
- Bodies 36 and 51 turn up to 512 units a second, 25 and 45 up to 768, and 16 up to 1024.
- It is set down on the floor as it goes, by the routine that [sets down any
  object](monsters-and-items.md#setting-an-object-down). That one raises it by 768 world
  units first, so it steps onto whatever is no higher. It is drawn rising by 2048 world
  units a second.

## On the overworld

A stroll there goes to a place 32 to 63 cells of 1024 world units away along both axes, to
either side (`00495e70`). It is kept 8,192 units within the 4 × 4 blocks that the game holds
at a time. A creature outside them stays where it is (`004944b0`).

The game searches a way around what stands in between (`004d53c0`). Without one the
creature waits half a second and looks again, and one that has walked against the same thing
for half a second gives up its goal (`00496700`).

**Water** stops it (`00497f80`, `004644d0`): a creature whose way leads into water waits two
seconds in front of it. One with flag `0x800` in its record does so where the water ends,
and one with `0x2000` goes through both.

**Props** are solid (`00542dd0`, `004d1a50`): a kind with [flag
`0x800`](../formats/data-tables.md#d6propdat) as an upright cylinder of its radius
(`004681c0`), any other by the triangles of its model (`004684a0`), but for the meshes and
models named `NOCOLL_`. So a creature walks over a bridge and on the floors of a house,
which are props there.

No creature of the game's list strolls: every script sends its character somewhere or holds
it in place. Of the 69 characters 25 walk to and fro between places that their scripts give
as positions, the farthest 228,000 world units from where it is placed, which is 1.7 blocks.
Four animals take a few steps, and the others stay. None of the routes touches water. Five
characters walk inside houses, up to 11,000 units over the ground.

## Characters

A character has a [script](npc-scripts.md), which starts when the character is made and
goes on after each `delay`. What bears on where it goes:

- `setmode` sets the state of the first section (`004c8f70`). In mode 0 the character
  strolls like a monster. In mode −1 it stays where it is.
- `destnav` and `setdest` send it somewhere. It goes there and stays, whatever its mode is.
  Clearing the destination sets it free again.
- `facedir` has it turn that way while it stands, and −1 leaves it as it is.
- `run` has it run, and `playanim` do an action.

The level that `destnav` names is a number in the segment, counted from 1, and −1 is the
overworld, where `setdest` gives a position. Every script names the level that its character
is in, and a waypoint that the level has, but for one waypoint of one character.

Those who keep a shop are sent from one post to another: the script waits, asks `atdest`,
draws a number and names the next waypoint.

## What the code here does

- `odl::level::Paths` has the waypoints and the solids of a level: the nearest waypoint, a
  stroll and a route. For the overworld it is made of a function that gives the floor under a
  creature, and every route is a straight line.
- `odl::level::Walk` turns and moves a creature along a route.
- `odl::level::CharacterScript` runs a character's script as if nobody were near and nothing
  had happened in the world. It knows the instructions above, the flags and the timers, and
  passes over all others.
- `odl::level::ActingCreature` puts them together, and says which action starts when.
- `placed_creatures` tells which monsters are dormant, and with which action each starts,
  and `odl::terrain::placed_creatures_of` does so for the overworld.
- `odl::level::solid_triangles` gives the triangles of a prop that creatures collide with,
  and `surface_at` the highest surface among them at a point.

The [viewer](../viewer.md#levels) has the creatures of a level and of the overworld do all
this. On the overworld:

- All 69 characters act from the start, wherever the camera is, so each is where its script
  has brought it by the time the camera comes there. The game moves only those of the blocks
  that it holds. With nine of them in view all of it takes about 0.06 ms a frame.
- The floor under a creature is the ground, or the highest surface of a placed prop that is
  no more than a step of 768 units over its feet. While the props of its block are not
  loaded, a creature over the ground keeps its height.
- The [shade](terrain-drawing.md#the-light-on-a-prop) that lights one is interpolated
  between the points of the grid. The game takes that of a corner of the creature's cell,
  so the light on one that walks jumps from cell to cell.

Not as in the game:

- Creatures do not go around each other or around props, and walk through them.
- Water does not stop a creature on the overworld.
- A creature goes straight to a place only where the floor goes there too; the game asks for
  a clear line alone, and leaves the rest to its collisions.
- About one link in forty cuts a corner or crosses something that is a prop, a bridge or a
  flight of stairs, which the `.bsp` has no floor for. There a creature keeps to the line
  between the two waypoints.
- A creature without a way to where its script sends it stays, and looks again each second.
- Doors do not open for creatures, and a waypoint at a shut door stays closed when the
  viewer opens the doors.

It does not do:

- A stroll on the overworld, which nothing there needs. A creature free to stroll stands.
- What wakes a dormant creature, and all that a creature does about somebody it has seen.
- Swimming and flying: the one creature that swims in a level moves on the floor. The one
  on the overworld is held in place by its script.

## Open points

- Waypoint flag `0x08`, which 50 waypoints have.
- What a creature does in modes 8 and 9.
