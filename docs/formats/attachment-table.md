# The attachment table

What a creature wears and holds is drawn as models of their own, each attached to a bone of
the creature's body type. Which bone an item goes to, which model is shown for it, and whether
the creature is drawn mirrored are not in a data file. They are rules of the game's code and
a few small tables in the executable.

| | Collector's Edition (1.5C) | Steam Edition |
|---|---|---|
| Makes a creature's object | `0047dff0` | `00495510` |
| Dresses a creature | `0047e580` | `004994a0` |
| Attaches an item to a creature | `00510920` | `00532620` |
| Picks the sockets of a body type's shoulders | `0047e4c0` | `00495950` |
| Picks the socket of a body type's shield | `00425f00` | `00425a70` |
| Gives a creature the hair of its body type | `00482500` | `00498f30` |
| Picks the hair of a body type | `00482050` | `00498ab0` |
| Picks the helm of a member's people | `00510860` | `00532560` |
| Picks the right and the left shoulder piece of a member's people | `005108a0`, `005108e0` | `005325a0`, `005325e0` |
| Table of sockets | `00610748` | `007557c0` |
| Sockets | 28 | 28 |
| Body types | 162 | 162 |
| Body types that are never mirrored | 51 | 51 |
| Body types with hair of their own | 7 | 7 |
| Body types whose hair goes by the looks of a member | 7 | 7 |
| Models shown in place of an item's | 15 | 15 |
| Pairs of shoulder pieces | 7 | 7 |
| Helms with models for the peoples of the party | 24 | 24 |
| Pairs of shoulder pieces with such models | 16 | 16 |

