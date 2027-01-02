# Monsters and items

This page describes how the game creates the monsters and items that are placed in
[levels](../formats/level.md#objects-bol) and on [the overworld](../formats/terrain.md#placed-objects-terrdatalst),
where it puts them, and how much of that is built here.

**Source:** the code of the Collector's Edition. The addresses are from that code unless a line says otherwise.

## A monster

The loader of a level's objects adds the level's origin to the position of an `M` record. It hands the position, the
record's number, its angles and its first two option bytes to the routine that spawns a monster (loader `005100c0`,
Steam `005352a0`; spawning `0049c220`, Steam `004ae200`). The loader also gives the monster a creature number. The
placed monsters of a segment are numbered from 8 in the order in which they are loaded, up to 200 in a level and 240 on
the terrain.

That routine

1. reads the monster's record in [`D6MONS.DAT`](../formats/tables/data-tables.md#monsters-d6monsdat) by its number (`0049b9b0`).
   The game does not check the number against the file. The code here refuses a number that has no record;
2. makes an object of the record's body type (`0047dff0`): the model and the scale that the
   [body table](../formats/tables/body-table.md) gives that number;
3. clears the angles about X and Z, so a monster keeps only its heading;
4. sets the monster down on the ground under it, unless its spawn flags say otherwise (see
   [setting an object down](#setting-an-object-down));
5. dresses it according to the gear in its record (see [what a monster wears and
   holds](#what-a-monster-wears-and-holds));
6. applies the spawn flags, which are the first option byte.

| Spawn flag | Meaning |
|---|---|
| `0x01` | The monster starts dormant, in state 13 of the game's states of a creature: it [stands until something wakes it](creature-behaviour.md#which-creatures-are-active) |
| `0x02` | It starts dead. No placed monster has the flag |
| `0x04` | It fades in |
| `0x08` | It stays where the record has it and is not set down |
| `0x10` | It hides, if its record has flag `0x80000` and either spawn flag `0x40` is set or its segment has terrain. A monster that hides is put under the ground, as deep as it is high plus 512 world units, is made unseen and starts dormant. It [comes out](creature-behaviour.md#waking) when somebody is near |
| `0x20` | A monster that hides does not come out by itself (`0048edc0`), only by an event |
| `0x40` | Lets a monster hide where there is no terrain |

A monster whose record has flag `0x40` is spawned but not shown (`0047dff0`). It is a creature like any other: it
follows its script and can be spoken to. Three records have the flag, and flag `0x20` with it: the NPCs that speak for
the [talking heads](npc-scripts.md#the-npc-itself) of the overworld.

**The game only leaves such a creature out of the drawing.** The flag clears one byte of the creature's object when
the object is made (`0047dff0`, Steam `00495510`). In both versions the routine that draws an object is the only one
that reads this byte of a creature (`0048e030`, Steam `004a5710`); the saved game and the network copy it. Neither the
body nor what the creature wears is drawn. Everything else happens to the creature as to any other:

| | What the game does with a creature that is not shown |
|---|---|
| The use key | Finds it like any NPC, so the player speaks to it (`00494bf0`). The script of The Watcher (86) is one of the ten that need no clear line |
| The pointer of Steam | Finds it and names it. The routine puts the model of every creature that it tests in its place and its pose, drawn or not (`005306e0`, `005606b0`) |
| A strike | Meets it like any creature within reach (`00417e90`). [Its script decides](npc-scripts.md#who-is-told-of-an-attack) what comes of that: nothing strikes The Watcher, and the Council of Stones loses no hit points |
| A creature that looks for a target | Takes it like any NPC, which is only once it is provoked (`00494910`) |
| The sounds of its animations | Play, because the update of a creature starts them, not the drawing (`00497cc0`). The three records have no voice |

What keeps the three out of the way is their other flag, `0x20`: nothing collides with them, no door waits for them, and
a missile flies through them (`0050d4f0` called with option 2, Steam `0052ff40`).

The shadow was not read. The game draws what is most likely [the shadow](model-drawing.md#what-this-engine-does-not-do)
from the routine that draws the model, so a creature that is not shown should have none.

The second option byte becomes the creature's instance number (`00492b60`). The instance number tells apart the
characters that share one script (`myinstance`) and picks the
[pose of a statue](creature-behaviour.md#which-creatures-are-active).

The overworld's list is read by another routine (`00530c70`), which spawns its monsters by the same spawning routine
(`00510720` calls it). On the overworld the spawn flags and the option are separate fields in a record of the list.

The game draws a monster with the routine that places the model of any object (`0052e880`): at the monster's position,
rotated by its heading, at the scale of its body type, and lowered by how far it hides.

- The game computes the bounding sphere anew each time, in the pose that the monster has at that moment.
- It lights the monster as it lights an object that has no light factors of its own
  ([model-drawing.md](model-drawing.md#the-light)).
- Every second monster is drawn [mirrored](#mirrored-monsters).
- On the overworld a monster fades out and is culled with distance in the same way as a prop, by the same routine
  (`0048df40`).

A monster that has just been spawned plays animation 0 of its body type, its [idle
animation](creature-animation.md#the-idle-animation), in the weapon stance that the body type is set up with.

## What a monster wears and holds

### Which gear a monster gets

A monster's record has sixteen pieces of gear. Each piece is a placement, a chance in percent and an item
([data-tables.md](../formats/tables/data-tables.md#monsters-d6monsdat)). The routines that copy the record's numbers into a new
creature go through the pieces in order (`00492700`, `00492790`):

- A piece with placement 0 is skipped.
- For every other piece the game rolls a number from 0 to 99. The creature gets the item when the roll is below the
  chance. The game reads the chance as a signed byte.
- A creature has one item for each placement. If two pieces with the same placement both succeed, the creature keeps the
  later one.
- A creature has at most ten items.

### Dressing

The routine that dresses a creature goes through the creature's items and attaches each one that has the flag `0x200` of
the [item table](../formats/tables/item-table.md#flags), according to the item's category and kind (`0047e580`; Steam
`004994a0`). An attachment point on the body is a **socket**: a number that stands for a bone
([attachment-table.md](../formats/tables/attachment-table.md#sockets)).

| Item | Where |
|---|---|
| A weapon | Socket 0, the right hand, or socket 1, the left. The first piece of the record's gear that is this item decides. Placement 1 means the right hand, 2 means the left, and 6 means that the weapon is not shown until the creature [takes it in its hand](combat/missiles.md#which-weapon-a-creature-holds). With no such piece the weapon goes to the right hand |
| A shield | The socket of the body's shield. A body type without one shows none |
| Armour of kind 5, a helm | Socket 10 |
| Armour of kind 6, hair | Socket 10. Hair with the item flag `0x80000` is worn in place of the body's own hair instead (see [where a piece is drawn](#where-a-piece-is-drawn)) |
| Armour of kind 7, a pair of shoulder pieces | The body's two shoulder sockets, the left first. A pair whose record names variant 6 of the body goes to sockets 18 and 19 on the upper arms |
| Armour of kind 8 or 9 | The body's right or left shoulder socket |
| A key or a special item | Socket 20 when its kind is 1 (a gem), and socket 1 otherwise |
| A light | Socket 1 |

The routine that attaches a piece takes the model that the item has when it lies in the world, and looks up that model
for the creature's body type, because a body type can show another model for it (`00510920`; Steam `00532620`). For some
body types the game has the two pieces of a pair of shoulder pieces as models of their own. Of such a pair it shows the
right piece at sockets 11, 16 and 18, and the left piece at sockets 12, 17 and 19.

The routine then makes an object of the model and finds the bone of the socket in the body's model by its name. A
creature has at most sixteen such objects.

The [attachment table](../formats/tables/attachment-table.md) says which sockets a body type uses for its shield and
shoulder pieces, and which models it shows in place of others.

### Texture swaps on a body

Body armour, leg armour, gloves, boots and a belt are not meshes that are attached to the body. Each of these items
names a variant in its [item record](../formats/tables/item-table.md#record-layout-in-the-executable). The routine that
dresses a creature notes the variant of each part as it goes through the items, whether or not the item has the flag
`0x200`. If two items are for the same part, the later one counts. The routine then swaps some of the body's textures
for others ([body-texture-table.md](../formats/tables/body-texture-table.md)):

- **A body type that the game dresses as the player**: body types 78, 80, 81 and 82. Each of them has the armour
  textures of one of the player's body types. For each of the five parts whose variant is from 1 to 18 (a kind of
  armour), the body gets the texture of that kind.
- **Body type 25**, an ogre. The body gets the texture of the variant of its head, which the hair that it wears names,
  and of its torso, legs, feet, hands and waist. The table has only one substitute for this body type, a head with hair,
  which the hair that some of its monsters wear asks for.
- **A marked creature.** A key or a special item that does not have the flag `0x200` and has the number 936 marks the
  creature that has it. These swaps come before the others, and if there are two swaps for one texture, the first
  counts.
  - A marked creature that talks as NPC 50 or 99 gets a scarred face and other eyes.
  - A marked creature that talks as NPC 155 or is of record 814 gets another torso, and so does a marked creature of
    record 813.

Any other body type keeps its textures. The game refuses a substitute whose dimensions differ from those of the texture
that it replaces.

The game keeps the substitute textures of all creatures in one table of 64 entries (`00474000`).

- A substitute that is already in the table is shared. So ten creatures in the same armour use the memory that one
  creature would use.
- A substitute that finds the table full is refused, and the creature keeps its own texture on that part.
- One routine empties the table (`00473fb0`). The game calls it in one place, after it has removed every monster and
  freed their models.

### The hair of a body type

A body type that the game dresses as the player has no hair of its own in its model. Once the items are attached, the
dresser has another routine give the creature the hair of its body type (`00482500`; Steam `00498f30`). Which hair it
gets depends on how much of the hair the helm that it shows leaves
([attachment-table.md](../formats/tables/attachment-table.md#rules-for-each-body-type)).

The hair is an item, and the game attaches it like any other item: at socket 23, or in place of the body's own hair when
the item has the flag `0x80000`. Two of those four body types have hair.

### Where a piece is drawn

The game draws a piece at the transform of its bone: in the pose that the body has at that moment, multiplied by the
body's world transform (`0048dad0`, `00472fa0`). The axes of the piece are those of the bone, divided by the scale of
the body and multiplied by the scale that the [item-model table](../formats/tables/item-model-table.md) gives the
piece's model. So a sword is as long in the hand of a small body as in the hand of a large one.

A piece that is worn in place of hair has no bone. Its model has the body's skeleton. The game draws it with the body's
own world matrix, and plays on it every animation that it plays on the body
([creature-animation.md](creature-animation.md#what-a-creature-wears)).

### Mirrored monsters

The routine that makes a creature's object marks a monster's object as mirrored when the monster's creature number is
odd (`0047dff0`; Steam `00495510`). The exceptions are the body types in a list that the routine holds: 51 body types
([attachment-table.md](../formats/tables/attachment-table.md#rules-for-each-body-type)). The creature numbers below 8
belong to the players, and a player character is mirrored by a mark on its character sheet instead.

A mirrored object has its first axis negated when its matrix is built (`004735d0`), and its triangles are culled with
the winding flipped (`00471930`). What the creature holds follows the bones, so a mirrored monster holds in one hand
what its unmirrored twin holds in the other. The states that have a left and a right form swap their animations for a
mirrored creature ([creature-animation.md](creature-animation.md#left-and-right)).

The models are made with the right hand on the side that the game's world matrix shows as the left, because the matrix
takes model space into a left-handed world without negating an axis
([model-drawing.md](model-drawing.md#the-world-transform)). So a monster that is not mirrored holds the weapon of socket
0 in the hand that looks like its left, and a mirrored monster holds it in the hand that looks like its right. This
follows from the code and the files and was not compared with the game on the screen. The game's own text for [the hand
of a player](#the-looks-of-a-player-character) agrees with it.

## The looks of a player character

The player makes a character on a screen of its own, which has six things to pick (`004da510`). Each pick is a number in
the player's record. A record is 0x8094 bytes, and the record of the first character is at `0311d820`.

| Pick | Choices | In the record |
|---|---|---|
| The people and the sex | 9 | The sex, a u16 at `+0x28`; the people, a u16 at `+0x2a`; and the body type, a u16 at `+0x39` |
| The class | 4 | A byte at `+0x2e` |
| The hand | 2 | A byte at `+0x3d`: 0 for the left and 1 for the right |
| The skin | 3 | A byte at `+0x3e` |
| The way the hair is worn | 7 for a man of the humans or the elves, 3 for a woman of them and for a dwarf. The other peoples have no hair to pick | A byte at `+0x3f` |
| The colour of the hair | 4 | A byte at `+0x40` |

The peoples are numbered as follows: 0 the humans, 1 the elves, 2 the dwarves, 3 the wylvan, 4 the urgoth, 5 the zaur
and 6 the thralls. A people and a sex make a body type of the [body table](../formats/tables/body-table.md)
(`004d7e90`):

| People | Man | Woman |
|---|---|---|
| Humans | 30 | 32 |
| Elves | 65 | 66 |

The other peoples have one body type each: 49 the dwarf, 64 the wylvan, 33 the urgoth, 76 the zaur and 75 the thrall.

A new record has skin 0, the first way to wear the hair and the left hand (`004d7f10`). The colour of its hair is:

- 1 for a woman of the humans and for a man of the elves;
- 2 for a woman of the elves and for a dwarf;
- 0 for the others.

The choice of hand is what mirrors a player. The routine that makes a creature's object marks a player's object as
mirrored when that byte is set, just as it marks a [monster](#mirrored-monsters) with an odd number (`0047dff0`). The
routine that writes a player's picks on the screen shows the game's text 5171, `LEFT-HANDED`, for a byte of 0, and the
text after it, `RIGHT-HANDED`, for 1 (`004d9070`). So the body that is not mirrored is the left-handed one, and the
screen starts with it: a character is left-handed until the player picks the other hand.

**Only the drawing depends on the hand.** The mark goes into the matrix, the winding and the choice between left and right
animations (`00449fb0`, Steam `0045bb60`), and into the places that are taken from a bone: what the player holds
(`0048dad0`, Steam `004a52c0`), and where a missile or a spell leaves from (`00472fa0`, `004731a0`, Steam `00486b90`,
`00486d60`). The [sweep of an attack](combat/swings.md) is the same for both hands, and no rule reads the byte of the
record.

### The textures of a player

The routine that dresses a player notes the kind of armour on each of the five parts of the body from what the player
wears, as the dresser of a creature does (`004825a0`; Steam `00498fb0`). A kind that is not from 0 to 18 counts as 0,
which means that the part wears nothing.

- For each part the dresser asks a routine for the name of the texture. The routine names the texture of a kind of
  armour for the player's body type, its skin, the kind and the part. The dresser has the file `<folder><name>.bmp` put
  in the place of the texture
  ([body-texture-table.md](../formats/tables/body-texture-table.md#the-textures-of-a-player-character)).
- The dresser then has a second routine do the same for the textures of the head, by the body type, the skin and the
  colour of the hair (`00481390`; Steam `00497db0`).

Both routines remember what they last named. The dresser keeps the kind of each part of each player (`03117820`), and
the routine of the head keeps three numbers for each player (`03117680`). A part or a head that has not changed is left
alone.

Another routine sets all of these numbers to -1 (`0043d5e0`), so every part is named at least once, even a bare one. The
skin of a player therefore always comes from a loose file, and never from the texture inside its model.

**When.** The game sets the memory of all eight players to -1 once as a game starts: a new game, a game that is joined
and a game that is loaded (`004449a0`, `00444850`, `005177e0`, `00518aa0`). It sets the memory of a single player
whenever that player's creature is made anew (`0049be30`). A change of segment does not reset the memory, so after it
the dresser names only what changed. The dresser is called:

- after a change of segment, once the player is placed, for every player that is there
  (`004442f0`);
- when a player's creature is set up from its record (`004922f0`), which is when the
  creature is made and when a saved game is loaded;
- from the pack screen, as something worn is put on or taken off (`004df810`) and as a
  weapon is taken in hand (`004df580`);
- when armour or a weapon that is worn leaves the pack (`004a82c0`);
- for two more messages of a network game: the places of the players (`004a1b00`) and the
  record of another player (`004a8620`).

The figure on the screen where a character is made sets the memory of player 0's head to -1 itself before each call
(`004e2a00`). Steam works in the same way, with a routine before the dresser that works out the player again
(`00509410`). Its two resets are `004516b0` and `004addb0`.

### What a player wears and holds

The routine that dresses a player also attaches the items that the player wears and shows, those with the flag `0x200`,
by rules of its own:

| Item | Where |
|---|---|
| A weapon | Socket 0 for the weapon [in the player's hand](inventory.md#the-hands), also a ranged one, and socket 1 for the weapon in the second-hand slot. A weapon that is in neither is not shown |
| A shield | Socket 15, whatever the body type (`00425f00`; Steam `00425a70`): the routine that picks a monster's socket by its body type gives 15 for a player, and 3 for a player whose body type is 1 |
| Armour of kind 5, a helm | Socket 10. A helm with the item flag `0x80000` is worn in place of the hair instead, and is attached after the hair |
| Armour of kind 7, a pair of shoulder pieces | Sockets 16 and 17, the right first. A pair whose record names variant 6 goes to sockets 18 and 19 on the upper arms |
| A light | Socket 1 |

A player shows no single shoulder piece, no hair that is an item that it wears, no key and no gem. Once the items are
attached, the routine gives the player [the hair of its
looks](../formats/tables/attachment-table.md#player-character-hair), as far as its helm leaves hair. A player whose body
type is 1 has no armour on its body and no shoulder pieces.

For a player's piece, the routine that attaches a piece does not look up the model by the body type. A helm and a
shoulder piece have a model for each people and each sex
([attachment-table.md](../formats/tables/attachment-table.md#the-models-of-a-player-character)), which three routines
give (`00510860`, `005108a0`, `005108e0`; Steam `00532560`, `005325a0`, `005325e0`). The model that the item names is
the one that lies in the world, and the model for the people fits the head and the shoulders of that people's body. Any
other piece has the model that its item names.

A player's substitute textures do not go through the list of swaps that a creature's object has. The game writes the
image into the texture of the player's model itself (`00472bd0`; Steam `00486830`). It writes it into every texture
whose name starts with the name that it is given, so of two substitutes for one texture the later one is seen. The
routine knows the eyes of two body types by other names than the ones that the routine of the head asks for:

- Asked for `PCHF_DEFAULT_EYES_O`, it writes into `PCHF_DEFAULT_FACE_EYES_O`.
- Asked for `PCUM_DEFAULT_EYES_O`, it writes into the texture whose name starts with
  `PCUM_DEFAULT_FACEA_EYES_`.
- The name of a face is also the start of the names of those eye textures. When asked for the face, the routine leaves
  the two eye textures alone.

The two versions write the image in different ways.

- **The Collector's Edition** loads the file in 16-bit colour (`004024e0`) and copies all of it (`00472990`), with black
  as the colour key of a masked texture, as for a [creature's swap](model-drawing.md#texture-swaps). The beard of the
  urgoth and the mane of the wylvan are handled differently: the file is loaded in 32-bit colour (`00402b40`), and a
  second routine writes its colours and leaves the alpha of the texture as it was (`00472d90`, `00472ae0`).
- **Steam** has one loader (`004045f0`) and one copy routine (`004866f0`), which always writes the colours and leaves
  the alpha.

The only textures with alpha that a player's substitute goes into are the beard and the mane, the two textures whose
names start with `MASK_`. So both versions look the same.

### The hair of a player

The routine that gives a creature the hair of its body type also serves players (`00482500`). For a creature whose
number is below 8, a player character, it reads the skin, the way the hair is worn and the colour from the creature's
record. For any other creature it takes three zeros. The routine that picks the hair chooses an item by these three
numbers ([attachment-table.md](../formats/tables/attachment-table.md#player-character-hair)), and the game attaches it in
the same way as [the hair of a monster's body type](#the-hair-of-a-body-type).

### The figure on the screen

The screen on which a player is made shows the body with the looks that have been picked so far (`004e2c60`). It has its
own dresser (`004e2a00`; Steam `004fca30`). That dresser gives the figure armour of kind 2 on the torso, the legs, the
feet and the waist, and bare hands, and calls the same routines for the textures, the head and the hair.

## Setting an object down

A routine puts an object on the ground under it and then raises it by a height that the caller gives (`00445d80`):

| Object | Height |
|---|---|
| A monster or a [prop](../formats/level.md#props) | 0 |
| An item in a level | 1 world unit |
| An item on the overworld | 128 world units |

The routine lets the object fall, to 327,670 units under the centre of the world at the lowest, with the game's movement
code (`00416170`), which stops the object where it lands.

In a level, the movement code works in the level's units, which are 16 world units each. It uses the second of the four
hulls of the level's [clip nodes](../formats/level.md#clip-node), the hull for moving an object that is as wide as a
person. Measured on one level, that hull is offset by 32 level units from the walls, 2 above the floors and 4 below the
ceilings. So an object that has been set down has its origin 2 level units and a little more above the floor that is
drawn: 32 world units, about a fiftieth of the height of a man's body.

1. An object that is stored inside the solid of the hull is first moved out of it (`00416050`). The game tries a tenth
   of a level unit along x, back along x, along z, back along z, upwards and downwards, and takes the first of these
   positions that is in the open. If none of them is, it tries twice as far, and so on.
2. The object is raised by 48 level units, or as far as the hull lets it rise.
3. The object falls from there. The fall is traced through every model of the level, each at its stored position, and
   ends a thirty-second of a level unit before the plane that it hits (`004087e0`, `00406cc0`, `00406a60`).

An object with nothing under it stays where it was.

Where a segment has terrain and the object is not inside one of the segment's levels, the object takes the height of the
ground under it.

This is what happens to the 254 monsters that the levels of the Collector's Edition place:

- 14 stay where they are stored. Three of these then [fall](creature-behaviour.md#falling): two in `shadowrealmv0`, by
  some 1,600 and 2,000 units, and one in `DLTownMAIN72`, by 80 units.
- 207 of the others are stored above the place where they come to rest, most of them by a hand's width and two by
  hundreds of level units.
- 21 are stored inside the solid and come out of it upwards. Six of these come from 99 level units under the grass of a
  churchyard.
- 3 come out of a wall sideways.

The two extra levels of Steam add two monsters and change none of these numbers.

## An item

The loader hands an `I` record to the routine that makes an item lie in the world (`0050e1b0`; Steam `00531a40`), with
the item's number, its position, its three angles and no flags.

- The number is an item's, from 1 to the number of items of the
  [item table](../formats/tables/item-table.md).
- The item lies in the world as the model that its record names, which is a number in the [item-model
  table](../formats/tables/item-model-table.md), at the scale that the table gives that model. A number past the end of
  the table is refused.
- It lies at the record's position, rotated by all three of its angles, as a
  [prop](model-drawing.md#the-transform-of-a-prop) is.

The caller of the routine gives it flags:

| Flag | Meaning |
|---|---|
| `0x01` | The item is set down. On the overworld this applies only to an item whose height is exactly 0, which then lies 128 units above the ground. In a level the item comes to rest one world unit above the place where an object is [set down](#setting-an-object-down) |
| `0x02` | In a level, an item that is set down may end up higher than it is stored. Without the flag, such an item is put back where it is stored |

The loader of a level gives no flags (`005100c0`; Steam `005352a0`), so each item of a level lies where it is stored. Of
the record's first option byte, the loader reads bit `0x02`, which gives the item [a column of
smoke](effects/carried-emitters.md#an-item-that-lies-in-the-world).

The overworld's items are made with both flags (`00510660`). The exceptions are two records of the list that the code
names by their id and number, which are made with no flags. All six of these items are stored at a height of their own,
on tables and floors of the buildings there.

Items of some models, and a few items picked by their number, lie with a particle emitter over them: see [carried
emitters](effects/carried-emitters.md#an-item-that-lies-in-the-world).

## What this engine does

`odl::level` has these rules:

- `spawned` spawns a creature from the numbers of a record: its body type, its position, its heading, whether it is
  unseen, hides, is dormant or dead, and the action that it starts with. `placed_creatures` does this for the monsters
  of a level. When they are given the tables of the gear, both also say whether the creature is mirrored and what it
  shows of what it wears.
- A creature that is not shown is [in the simulation like any other](#a-monster), as in the game: the player speaks to
  it and strikes at it, and the pointer finds it. Only the scenes leave it out, so nothing of it is drawn.
- `rolled_gear` rolls the items of a record. `attachments_of` is the rule for dressing a creature, including the hair of
  a body type. `texture_swaps_of` is the rule for the texture swaps on a body, and `mirrored` the rule for mirroring.
  The game rolls with its own random numbers. Here the rolls for a monster come from a seed that is made of its creature
  number and its kind, so a place looks the same each time it is loaded.
- `attachments_of_player` is the rule for what a player character shows of what it wears, by its people, its sex and its
  looks. `armour_of_player` gives the kind of armour on each part of its body. A player here has no slots for its hands:
  the first melee weapon that it wears is in the hand of socket 0, or the ranged weapon while the player [holds
  that](inventory.md#what-this-engine-does), and the second weapon is in the other hand. Everything that the player
  wears counts, while a monster shows only its first ten items.
- `player_texture_swaps` gives the texture swaps of a player character by its body type, its looks
  (`odl::data::Look`) and the kind of armour on each part. `hair_of` gives the hair of a look. The swaps come in the
  order that `Drawable::swap_textures` takes, where the first swap for a texture counts, and the eyes of the two body
  types are under the names of their textures.
- A right-handed player is drawn mirrored, as a mirrored monster is: `PlayerCharacter::drawn` marks the creature, and
  `transform_of` negates the first axis.
- `resting_position` is where an object comes to rest in a level, by the three steps above. The props of a level are set
  down by it as well.
- `ground_item` makes an item from its number, with the emitter that the game gives it. `level_item_position` is the
  rule of its flags. `placed_items` makes the items of a level, each where it is stored.

`odl::terrain::placed_monsters_of` and `placed_items_of` do the same for the part of the overworld's list that lies on a
block. They use the height of the ground for the monsters that are set down. `placed_monsters_of` also gives each piece
that a monster wears: its model, the bone of the body that it is attached to, and its scale relative to the body. It
lists the monsters whose bodies have texture swaps, together with those swaps.

The monsters of a level are numbered from 8 in the order of the level's records, and the monsters of the overworld from
8 in the order of its list. The game instead keeps counting through the levels of a segment, and numbers the monsters of
the overworld as it spawns them.

The [viewer](../viewer/levels.md) draws the monsters and the items of a level and of the overworld.

- A monster plays animation 0 of its body type, and all monsters of one body type are in the same pose. A monster that
  is awake [goes about](creature-behaviour.md) in a pose of its own. Both are lit in the same way as a prop that has no
  light factors of its own.
- A piece that a monster holds is drawn at its bone in the body's pose. It is lit as the body is, and is culled on its
  own.
- `ModelRenderer` draws an instance whose world transform mirrors its model with the front-face winding flipped.
- A body type with texture swaps is a model of its own, loaded once for each combination of body type and swaps
  ([model-drawing.md](model-drawing.md#texture-swaps)).

Two things that the game does are left out on purpose:

- There is no table of 64 substitute textures, so no creature goes without its textures.
- A substitute keeps the full colour of its file, while the game converts it to 16-bit colour.

Both are limits of the game's memory and nothing that a player is meant to see.

The player's look (`odl::data::Look`) and hand are part of `odl::data::Character`, and [a saved game keeps
them](../formats/engine-saves.md#the-character-of-a-player). When they change, a level, the overworld, the portrait and the
figure on the pages dress the player again.

Nothing here makes more than one player character yet. The [viewer](../viewer/README.md#body-types) shows a body type
with the looks given on its command line. `ModelLibrary::dress_player` puts the substitutes of a player in a body's
textures, each with only its colours, so a texture keeps its alpha as in both versions.

Thirteen body types have the textures of a player. For them, every substitute of a bare part and of a head is a file
that the game ships, and it replaces one texture of the body's model, whatever the skin and the colour. The exceptions
are those of the [table](../formats/tables/body-texture-table.md#the-textures-of-a-player-character): a few kinds of
armour without a file, and the thrall guard's own model.

With the rolls of the code here, the monsters look like this:

- Of the 254 monsters that the levels of the Collector's Edition show, 129 wear something, 265 pieces in all, and 98 are
  mirrored. Three pieces are worn in place of hair, and four are the hair of a body type.
- Of the 92 monsters that the overworld shows, 48 wear 92 pieces, eight of which are the hair of a body, and 25 are
  mirrored.
- Three monsters of the levels and six of the overworld have texture swaps on their bodies, eight different sets of
  them.

Every bone that a piece goes to is one that the body has, and every model is one that the game ships. Each substitute is
a file that the game ships, and it has the dimensions of the one texture of the body that it replaces.

## Open points

- A player whose body type is 1 is dressed like any other player.
- Whether a script, an event or the console can give [the one item that would end the
  game](../formats/tables/body-texture-table.md#armour-textures) because of the file that it asks for. The shops, the
  treasures and what the monsters carry do not give it.
- Whether the looks match the game on the screen. They were compared only with the names in the code and the files.
- The face and the eyes of body type 25, which the game takes from the monster's record. No
  record of that body type has them.
- Two flags that the attaching routine sets on some pieces, `0x10000` and `0x80000` of the
  object, and the light or the glow that some items carry.
- Whether the game lights a piece as it lights the body.
- The weapon stance of a monster goes by its body type here, not by the weapon it has.
- Whether a monster that is not mirrored looks left-handed in the game, as it does here.
  The game's text calls the player that is not mirrored left-handed, which fits.
- How a dead monster lies.
- Whether the game draws a creature as far above the floor as it is set down. The feet of most body types are within a
  few world units of the body's origin, whereas the model of a prop extends below its origin by about as much as the
  hull is offset above the floor ([level.md](../formats/level.md#props)).
- The fading in of a monster, and on the overworld the fading of both with distance.
- Whether a spell in flight meets a creature that nothing collides with (flag `0x20`), as the three that are not shown
  are. The game leaves only bystanders out of that test and tests the triangles of the creature's model (`0050d4f0`
  called with option 4). Here a flight tests the cylinder that a creature collides with, and such a creature has none.
  Where the Collector's Edition has the model of a creature that it never draws was not read.
- What happens to a monster of a level that is placed outside the level, on the terrain of its segment. The code here
  sets every monster of a level down in the level.
- The creature numbers that the game gives. It keeps counting through the levels of a segment, and on the overworld it
  numbers the monsters in the order in which it spawns them as the player moves. Which monster is mirrored depends on
  these numbers.
- Whether Steam differs in any of this. Its routines named above were found, and its tables of sockets, hair and texture
  swaps are the same as those of the Collector's Edition. The other routines were not searched for.
