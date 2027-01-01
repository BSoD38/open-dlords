# Monsters and items

How the game creates the monsters and items that are placed in [levels](../formats/level.md#objects-bol) and on [the
overworld](../formats/terrain.md#placed-objects-terrdatalst), where it puts them, and how much of that is built here.

**Source:** the code of the Collector's Edition, which the addresses belong to unless a line says otherwise.

## A monster

The loader of a level's objects (`005100c0`; Steam `005352a0`) adds the level's origin to
the position of an `M` record and hands it to the routine that spawns a monster (`0049c220`;
Steam `004ae200`), with the record's number, its angles and its first two option bytes. It
also gives the monster a creature number: the placed monsters of a segment are numbered
from 8 in the order they are loaded, up to 200 in a level and 240 on the terrain.

That routine

1. reads the monster's record of [`D6MONS.DAT`](../formats/tables/data-tables.md#d6monsdat) by
   its number (`0049b9b0`). It does not check the number against the file. The code here
   refuses a number without a record;
2. makes an object of the record's body type (`0047dff0`): the model and the scale that the
   [body table](../formats/tables/body-table.md) gives that number;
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

A monster whose record has flag `0x40` is spawned and not shown. The second option byte becomes
the creature's instance number (`00492b60`), which tells the characters of one script apart
(`myinstance`) and picks the [pose of a statue](creature-behaviour.md#who-does-anything).

The overworld's list is read by another routine (`00530c70`), which spawns its monsters by
the same one (`00510720` calls it). Their spawn flags and their option are fields of their
own in a record of the list.

A monster is drawn by the routine that places the model of any object (`0052e880`): at its
position, rotated by its heading, at the scale of its body type, and lowered by how far it hides.
The game computes its bounding sphere anew each time, in the pose it has at that moment, and
lights it as it lights an object that has no light factors of its own
([model-drawing.md](model-drawing.md#the-light)). Every second monster is drawn
[mirrored](#mirrored-monsters). On the overworld a monster fades out and is culled with
distance as a prop is, by the same routine (`0048df40`).

A monster that has just been spawned is in animation 0 of its body type, its [idle
animation](creature-animation.md#the-idle-animation), in the weapon stance that the body
type is set up with.

## What a monster wears and holds

### The roll

A monster's record has sixteen pieces of gear: a placement, a chance in percent and an item
([data-tables.md](../formats/tables/data-tables.md#d6monsdat)). The routines that copy the
record's numbers into a new creature (`00492700`, `00492790`) go through the pieces in
order. A piece with placement 0 is skipped. For every other piece the game rolls a number
from 0 to 99, and the creature gets the item when the roll is below the chance, which the
game reads as a signed byte. A creature has one item for a placement: of two pieces of one
placement that both come up, it keeps the later. It has ten items at the most.

### Dressing

The routine that dresses a creature (`0047e580`; Steam `004994a0`) goes through the items the
creature has and attaches each that has the flag `0x200` of the [item
table](../formats/tables/item-table.md#flags), by the item's category and kind. An attachment point
on the body is a socket, a number that stands for a bone
([attachment-table.md](../formats/tables/attachment-table.md#sockets)).

| Item | Where |
|---|---|
| A weapon | Socket 0, the right hand, or socket 1, the left. The first piece of the record's gear that is this item says which: placement 1 the right hand, 2 the left, and 6 that the weapon is not shown until the creature [takes it in its hand](combat/missiles.md#which-weapon-a-creature-holds). With no such piece it is the right hand |
| A shield | The socket of the body's shield. A body type without one shows none |
| Armour of kind 5, a helm | Socket 10 |
| Armour of kind 6, hair | Socket 10. One with the item flag `0x80000` is worn in the place of the body's own hair instead: [below](#where-a-piece-is-drawn) |
| Armour of kind 7, a pair of shoulder pieces | The body's two shoulder sockets, the left first. A pair whose record names variant 6 of the body goes to sockets 18 and 19 on the upper arms |
| Armour of kind 8 or 9 | The body's right or left shoulder socket |
| A key or a special item | Socket 20 when its kind is 1, a gem. Socket 1 otherwise |
| A light | Socket 1 |

The routine that attaches a piece (`00510920`; Steam `00532620`) takes the model that the
item lies in the world as and looks it up for the creature's body type: a body type can show another
model for it. Of a pair of shoulder pieces it shows the right piece at sockets 11, 16 and
18 and the left one at sockets 12, 17 and 19, where the game has the two as models of
their own for that body type. It then makes an object of that model and finds the bone of the
socket in the body's model by its name. A creature has sixteen such objects at the most.

Which socket a body type's shield and shoulders have, and which models it shows in place of
others, is in the [attachment table](../formats/tables/attachment-table.md).

### Texture swaps on a body

Body armour, leg armour, gloves, boots and a belt are not meshes attached to the body.
Each names a variant in its
[item record](../formats/tables/item-table.md#record-layout-in-the-executable), and the routine
that dresses a creature notes the variant of each part as it goes through the items,
whether the item has the flag `0x200` or not. Of two items for one part the later
counts. It then swaps some of the body's textures for others
([body-texture-table.md](../formats/tables/body-texture-table.md)):

- **A body type that the game dresses as the player**: body types 78, 80, 81 and 82, each of
  which has the armour textures of one of the player's body types. For each of the five parts
  whose variant is from 1 to 18, a kind of armour, the body gets the texture of that kind.
- **Body type 25**, an ogre. The body gets the texture of the variant of its head, which the
  hair it wears names, and of its torso, legs, feet, hands and waist. The table has a
  single substitute for this body type, a head with hair, which the hair that some of its
  monsters wear calls for.
- **A marked creature.** A key or a special item without the flag `0x200` whose number
  is 936 marks its creature. A marked creature that talks as NPC 50 or 99 gets a
  scarred face and other eyes. One that talks as NPC 155 or is of record 814 gets
  another torso, and so does one of record 813. These swaps come before the others,
  and of two swaps for one texture the first counts.

Any other body type keeps its textures. The game refuses a substitute whose dimensions are
not those of the texture it replaces.

It keeps the substitute textures of all creatures in one table of 64 (`00474000`). A
substitute that is in the table already is shared, so ten creatures in the same armour
take what one takes. A substitute that finds the table full is refused, and its creature
keeps its own texture on that part. One routine empties the table (`00473fb0`); the game
calls it in one place, when it has removed every monster and freed their models.

### The hair of a body type

A body type that the game dresses as the player has no hair of its own in its model. Once
the items are attached, the dresser has another routine (`00482500`; Steam `00498f30`) give
the creature the hair of its body type, by what the helm it shows leaves of the hair
([attachment-table.md](../formats/tables/attachment-table.md#the-rules-of-a-body-type)). The hair
is an item, and the game attaches it as it attaches any other: at socket 23, or in the place
of the body's own hair when the item has the flag `0x80000`. Two of those four body types
have hair.

### Where a piece is drawn

The game draws a piece at the transform of its bone (`0048dad0`, `00472fa0`): in the pose the
body has at that moment, multiplied by the body's world transform. The piece's axes are the
bone's, divided by the scale of the body and multiplied by the scale that the [item-model
table](../formats/tables/item-model-table.md) gives the piece's model. So a sword is as long in the
hand of a small body as in that of a large one.

A piece worn in place of hair has no bone. Its model has the body's skeleton, and the game
draws it with the body's own world matrix and plays on it every animation that it plays on
the body ([creature-animation.md](creature-animation.md#what-a-creature-wears)).

### Mirrored monsters

The routine that makes a creature's object (`0047dff0`; Steam `00495510`) marks the object of a
monster as mirrored when the monster's creature number is odd, unless its body type is one of a
list that the routine holds: 51 body types
([attachment-table.md](../formats/tables/attachment-table.md#the-rules-of-a-body-type)). The numbers
below 8 are the player's, and a player character is mirrored by a mark on its character sheet instead.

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
with the game on the screen. The game's own text for [the hand of a
player](#the-looks-of-a-player-character) agrees with it.

## The looks of a player character

The player makes a character on a screen of its own (`004da510`), which has six things to
pick. Each is a number in the player's record. A record is 0x8094 bytes, and that of the
first character is at `0311d820`.

| Pick | Choices | In the record |
|---|---|---|
| The people and the sex | 9 | The sex, a u16 at `+0x28`; the people, a u16 at `+0x2a`; and the body type, a u16 at `+0x39` |
| The class | 4 | A byte at `+0x2e` |
| The hand | 2 | A byte at `+0x3d`: 0 for the left and 1 for the right |
| The skin | 3 | A byte at `+0x3e` |
| The way the hair is worn | 7 for a man of the humans or the elves, 3 for the others | A byte at `+0x3f` |
| The colour of the hair | 4 | A byte at `+0x40` |

The peoples are numbered 0 the humans, 1 the elves, 2 the dwarves, 3 the wylvan, 4 the
urgoth, 5 the zaur and 6 the thralls. A people and a sex make a body type of the
[body table](../formats/tables/body-table.md) (`004d7e90`): 30 and 32 the man and the woman of
the humans, 65 and 66 those of the elves, 49 the dwarf, 64 the wylvan, 33 the urgoth,
76 the zaur and 75 the thrall.

A new record (`004d7f10`) has skin 0, the first way to wear the hair and the left hand.
The colour of its hair is 1 for a woman of the humans and a man of the elves, 2 for a
woman of the elves and for a dwarf, and 0 for the others.

The hand is the mirroring of a player. The routine that makes a creature's object
(`0047dff0`) marks the object of a player as mirrored when that byte is set, as it marks
an odd [monster](#mirrored-monsters). The routine that writes a player's picks on the
screen (`004d9070`) shows the game's text 5171, `LEFT-HANDED`, for a byte of 0 and the
text after it, `RIGHT-HANDED`, for 1. So the body that is not mirrored is the left-handed
one, and the screen starts with it: a character is left-handed until the player picks the
other hand.

### The textures of a player

The routine that dresses a player (`004825a0`; Steam `00498fb0`) notes the kind of armour on each
of the five parts of the body from what the player wears, as the dresser of a creature does. A
kind that is not from 0 to 18 counts as 0, a part that wears nothing. For each part it asks the
routine that names the texture of a kind of armour for the player's body type, its skin, the kind
and the part, and has the file `<folder><name>.bmp` put in the place of the texture
([body-texture-table.md](../formats/tables/body-texture-table.md#the-textures-of-a-player-character)).
It then has a second routine (`00481390`; Steam `00497db0`) do the same for the textures of the
head, by the body type, the skin and the colour of the hair.

Both remember what they last named. The dresser keeps the kind of each part of each player
(`03117820`), and the routine of the head three numbers for each player (`03117680`). A
part or a head that has not changed is left alone. Another routine (`0043d5e0`) sets all
of them to -1, so every part is named once at the least, a bare one too: the skin of a
player always comes from a loose file, and never from the texture inside its model.

**When.** The game sets the memory of all eight players to -1 once as a game starts: a new
game, a game that is joined and one that is loaded (`004449a0`, `00444850`, `005177e0`,
`00518aa0`). It sets that of one player whenever the player's creature is made anew
(`0049be30`). A change of segment does not, so there the dresser names only what changed.
The dresser is called:

- after a change of segment, once the player is placed, for every player that is there
  (`004442f0`);
- when a player's creature is set up from its record (`004922f0`), which is when the
  creature is made and when a saved game is loaded;
- from the pack screen, as something worn is put on or taken off (`004df810`) and as a
  weapon is taken in hand (`004df580`);
- when armour or a weapon that is worn leaves the pack (`004a82c0`);
- for two more messages of a network game: the places of the players (`004a1b00`) and the
  record of another player (`004a8620`).

The figure of the screen where a character is made sets the head's memory of player 0 to
-1 itself before each call (`004e2a00`). The Steam release has the same shape, with a
routine before the dresser that works the player out again (`00509410`); its two resets
are `004516b0` and `004addb0`.

### What a player wears and holds

The same routine attaches what the player shows of the items it wears, those with the flag
`0x200`, by rules of its own:

| Item | Where |
|---|---|
| A weapon | Socket 0 for the one [in the player's hand](inventory.md#the-hands), a ranged one as well, and socket 1 for the one in its second-hand slot. A weapon in neither is not shown |
| A shield | Socket 15, whatever the body type (`00425f00`; Steam `00425a70`): the routine that picks the socket by the body type of a monster gives 15 for a player, and 3 for a player whose body type is 1 |
| Armour of kind 5, a helm | Socket 10. One with the item flag `0x80000` is worn in the place of the hair instead, and is attached after the hair |
| Armour of kind 7, a pair of shoulder pieces | Sockets 16 and 17, the right first. A pair whose record names variant 6 goes to sockets 18 and 19 on the upper arms |
| A light | Socket 1 |

A player shows no single shoulder piece, no hair that is an item it wears, no key and no
gem. Once the items are attached, the routine gives the player [the hair of its
looks](../formats/tables/attachment-table.md#the-hair-of-a-look) by what its helm leaves of the
hair. A player whose body type is 1 has no armour on its body and no shoulder pieces.

The routine that attaches a piece does not look the model of a player's piece up by the body
type. A helm and a shoulder piece have a model for each people and each sex
([attachment-table.md](../formats/tables/attachment-table.md#the-models-of-a-player-character)),
which three routines give (`00510860`, `005108a0`, `005108e0`; Steam `00532560`, `005325a0`,
`005325e0`): the model that the item names is the one that lies in the world, and the one of
the people fits the head and the shoulders of its body. Any other piece has the model that
its item names.

A player's substitute does not go through the list of swaps that a creature's object has.
The game writes the image into the texture of the player's model itself (`00472bd0`; Steam
`00486830`): into every texture whose name starts with the name it is given. So of two
substitutes for one texture the later is seen. The routine knows the eyes of two body
types by other names than the routine of the head asks for:

- Asked for `PCHF_DEFAULT_EYES_O`, it writes into `PCHF_DEFAULT_FACE_EYES_O`.
- Asked for `PCUM_DEFAULT_EYES_O`, it writes into the texture whose name starts with
  `PCUM_DEFAULT_FACEA_EYES_`.
- The name of a face is also the start of those names. Asked for the face, it leaves
  those two textures of the eyes alone.

The two releases put the image in differently.

- **The Collector's Edition** loads the file in 16-bit colour (`004024e0`) and copies
  all of it (`00472990`), with black as the colour key of a masked texture, as for a
  [creature's swap](model-drawing.md#texture-swaps). The beard of the urgoth and the
  mane of the wylvan go another way: the file is loaded in 32-bit colour (`00402b40`),
  and a second routine (`00472d90`, `00472ae0`) writes its colours and leaves the
  alpha of the texture as it was.
- **The Steam release** has one loader (`004045f0`) and one copy (`004866f0`), which
  always writes the colours and leaves the alpha.

The beard and the mane, the two textures whose names start with `MASK_`, are the only
textures with alpha that a substitute of a player goes into. So both releases show the
same.

### The hair of a player

The routine that gives a creature the hair of its body type (`00482500`) reads the skin, the
way and the colour from the record of a creature whose number is below 8, a player
character, and takes three zeros for any other. The routine that picks the hair gives an
item by them ([attachment-table.md](../formats/tables/attachment-table.md#the-hair-of-a-look)), and
the game attaches it as it does [the hair of a monster's body
type](#the-hair-of-a-body-type).

### The figure on the screen

The screen on which a player is made shows the body with the looks picked so far
(`004e2c60`). Its own dresser (`004e2a00`; Steam `004fca30`) gives the figure armour of
kind 2 on the torso, the legs, the feet and the waist and bare hands, and calls the same
routines for the textures, the head and the hair.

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
stored, and three of them [fall](creature-behaviour.md#falling) from there: two in
`shadowrealmv0`, by some 1,600 and 2,000 units, and one in `DLTownMAIN72`, by 80. 207 of the
others are stored over where they come to rest, most by a hand's width and two by hundreds of
level units. 21 are stored in the solid and come out of it upwards, six of them from 99 level
units under the grass of a churchyard, and 3 come out of a wall sideways. The Steam release's
two more levels add two monsters and change none of these numbers.

## An item

The loader hands an `I` record to the routine that makes an item lie in the world
(`0050e1b0`; Steam `00531a40`), with its number, its position, its three angles and no
flags.

- The number is an item's, from 1 to the number of items of the
  [item table](../formats/tables/item-table.md).
- The item lies as the model that its record names, a number of the
  [item-model table](../formats/tables/item-model-table.md), at the scale which that table gives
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
which gives the item [a column of smoke](effects/carried-emitters.md#an-item-that-lies-in-the-world).
The overworld's items are made with both flags (`00510660`), but for two records of the list
that the code names by their id and number, which are made with none. All six are stored at
a height of their own, on tables and floors of what is built there.

An item of some models, and a few items by their number, lie with a particle emitter over
them: [carried emitters](effects/carried-emitters.md#an-item-that-lies-in-the-world).

## What the code here does

`odl::level` has these rules:

- `spawned` spawns a creature by a record's numbers: its body type, its position, its heading,
  whether it is unseen, hides, is dormant or dead, and the action it starts with.
  `placed_creatures` does so for the monsters of a level. Given the tables of the gear, both
  also say whether the creature is mirrored and what it shows of what it wears.
- `rolled_gear` rolls the items of a record, `attachments_of` is the rule of the dressing
  with the hair of a body type, `texture_swaps_of` that of the texture swaps on a body, and
  `mirrored` that of the mirroring. The game rolls with its own random numbers. Here the
  rolls of a monster come from a seed made of its creature number and its kind, so a
  place looks the same each time it is loaded.
- `attachments_of_player` is the rule of what a player character shows of what it wears, by
  its people, its sex and its looks, and `armour_of_player` gives the kind of armour on each
  part of its body. A player here has no slots for its hands: the first melee weapon that it
  wears is in the hand of socket 0, or the ranged one while the player [holds
  that](inventory.md#what-the-code-here-does), and the second in the other. All that it wears
  counts, where a monster shows the first ten items.
- `texture_swaps_of_player` gives the texture swaps of a player character by its body type,
  its looks (`odl::data::Look`) and the kind of armour on each part, and `hair_of` the hair
  of a look. The swaps come in the order that `Drawable::swap_textures` takes, the first for
  a texture counting, with the eyes of the two body types under the names of their textures.
- `resting_position` is where an object comes to rest in a level, by the three steps above.
  The props of a level are set down by it as well.
- `ground_item` makes an item of its number, with the emitter that the game gives it, and
  `set_down_in_a_level` is the rule of its flags. `placed_items` makes the items of a level,
  each where it is stored.

`odl::terrain::placed_monsters_of` and `placed_items_of` do the same for the part of the
overworld's list that lies on a block, with the height of the ground for the monsters that
are set down. The first also gives each piece that a monster wears: its model, the bone of
the body it is attached to, and its scale relative to the body. It lists the monsters whose
bodies have texture swaps, with those swaps.

The monsters of a level are numbered from 8 in the order of the level's records, and those
of the overworld from 8 in the order of its list. The game counts on through the levels of
a segment, and numbers the monsters of the overworld as it spawns them.

The [viewer](../viewer/levels.md) draws the monsters and the items of a level and of the
overworld. A monster plays animation 0 of its body type, all those of one body type in the same
pose, and one that is awake [goes about](creature-behaviour.md) in a pose of its own. Both are lit
as a prop without light factors of its own is. A piece that a monster holds is drawn at its bone in
the body's pose, lit as the body is, and is culled on its own. `ModelRenderer` draws an instance
whose world transform mirrors its model with the front-face winding flipped. A body type with
texture swaps is a model of its own, loaded once for the body type and its swaps
([model-drawing.md](model-drawing.md#texture-swaps)).

Two things the game does are left out on purpose. There is no table of 64, so no creature
goes without its textures. And a substitute keeps the full colour of its file, where the
game converts it to 16-bit colour. Both are limits of the game's memory and nothing that
a player is meant to see.

Nothing here makes more than one player character yet. The [viewer](../viewer/README.md#body-types) shows a body
type with the looks given on its command line: `ModelLibrary::dress_player` puts the substitutes
of a player in a body's textures, each with its colours alone, so a texture keeps its alpha as
in both releases. For the thirteen body types with the textures of a player, every substitute of
a bare part and of a head is a file that the game ships and replaces one texture of the body's
model, whatever the skin and the colour. The exceptions are those of the
[table](../formats/tables/body-texture-table.md#the-textures-of-a-player-character): a few kinds of
armour without a file, and the thrall guard's own model.

With the rolls of the code here, 129 of the 254 monsters that the levels of the
Collector's Edition show wear something, 265 pieces in all, and 98 are mirrored. Three
pieces are worn in place of hair, and four are the hair of a body type. Every bone that a
piece goes to is one that the body has, and every model is one that the game ships. Of
the 92 monsters that the overworld shows, 48 wear 92 pieces, eight of them the hair of
a body, and 25 are mirrored. Three
monsters of the levels and six of the overworld have texture swaps on their bodies, eight
different sets of them. Each substitute is a file that the game ships, and it has the
dimensions of the one texture of the body that it replaces.

## Open points

- The looks of the player. The player that the game program plays is dressed in what it
  wears, in a level and on the overworld, but no code here keeps its looks or its hand: it
  has the first looks and is left-handed, as a new character of the game is. On the
  overworld a piece worn in place of its hair is left out. A player whose body type is 1 is
  dressed as any other.
- Whether a script, an event or the console can give [the one item that would end the
  game](../formats/tables/body-texture-table.md#armour-textures) by the file
  it asks for. The shops, the treasures and what the monsters carry do not.
- The looks were compared with the names in the code and the files, not with the game
  on the screen.
- The face and the eyes of body type 25, which the game takes from the monster's record. No
  record of that body type has them.
- Two flags that the attaching routine sets on some pieces, `0x10000` and `0x80000` of the
  object, and the light or the glow that some items carry.
- Whether the game lights a piece as it lights the body.
- The weapon stance of a monster goes by its body type here, not by the weapon it has.
- Whether a monster that is not mirrored looks left-handed in the game, as it does here.
  The game's text calls the player that is not mirrored left-handed, which fits.
- How a dead one lies was not read.
- Whether the game draws a creature as far above the floor as it is set down. The feet of
  most body types are within a few world units of the body's origin, where the model of a prop
  extends below its origin by about as much as the hull is offset above the floor
  ([level.md](../formats/level.md#props)).
- The fading in of a monster, and on the overworld the fading of both with distance.
- A monster of a level that is placed outside the level on its segment's terrain. The code
  here sets every monster of a level down in the level.
- The creature numbers that the game gives: counted on through the levels of a segment,
  and on the overworld in the order in which it spawns the monsters as the player moves.
  Which monster is mirrored goes by them.
- Whether the Steam release differs in any of this. Its routines named above were found,
  and its tables of sockets, hair and texture swaps are those of the Collector's Edition; the
  other routines were not looked for.