Both releases have the same sockets, the same rules for every body type and the same tables of
models. How the game uses them is in
[monsters-and-items.md](../systems/monsters-and-items.md#what-a-monster-wears-and-holds).

## Sockets

The code names an attachment point on a body by a number, a socket. The table of sockets
holds 28 pointers to the names of bones, and the routine that attaches an item finds the
bone of that name in the body's model with Granny's `GrannyFindBoneByName`: the name has to
match letter for letter. The routine does not check the number against the table.

The routine that dresses a creature names six sockets itself, and the one that gives a
creature the hair of its body type a seventh:

| Socket | Bone | For |
|---|---|---|
| 0 | `HandRBase` | A weapon in the right hand |
| 1 | `HandLBase` | A weapon in the left hand, a key, a light |
| 10 | `HelmBase` | A helm, and hair that is not worn in place of the body's own |
| 18 | `UARBase` | The right piece of a pair worn on the upper arms |
| 19 | `UALBase` | The left one |
| 20 | `GemBase` | A gem |
| 23 | `HelmBase` | The hair of a body type, for a creature that has picked none |

It asks two other routines for the sockets of a shield and of shoulder pieces, which go by
the body. The names of the other sockets speak of sheaths, breath, nostrils and eyes. Where
the game uses those was not read.

## The rules of a body type

A body type is an entry of the [body table](body-table.md).

- **Mirrored.** The routine that makes a creature's object flags the object of a monster
  whose creature number is odd as mirrored, unless its body type is one of a list that the
  routine holds: 51 of the 162 body types. A body type past the table is mirrored.
- **The shield.** One routine gives the socket of a creature's shield by its body type. 78
  body types carry it on `ShieldLBase`, socket 15, and 34 on `ShieldBase01`, socket 3, which
  a body type past the table gets too. One has socket 2. For 49 body types the routine gives -1,
  and such a creature shows no shield.
- **The shoulders.** Another routine gives the socket of the left shoulder and that of the
  right one. 94 body types have `ShoulderLeftBase` and `ShoulderRightBase`, sockets 12 and 11,
  as a body type past the table does, and 68 have `ShoulderLBase` and `ShoulderRBase`, sockets
  17 and 16.
- **The hair.** A fourth routine gives the item that is the hair of a creature, by its
  body type and by what its helm leaves of the hair: a number from 0 to 5 that the helm's item
  keeps in its field `stance`, 0 for a bare head. It takes three more numbers, the looks
  that a member of the party picked: its skin, the way it wears its hair and the colour
  of its hair. They are 0 for any other creature. With
  those at 0, seven body types have hair: an item for a bare head, most of them another
  under a helm of kind 1, and none under a helm of kind 4. The game gives this hair to
  the creatures that it [dresses as the
  party](../systems/monsters-and-items.md#the-hair-of-a-body-type).

## The hair of a look

The player picks the skin of a member of the party, one of seven or three ways to wear
its hair, and one of four colours
([monsters-and-items.md](../systems/monsters-and-items.md#the-looks-of-a-member-of-the-party)).
The routine that picks the hair gives other items for them on seven body types:

| Body type | Hair |
|---|---|
| 30, 65: the men of the humans and the elves | None the first way. Each of the six other ways has an item for each colour |
| 32, 66: their women; 49: the dwarf | An item for each of three ways and each colour |
| 64: the wylvan; 81: the monsters' wylvan | A mane by the skin, the same whatever else is picked |

Each of those is an item for a bare head and for the helms of kinds 3 and 5, and
another under a helm of kind 1. The dwarf has a third under a helm of kind 2. The first
way of the women and of the dwarf has cases of their own in the code: one of its four
colours has items from elsewhere in the item table, and the woman of the
humans has four more items for it under a helm of kind 5. That colour is the one that a
new member of the body type starts with.

The urgoth and the zaur have no hair, and the thrall has the hair of its body type whatever
is picked. For a way past those that the player is offered, the routine's arithmetic
still gives items.

In both releases every item that a look gives has a model that the game ships, 196
items on body types in all.

## Models shown in place of an item's

An item names the model it lies in the world as, a number of the
[item-model table](item-model-table.md). The routine that attaches an item to a creature
looks that model up for the creature's body type before it loads it.

- A table of 15 records of 12 bytes: a body type, a model, and the model to show in its place.
  The first record that has both the body type and the model counts. Nine body types have such
  records, one of them five.
- A table of 7 records of 16 bytes: a body type, the model of a pair of shoulder pieces, and
  the models of its right and its left piece. Two routines read it, one for each side.
  The item of a pair names one model for both pieces, and a body type that is not in the table
  shows that one on both shoulders.

## The models of a member of the party

For a member of the party the attaching routine looks up neither of those tables. It
asks three routines of its own for the model of a helm and for those of the two pieces
of a pair of shoulder pieces, each with the model that the item names, the member's
people and its sex
([monsters-and-items.md](../systems/monsters-and-items.md#what-a-member-wears-and-holds)).

- A list of 24 models of helms, each with the number of a row, and a table of rows: 16
  peoples to the row, and for each a model for a man and one for a woman.
- A list of 16 models of pairs with their rows, and rows of 16 peoples with a right and
  a left piece for a man and for a woman. One routine gives the right piece and one the
  left.

The first record of a list that has the model counts, and a model that is in neither list
is shown as it is. The seven peoples that the player can pick have models of their own
for most helms and pairs, and the women of the humans and the elves others than the men.
No member is of a people of the nine other places of a row, which hold models of the
humans. Both releases have the same lists and rows.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes these rules, to `attachments.odl`.

```sh
dltool import <game-dir> <out-dir>              # writes <out-dir>/attachments.odl among others
dltool attachments <out-dir>/attachments.odl    # the sockets, each body type's rules, the models, the hair of the looks, a member's models
```

The importer (`extract_attachments`) works without fixed addresses:

1. It looks for the string `HandRBase` and for a table of pointers in the data that starts
   with it. The game never checks a socket's number, so the table is taken to be as long as
   names of bones follow one another.
2. It looks for the string `DAK: INVALID ATTACHITEM RECORD FOR OBJECT: %d`, which the
   routine that attaches an item reports when it is handed none. The routine that dresses a
   creature is the one that calls it in the most places, four at the least.
3. It runs each routine that the dresser calls in the importer's x86 interpreter, for
   every body type of the body table and for one number past them. The one that picks the
   shoulders takes a body type and a side and has to give a socket of the table for each. The
   one that picks the shield takes a creature: what it reads first of the game's memory
   is the creature's body type, and the importer hands it one body type after another there. One
   routine and no more has to fit each of the two.
4. The routine that picks the hair is not called by the dresser itself but by one that the
   dresser calls. Among those the importer looks for the ones that take 12 bytes off the
   stack, and runs each for every body type and every kind of helm from 0 to 5 with three zeros
   on the stack. The one that gives 16-bit numbers, not the same for all body types, and none
   for a body type past the table is the routine. The importer then runs it for every body type
   with each of the 84 looks on the stack: 3 skins, 7 ways and 4 colours. It keeps the
   hair of the looks of a body type where some look gives other hair than three zeros do.
5. The routine that makes a creature's object is one that calls the set-up of a body type, which
   the import of the [body table](body-table.md#getting-the-table) has found, in two places
   or more. The importer runs it for an odd creature and an even one of each body type, with
   every routine it calls replaced by a stub that hands back the same empty block of memory.
   The one byte of that block that is 1 for the odd creature and 0 for the even one is the
   flag, and a body type whose odd creature lacks it is never mirrored.
6. Among the routines that the attaching routine calls it looks for those that take a body type
   and a model and give the model back unchanged for numbers that no table holds. It runs
   each with the body type and the model of every record that the routine reads, and notes
   where the routine reads the body type, the model and what it gives. One table has to be read
   by a single routine and one by two, which is the table of the pairs.

7. Among the routines that the attaching routine calls it also looks for those that take
   four bytes off the stack and give a model back unchanged for a number that no table
   holds. What such a routine reads on the way is its list of models. The importer runs
   it with each of them for 16 peoples and both sexes, and what it gives has to be what
   it read last. One list has to be read by a single routine, the helms, and one by two,
   of which the one that reads its answer from the lower address gives the right piece.

`odl::data::AttachmentTable` reads the imported file.

### The imported file

`attachments.odl` is little-endian: a 24-byte header, then the parts.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLA` |
| 0x04 | u32 | Format version, 4. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |

| Part | Layout |
|---|---|
| Sockets | u32 count, then for each a u8 length and the name of its bone |
| Rules of a body type past the table | 16 bytes, as below |
| Rules of the body types | u32 count, then 16 bytes for each body type in order of its number |
| Models shown in place of an item's | u32 count, then three i32 each: body type, model, model shown |
| Pairs of shoulder pieces | u32 count, then four i32 each: body type, model, right piece, left piece |
| Hair of the looks | u32 count, then for each body type an i32 number and 84 looks of 6 × u16: the item by the kind of helm, as in the rules of a body type. A look's place is (skin × 7 + way) × 4 + colour |
| Helms of a member | u32 count, then for each an i32 model and 16 peoples of two i32: the model that a man and that a woman of the people show |
| Right shoulder pieces of a member | The same |
| Left shoulder pieces of a member | The same |

The rules of a body type:

| Type | Meaning |
|---|---|
| u8 | 1 when an odd creature of the body type is mirrored, 0 when none is |
| u8 | Socket of the shield, 0xFF for none |
| u8 | Socket of the left shoulder |
| u8 | Socket of the right shoulder |
| 6 × u16 | The item that is the body type's hair, by the kind of helm from 0 to 5; 0 for none |

A file holds at most 64 sockets, 1,024 body types and 1,024 records of each table of models,
and a socket of a body type has to be one of the file's. The import refuses hair that is no
item of the [item table](item-table.md), that of a look too.

Imported files are original data and stay out of the repository.
