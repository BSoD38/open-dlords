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
   [below](#setting-an-object-down);
5. dresses it by the gear of its record: [below](#what-a-monster-wears-and-holds);
6. goes by the spawn flags, the first option byte.

| Spawn flag | Meaning |
|---|---|
| `0x01` | The monster starts dormant, in state 13 of the game's states of a creature: it [stands until something wakes it](creature-behaviour.md#who-does-anything) |
| `0x02` | It starts dead. No placed monster has the flag |
| `0x04` | It fades in |
| `0x08` | It stays where the record has it and is not set down |
| `0x10` | It hides, if its record has flag `0x80000` and either spawn flag `0x40` is set or its segment has terrain: it is put under the ground, as deep as it is high and 512 world units more, made unseen and started dormant. It [comes out](creature-behaviour.md#waking) when somebody is near |
| `0x20` | One that hides does not come out by itself (`0048edc0`), only by an event |
| `0x40` | Lets a monster hide where there is no terrain |

A monster whose record has flag `0x40` is made and not shown. The second option byte becomes
the creature's instance number (`00492b60`), which tells the characters of one script apart
(`myinstance`) and picks the [pose of a statue](creature-behaviour.md#who-does-anything).

The overworld's list is read by another routine (`00530c70`), which makes its monsters by
the same one (`00510720` calls it). Their spawn flags and their option are fields of their
own in a record of the list.

A monster is drawn by the routine that places the model of any object (`0052e880`): at its
position, rotated by its heading, at the scale of its body, and lowered by how far it hides.
The game computes its bounding sphere anew each time, in the pose it has at that moment, and
lights it as it lights an object that has no light factors of its own
([model-drawing.md](model-drawing.md#the-light)). Every second monster is drawn
[mirrored](#mirrored-monsters). On the overworld a monster fades out and is culled with
distance as a prop is, by the same routine (`0048df40`).

A monster that has just been made is in animation 0 of its body, its [idle
animation](creature-animation.md#the-idle-animation), in the way to hold a weapon that the
body is set up with.

## What a monster wears and holds

### The roll

A monster's record has sixteen pieces of gear: a placement, a chance in percent and an item
([data-tables.md](../formats/data-tables.md#d6monsdat)). The routines that copy the
record's numbers into a new creature (`00492700`, `00492790`) go through the pieces in
order. A piece with placement 0 is skipped. For every other piece the game rolls a number
from 0 to 99, and the creature gets the item when the roll is below the chance, which the
game reads as a signed byte. A creature has one item for a placement: of two pieces of one
placement that both come up, it keeps the later. It has ten items at the most.

### Dressing

The routine that dresses a creature (`0047e580`; Steam `004994a0`) goes through the items the
creature has and attaches each that has the flag `0x200` of the [item
table](../formats/item-table.md#flags), by the item's category and kind. An attachment point
on the body is a socket, a number that stands for a bone
([attachment-table.md](../formats/attachment-table.md#sockets)).

| Item | Where |
|---|---|
| A weapon | Socket 0, the right hand, or socket 1, the left. The first piece of the record's gear that is this item says which: placement 1 the right hand, 2 the left, and 6 that the weapon is not shown. With no such piece it is the right hand |
| A shield | The socket of the body's shield. A body without one shows none |
| Armour of kind 5, a helm | Socket 10 |
| Armour of kind 6, hair | Socket 10. One with the item flag `0x80000` is worn in the place of the body's own hair instead: [below](#where-a-piece-is-drawn) |
| Armour of kind 7, a pair of shoulder pieces | The body's two shoulder sockets, the left first. A pair whose record names variant 6 of the body goes to sockets 18 and 19 on the upper arms |
| Armour of kind 8 or 9 | The body's right or left shoulder socket |
| A key or a special item | Socket 20 when its kind is 1, a gem. Socket 1 otherwise |
| A light | Socket 1 |

The routine that attaches a piece (`00510920`; Steam `00532620`) takes the model that the
item lies in the world as and looks it up for the creature's body: a body can show another
model for it. Of a pair of shoulder pieces it shows the right piece at sockets 11, 16 and
18 and the left one at sockets 12, 17 and 19, where the game has the two as models of
their own for that body. It then makes an object of that model and finds the bone of the
socket in the body's model by its name. A creature has sixteen such objects at the most.

Which socket a body's shield and shoulders have, and which models it shows in place of
others, is in the [attachment table](../formats/attachment-table.md).

### Texture swaps on a body

Body armour, leg armour, gloves, boots and a belt are not meshes attached to the body.
Each names a variant in its
[item record](../formats/item-table.md#record-layout-in-the-executable), and the routine
that dresses a creature notes the variant of each part as it goes through the items,
whether the item has the flag `0x200` or not. Of two items for one part the later
counts. It then swaps some of the body's textures for others
([body-texture-table.md](../formats/body-texture-table.md)):

- **A body that the game dresses as the party**: bodies 78, 80, 81 and 82, each of which
  has the armour textures of one of the party's bodies. For each of the five parts whose
  variant is from 1 to 18, a kind of armour, the body gets the texture of that kind.
- **Body 25**, an ogre. The body gets the texture of the variant of its head, which the
  hair it wears names, and of its torso, legs, feet, hands and waist. The table has a
  single substitute for this body, a head with hair, which the hair that some of its
  monsters wear calls for.
- **A marked creature.** A key or a special item without the flag `0x200` whose number
  is 936 marks its creature. A marked creature that talks as NPC 50 or 99 gets a
  scarred face and other eyes. One that talks as NPC 155 or is of record 814 gets
  another torso, and so does one of record 813. These swaps come before the others,
  and of two swaps for one texture the first counts.

Any other body keeps its textures. The game refuses a substitute whose dimensions are
not those of the texture it replaces.

It keeps the substitute textures of all creatures in one table of 64 (`00474000`). A
substitute that is in the table already is shared, so ten creatures in the same armour
take what one takes. A substitute that finds the table full is refused, and its creature
keeps its own texture on that part. One routine empties the table (`00473fb0`); the game
calls it in one place, when it has removed every monster and freed their models.

### The hair of a body

A body that the game dresses as the party has no hair of its own in its model. Once the
items are attached, the dresser has another routine (`00482500`; Steam `00498f30`) give
the creature the hair of its body, by what the helm it shows leaves of the hair
([attachment-table.md](../formats/attachment-table.md#the-rules-of-a-body)). The hair
is an item, and the game attaches it as it attaches any other: at socket 23, or in the
place of the body's own hair when the item has the flag `0x80000`. Two of those four
bodies have hair.

### Where a piece is drawn

The game draws a piece at the transform of its bone (`0048dad0`, `00472fa0`): in the pose the
body has at that moment, multiplied by the body's world transform. The piece's axes are the
bone's, divided by the scale of the body and multiplied by the scale that the [item-model
table](../formats/item-model-table.md) gives the piece's model. So a sword is as long in the
hand of a small body as in that of a large one.

A piece worn in place of hair has no bone. Its model has the body's skeleton, and the game
draws it with the body's own world matrix and plays on it every animation that it plays on
the body ([creature-animation.md](creature-animation.md#what-a-creature-wears)).

### Mirrored monsters

The routine that makes a creature's object (`0047dff0`; Steam `00495510`) marks the object
of a monster as mirrored when the monster's creature number is odd, unless its body is one
of a list that the routine holds: 51 bodies
([attachment-table.md](../formats/attachment-table.md#the-rules-of-a-body)). The numbers
below 8 are the party's, and a member of the party is mirrored by a mark of its own
character instead.

A mirrored object has its first axis negated when its matrix is built (`004735d0`), and its
triangles are culled with the winding flipped (`00471930`). What it holds goes with the
bones, so a mirrored monster holds in its other hand what its twin holds. The states that
have a left and a right swap their animations for it
([creature-animation.md](creature-animation.md#left-and-right)).

The models are made with the right hand on the side that the game's world matrix shows as the
left: the matrix takes model space into a left-handed world without negating an axis
([model-drawing.md](model-drawing.md#the-world-transform)). So a monster that is not mirrored
holds the weapon of socket 0 in the hand that looks like its left, and a mirrored one in the
hand that looks like its right. This follows from the code and the files and was not compared
with the game on the screen.

## Setting an object down

A routine (`00445d80`) puts an object on the ground under it and then raises it by a height
its caller names: nothing for a monster or a [prop](../formats/level.md#props), one world
unit for an item in a level, 128 for an item on the overworld. It has the object fall to
327,670 units under the world's centre with the game's movement code (`00416170`), which
stops it where it lands.

In a level that code works in the level's units, 16 world units each, and in the second of
the four hulls of the level's [clip nodes](../formats/level.md#clip-node), the one that an
object as wide as a person is moved through. Measured on one level, that hull is offset 32
level units from the walls, 2 above the floors and 4 below the ceilings. So an object that is
set down has its origin 2 level units and a little above the floor that is drawn: 32 world
units, about a fiftieth of the height of a man's body.

1. An object that is stored in the solid of the hull is first moved out of it (`00416050`).
   The game tries a tenth of a level unit along x, back along x, along z, back along z,
   upwards and downwards, and takes the first of these positions that is in the open. If none
   is, it tries twice as far, and so on.
2. The object is raised by 48 level units, or as far as the hull lets it rise.
3. It falls from there. The fall (`004087e0`, `00406cc0`) is traced through every model of
   the level, each at its stored position, and ends a thirty-second of a level unit before
   the plane it hits (`00406a60`).

An object with nothing under it stays where it was.

Where a segment has terrain and the object is not inside one of its levels, the object takes
the height of the ground under it.

Of the 254 monsters that the levels of the Collector's Edition place, 14 stay where they are
stored. 207 of the others are stored over where they come to rest, most by a hand's width
and two by hundreds of level units. 21 are stored in the solid and come out of it upwards,
six of them from 99 level units under the grass of a churchyard, and 3 come out of a wall
sideways. The Steam release's two more levels add two monsters and change none of these
numbers.

## An item

The loader hands an `I` record to the routine that makes an item lie in the world
(`0050e1b0`; Steam `00531a40`), with its number, its position, its three angles and no
flags.

- The number is an item's, from 1 to the number of items of the
  [item table](../formats/item-table.md).
- The item lies as the model that its record names, a number of the
  [item-model table](../formats/item-model-table.md), at the scale which that table gives
  the model. A number past the table is refused.
- It lies at the record's position, rotated by all three of its angles, as a
  [prop](model-drawing.md#the-transform-of-a-prop) is.

Whatever calls the routine gives it flags:

| Flag | Meaning |
|---|---|
| `0x01` | The item is set down. On the overworld only one whose height is exactly 0, which then lies 128 units over the ground. In a level it comes to rest one world unit over where an object is [set down](#setting-an-object-down) |
| `0x02` | In a level, an item that is set down may end higher than it is stored. Without the flag such an item is put back where it is stored |

The loader of a level gives none (`005100c0`; Steam `005352a0`), so each item of a level
lies where it is stored. What it reads of the record's first option byte is bit `0x02`,
which gives the item [a column of smoke](carried-emitters.md#an-item-that-lies-in-the-world).
The overworld's items are made with both flags (`00510660`), but for two records of the list
that the code names by their id and number, which are made with none. All six are stored at
a height of their own, on tables and floors of what is built there.

An item of some models, and a few items by their number, lie with a particle emitter over
them: [carried-emitters.md](carried-emitters.md#an-item-that-lies-in-the-world).

## What the code here does

`odl::level` has these rules:

- `spawned` makes a creature of a record's numbers: its body, its position, its heading,
  whether it is unseen, hides, is dormant or dead, and the action it starts with.
  `placed_creatures` does so for the monsters of a level. Given the tables of the gear, both
  also say whether the creature is mirrored and what it shows of what it wears.
- `rolled_gear` rolls the items of a record, `attachments_of` is the rule of the dressing
  with the hair of a body, `texture_swaps_of` that of the texture swaps on a body, and
  `mirrored` that of the mirroring. The game rolls with its own random numbers. Here the
  rolls of a monster come from a seed made of its creature number and its kind, so a
  place looks the same each time it is loaded.
- `resting_position` is where an object comes to rest in a level, by the three steps above.
  The props of a level are set down by it as well.
- `lying` makes an item of its number, with the emitter that the game gives it, and
  `set_down_in_a_level` is the rule of its flags. `placed_items` makes the items of a level,
  each where it is stored.

`odl::terrain::placed_monsters_of` and `placed_items_of` do the same for the part of the
overworld's list that lies on a block, with the height of the ground for the monsters that
are set down. The first also gives each piece that a monster wears: its model, the bone of
the body it is attached to, and its scale relative to the body. It lists the monsters whose
bodies have texture swaps, with those swaps.

The monsters of a level are numbered from 8 in the order of the level's records, and those
of the overworld from 8 in the order of its list. The game counts on through the levels of
a segment, and numbers the monsters of the overworld as it makes them.

The [viewer](../viewer.md#levels) draws the monsters and the items of a level and of the
overworld. A monster plays animation 0 of its body, all those of one body in the same pose,
and one that is awake [goes about](creature-behaviour.md) in a pose of its own.
Both are lit as a prop without light factors of its own is. A piece that a monster holds is
drawn at its bone in the body's pose, lit as the body is, and is culled on its own.
`ModelRenderer` draws an instance whose world transform mirrors its model with the front-face
winding flipped. A body with texture swaps is a model of its own, loaded once for the body
and its swaps ([model-drawing.md](model-drawing.md#texture-swaps)).

Two things the game does are left out on purpose. There is no table of 64, so no creature
goes without its textures. And a substitute keeps the full colour of its file, where the
game converts it to 16-bit colour. Both are limits of the game's memory and nothing that
a player is meant to see.

With the rolls of the code here, 129 of the 254 monsters that the levels of the
Collector's Edition show wear something, 265 pieces in all, and 98 are mirrored. Three
pieces are worn in place of hair, and four are the hair of a body. Every bone that a
piece goes to is one that the body has, and every model is one that the game ships. Of
the 92 monsters that the overworld shows, 48 wear 92 pieces, eight of them the hair of
a body, and 25 are mirrored. Three
monsters of the levels and six of the overworld have texture swaps on their bodies, eight
different sets of them. Each substitute is a file that the game ships, and it has the
dimensions of the one texture of the body that it replaces.

## Open points

- The texture swaps on the body of a member of the party, which go by the skin the
  player picked, and the hair the player picked.
- The face and the eyes of body 25, which the game takes from the monster's record. No
  record of that body has them.
- Two flags that the attaching routine sets on some pieces, `0x10000` and `0x80000` of the
  object, and the light or the glow that some items carry.
- Whether the game lights a piece as it lights the body.
- The way a monster holds its weapon goes by its body here, not by the weapon it has.
- Whether a monster that is not mirrored looks left-handed in the game, as it does here.
- How a dead one lies was not read.
- Whether the game draws a creature as far above the floor as it is set down. The feet of
  most bodies are within a few world units of the body's origin, where the model of a prop
  extends below its origin by about as much as the hull is offset above the floor
  ([level.md](../formats/level.md#props)).
- The fading in of a monster, and on the overworld the fading of both with distance.
- A monster of a level that is placed outside the level on its segment's terrain. The code
  here sets every monster of a level down in the level.
- The creature numbers that the game gives: counted on through the levels of a segment,
  and on the overworld in the order in which it makes the monsters as the party moves.
  Which monster is mirrored goes by them.
- Whether the Steam release differs in any of this. Its routines named above were found,
  and its tables of sockets, hair and texture swaps are those of the Collector's Edition; the
  other routines were not looked for.
