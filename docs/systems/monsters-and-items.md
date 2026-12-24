# Monsters and items

How the game makes the monsters and the items that a level's
[object file](../formats/level.md#objects-bol) and the overworld's
[list](../formats/terrain.md#placed-objects-terrdatalst) place, where it puts them, and what
the code here does of it. Addresses are those of the Collector's Edition unless a line says
otherwise.

## A monster

The loader of a level's objects (`005100c0`; Steam `005352a0`) adds the level's origin to
the position of an `M` record and hands it to the routine that makes a monster (`0049c220`;
Steam `004ae200`), with the record's number, its angles and its first two option bytes. It
also gives the monster a creature number: the placed monsters of a segment are numbered
from 8 in the order they are loaded, up to 200 in a level and 240 on the terrain.

That routine

1. reads the monster's record of [`D6MONS.DAT`](../formats/data-tables.md#d6monsdat) by
   its number (`0049b9b0`). It does not check the number against the file. The code here
   refuses a number without a record;
2. makes an object of the record's body (`0047dff0`): the model and the scale that the
   [body table](../formats/body-table.md) gives that number;
3. clears the angles about X and Z. A monster keeps its heading and nothing else;
4. sets the monster down on the ground under it, unless its spawn flags say otherwise:
   [below](#setting-a-thing-down);
5. dresses it by the gear of its record (`00492700`, `00492790`, `0047e580`);
6. goes by the spawn flags, the first option byte.

| Spawn flag | Meaning |
|---|---|
| `0x01` | The monster starts in state 13 of the game's states of a creature, which one that hides starts in as well. What the state has it do was not read |
| `0x02` | It starts dead. No placed monster has the flag |
| `0x04` | It fades in |
| `0x08` | It stays where the record has it and is not set down |
| `0x10` | It hides, if its record has flag `0x80000` and either spawn flag `0x40` is set or its segment has terrain: it is put under the ground, made unseen and started in state 13 |
| `0x20` | On one that hides, leaves out a call that sets a time on the monster (`0048edc0`). What the time is for was not read |
| `0x40` | Lets a monster hide where there is no terrain |

A monster whose record has flag `0x40` is made and not shown. The second option byte goes
to the routine that copies the record's numbers into the creature (`00492b60`); what it
does there was not read.

The overworld's list is read by another routine (`00530c70`), which makes its monsters by
the same one (`00510720` calls it). Their spawn flags and their option are fields of their
own in a record of the list.

A monster is drawn by the routine that places the model of any object (`0052e880`): at its
position, turned by its heading, at the scale of its body, and lower by how far it hides.
The game measures its ball anew each time, in the pose it has at that moment, and lights it
as it lights an object that has no light factors of its own
([model-drawing.md](model-drawing.md#the-light)). A creature whose number is odd is drawn
mirrored, unless its body is one of a list that the code holds (`00471930`). On the
overworld a monster fades out and is gone with distance as a prop is, by the same routine
(`0048df40`).

A monster that has just been made stands in animation 0 of its body
([creature-animation.md](creature-animation.md#the-animation-a-creature-stands-in)), in the way to hold a weapon
that the body is set up with.

## Setting a thing down

A routine (`00445d80`) puts a thing on the ground under it and then raises it by a height
its caller names: nothing for a monster, one world unit for an item in a level, 128 for an
item on the overworld. It has the thing fall to 327,670 units under the world's middle with
the game's code for moving things (`00416170`), which stops it where it lands.

In a level that code works in the level's units, 16 world units each, and in the second of
the four hulls of the level's [clip nodes](../formats/level.md#clip-node), the one that a
thing as wide as a person is moved through. Measured on one level, that hull stands 32 level
units off the walls, 2 over the floors and 4 under the ceilings. So a thing that is set down
has its origin 2 level units and a little over the floor that is drawn: 32 world units,
about a fiftieth of the height of a man's body.

1. A thing that is stored in the solid of the hull is first moved out of it (`00416050`).
   The game tries a tenth of a level unit along x, back along x, along z, back along z,
   upwards and downwards, and takes the first of these places that is in the open. If none
   is, it tries twice as far, and so on.
2. The thing is raised by 48 level units, or as far as the hull lets it rise.
3. It falls from there. The fall (`004087e0`, `00406cc0`) is traced through every model of
   the level, each where the file has it, and ends a thirty-second of a level unit before
   the plane it meets (`00406a60`).

A thing with nothing under it stays where it was.

Where a segment has terrain and the thing is not inside one of its levels, the thing takes
the height of the ground under it.

Of the 254 monsters that the levels of the Collector's Edition place, 14 stay where they are
stored. 207 of the others are stored over where they come to rest, most by a hand's width
and two by hundreds of level units. 21 are stored in the solid and come out of it upwards,
six of them from 99 level units under the grass of a churchyard, and 3 come out of a wall
sideways. The Steam release's two more levels add two monsters and change none of these
numbers.

## An item

The loader hands an `I` record to the routine that makes an item lie in the world
(`0050e1b0`; Steam `00531a40`), with its number, its position, its three angles and its
first option byte.

- The number is an item's, from 1 to the number of items of the
  [item table](../formats/item-table.md).
- The item lies as the model that its record names, a number of the
  [item-model table](../formats/item-model-table.md), at the scale which that table gives
  the model. A number past the table is refused.
- It lies where the record has it and turned by all three of its angles, as a
  [prop](model-drawing.md#where-a-prop-stands) is.

| Flag | Meaning |
|---|---|
| `0x01` | The item is set down. On the overworld only one whose height is exactly 0, which then lies 128 units over the ground. In a level it comes to rest one world unit over where a thing is [set down](#setting-a-thing-down) |
| `0x02` | In a level, an item that is set down may end higher than it is stored. Without the flag such an item is put back where it is stored |

No item that a level places has flag `0x01`, so each lies where it is stored. The overworld's
items are made with both flags (`00510660`), but for two records of the list that the code
names by their id and number, which are made with none. All six are stored at a height of
their own, on tables and floors of what is built there.

## What the code here does

`odl::level` has these rules:

- `spawned` makes a creature of a record's numbers: its body, where it stands, its heading
  and whether it is unseen or dead. `placed_creatures` does so for the monsters of a level.
- `resting_place` is where a thing comes to rest in a level, by the three steps above.
- `lying` makes an item of its number, and `set_down_in_a_level` is the rule of its flags.
  `placed_items` does both for the items of a level.

`odl::terrain::placed_monsters_of` and `placed_items_of` do the same for the part of the
overworld's list that lies on a block, with the height of the ground for the monsters that
are set down.

The [viewer](../viewer.md#levels) draws the monsters and the items of a level and of the
overworld. A monster stands in animation 0 of its body and moves as that has it, all those
of one body alike. Both are lit as a prop without light factors of its own is.

## Open points

- What a monster wears and holds: the gear of its record, and where each piece is attached.
- Mirrored creatures, and the list of bodies that are never mirrored.
- Monsters that hide or are not shown are left out here; how one comes out of the ground,
  and what state 13 does, was not read. Nor was how a dead one lies.
- Whether the game draws a creature as far over the floor as it is set down. The feet of
  most bodies are within a few world units of the body's origin, where the model of a prop
  reaches below its origin by about as much as the hull stands over the floor
  ([level.md](../formats/level.md#props)).
- The second option of a monster.
- The fading in of a monster, and on the overworld the fading of both with distance.
- An emitter that an item's kind may carry.
- A monster of a level that stands outside the level on its segment's terrain. The code
  here sets every monster of a level down in the level.
- The order in which the monsters of the overworld are numbered as creatures.
- Whether the Steam release differs in any of this. Its three routines named above were
  found; the others were not looked for.
