# The attachment table

The things a creature wears and holds are drawn as separate models, each attached to a bone of the creature's body
type. No data file says which bone an item goes to, which model is shown for it, and whether the creature is drawn
mirrored. These are rules of the game's code and a few small tables in the executable.

| | Collector's Edition (1.5C) | Steam |
|---|---|---|
| Makes a creature's object | `0047dff0` | `00495510` |
| Dresses a creature | `0047e580` | `004994a0` |
| Attaches an item to a creature | `00510920` | `00532620` |
| Picks the sockets of a body type's shoulders | `0047e4c0` | `00495950` |
| Picks the socket of a body type's shield | `00425f00` | `00425a70` |
| Gives a creature the hair of its body type | `00482500` | `00498f30` |
| Picks the hair of a body type | `00482050` | `00498ab0` |
| Picks the helm of a player's people | `00510860` | `00532560` |
| Picks the right and the left shoulder piece of a player's people | `005108a0`, `005108e0` | `005325a0`, `005325e0` |
| Table of sockets | `00610748` | `007557c0` |
| Sockets | 28 | 28 |
| Body types | 162 | 162 |
| Body types that are never mirrored | 51 | 51 |
| Body types with hair of their own | 7 | 7 |
| Body types whose hair goes by the looks of a player | 7 | 7 |
| Models shown in place of an item's | 15 | 15 |
| Pairs of shoulder pieces | 7 | 7 |
| Helms with models for the peoples of the player | 24 | 24 |
| Pairs of shoulder pieces with such models | 16 | 16 |

Both versions have the same sockets, the same rules for every body type and the same tables of models.
[monsters-and-items.md](../../systems/monsters-and-items.md#what-a-monster-wears-and-holds) describes how the game uses
them.

## Sockets

The code names an attachment point on a body by a number, called a socket. The table of sockets holds 28 pointers to
the names of bones. To attach an item, the game finds the bone of that name in the body's model with Granny's
`GrannyFindBoneByName`, so the name has to match letter for letter. The routine that attaches an item does not check
the socket number against the table.

The routine that dresses a creature names six sockets itself. The routine that gives a creature the hair of its body
type names a seventh:

| Socket | Bone | For |
|---|---|---|
| 0 | `HandRBase` | A weapon in the right hand |
| 1 | `HandLBase` | A weapon in the left hand, a key, a light |
| 10 | `HelmBase` | A helm, and hair that is not worn in place of the body's own |
| 18 | `UARBase` | The right piece of a pair worn on the upper arms |
| 19 | `UALBase` | The left one |
| 20 | `GemBase` | A gem |
| 23 | `HelmBase` | The hair of a body type, for a creature that has picked none |

For the sockets of a shield and of shoulder pieces, the dresser asks two other routines, and the answer depends on the
body. The names of the other sockets speak of sheaths, breath, nostrils and eyes. It is not known where the game uses
them.

## Rules for each body type

A body type is an entry of the [body table](body-table.md).

- **Mirrored.** The routine that makes a creature's object flags a monster as mirrored if its creature number is odd.
  The exception is a body type on a list that the routine holds, which has 51 of the 162 body types. A body type past
  the table is mirrored.
- **The shield.** One routine gives the socket of a creature's shield by its body type:

  | Number of body types | Bone | Socket |
  |---|---|---|
  | 78 | `ShieldLBase` | 15 |
  | 34, and a body type past the table | `ShieldBase01` | 3 |
  | 1 | | 2 |
  | 49 | | -1: the creature shows no shield |
- **The shoulders.** Another routine gives the sockets of the left and the right shoulder:

  | Number of body types | Bones (left, right) | Sockets |
  |---|---|---|
  | 94, and a body type past the table | `ShoulderLeftBase`, `ShoulderRightBase` | 12 and 11 |
  | 68 | `ShoulderLBase`, `ShoulderRBase` | 17 and 16 |
- **The hair.** A fourth routine gives the item that is the hair of a creature. It goes by:
  - the body type;
  - what the creature's helm leaves of the hair, a number from 0 to 5 that the helm's item keeps in its field `stance`,
    0 for a bare head;
  - three more numbers, the looks that a player character picked: its skin, the way it wears its hair and the colour of
    its hair. They are 0 for any other creature.

  With the three looks at 0, seven body types have hair: an item for a bare head, most of them another item under a
  helm of kind 1, and no item under a helm of kind 4. The game gives this hair to the creatures that it
  [dresses as the player](../../systems/monsters-and-items.md#the-hair-of-a-body-type).

## Player character hair

The player picks a skin for the player character, one of seven ways to wear its hair, or one of three, and one of four
colours ([monsters-and-items.md](../../systems/monsters-and-items.md#the-looks-of-a-player-character)). On seven body
types, the routine that picks the hair gives other items for these choices:

| Body type | Hair |
|---|---|
| 30, 65: the men of the humans and the elves | None the first way. Each of the six other ways has an item for each colour |
| 32, 66: their women; 49: the dwarf | An item for each of three ways and each colour |
| 64: the wylvan; 81: the monsters' wylvan | A mane by the skin, the same whatever else is picked |

Each of these is an item for a bare head and for the helms of kinds 3 and 5, and there is another item under a helm of
kind 1. The dwarf has a third item under a helm of kind 2.

The first way of the women and of the dwarf has cases of its own in the code:

- One of its four colours has items from elsewhere in the item table.
- The woman of the humans has four more items for that colour under a helm of kind 5.
- That colour is the one that a new character of the body type starts with.

The urgoth and the zaur have no hair. The thrall has the hair of its body type whatever is picked. For a way of wearing
the hair past those that the player is offered, the routine's arithmetic still gives items.

In both versions, the game ships a model for every item that a look gives, 196 items on body types in all.

## Replacement item models

An item names the model that it has when it lies in the world, as a number of the
[item-model table](item-model-table.md). Before the routine that attaches an item to a creature loads that model, it
looks the model up for the creature's body type in two tables:

- A table of 15 records of 12 bytes: a body type, a model, and the model to show in its place. The first record that has
  both the body type and the model counts. Nine body types have such records, and one of them has five.
- A table of 7 records of 16 bytes: a body type, the model of a pair of shoulder pieces, and the models of its right and
  its left piece. Two routines read it, one for each side. The item of a pair names one model for both pieces, and a
  body type that is not in the table shows that model on both shoulders.

## The models of a player character

For a player character, the routine that attaches an item does not use these two tables. It asks three routines of its
own for the model of a helm and for the models of the two pieces of a pair of shoulder pieces. Each routine gets the
model that the item names, the player's people and its sex
([monsters-and-items.md](../../systems/monsters-and-items.md#what-a-player-wears-and-holds)). The routines use these
lists:

- A list of 24 models of helms, each with the number of a row, and a table of rows. A row has 16 peoples, and for each
  people a male and a female model.
- A list of 16 models of pairs with their rows. A row has 16 peoples, with a right and a left piece for a man and for a
  woman. One routine gives the right piece and one the left.

The first record of a list that has the model counts. A model that is in neither list is shown as it is.

The seven peoples that the player can pick have models of their own for most helms and pairs. The women of the humans
and the elves have other models than the men. A row also has places for nine other peoples, which hold models of the
humans, and no player is of one of these peoples. Both versions have the same lists and rows.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes these rules, to `attachments.odl`.

```sh
dltool import <game-dir> <out-dir>              # writes <out-dir>/attachments.odl among others
dltool attachments <out-dir>/attachments.odl    # the sockets, each body type's rules, the models, the hair of the looks, a player's models
```

The importer (`extract_attachments`) works without fixed addresses:

1. It looks for the string `HandRBase` and for a table of pointers in the data that starts with it. The game never
   checks a socket's number, so the importer takes the table to go on for as long as names of bones follow one another.
2. It looks for the string `DAK: INVALID ATTACHITEM RECORD FOR OBJECT: %d`, which the routine that attaches an item
   reports when it gets no item. The routine that dresses a creature is the one that calls the attaching routine in the
   most places, at least four.
3. It runs each routine that the dresser calls in the importer's x86 interpreter, for every body type of the body table
   and for one number past them.
   - The routine that picks the shoulders takes a body type and a side, and has to give a socket of the table for each.
   - The routine that picks the shield takes a creature. The first thing it reads of the game's memory is the
     creature's body type, and the importer hands it one body type after another there.

   Exactly one routine has to fit each of the two descriptions.
4. The routine that picks the hair is not called by the dresser itself but by a routine that the dresser calls. Among
   the routines called that way, the importer looks for the ones that take 12 bytes off the stack. It runs each for
   every body type and every kind of helm from 0 to 5, with three zeros on the stack.
   - The routine it wants is the one that gives 16-bit numbers that are not the same for all body types, and no number
     for a body type past the table.
   - The importer then runs it for every body type with each of the 84 looks on the stack: 3 skins, 7 ways and 4
     colours.
   - It keeps the hair of the looks of a body type if some look gives other hair than three zeros do.
5. The routine that makes a creature's object is one that calls the set-up of a body type in two places or more. The
   import of the [body table](body-table.md#getting-the-table) has already found the set-up.
   - The importer runs the routine for an odd and an even creature of each body type, with every routine it calls
     replaced by a stub that hands back the same empty block of memory.
   - The one byte of that block that is 1 for the odd creature and 0 for the even creature is the flag. A body type
     whose odd creature lacks the flag is never mirrored.
6. Among the routines that the attaching routine calls, it looks for those that take a body type and a model and give
   the model back unchanged for numbers that no table holds. It runs each with the body type and the model of every
   record that the routine reads, and notes where the routine reads the body type, the model and what it gives. One
   table has to be read by a single routine and another by two routines. The table read by two is the table of the
   pairs.

7. Among the routines that the attaching routine calls, it also looks for those that take four bytes off the stack and
   give a model back unchanged for a number that no table holds. What such a routine reads on the way is its list of
   models. The importer runs the routine with each model of the list for 16 peoples and both sexes, and what the
   routine gives has to be what it read last. One list has to be read by a single routine: that is the list of the
   helms. Another has to be read by two routines, of which the one that reads its answer from the lower address gives
   the right piece.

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
| Helms of a player | u32 count, then for each an i32 model and 16 peoples of two i32: the model that a male and a female of the people show |
| Right shoulder pieces of a player | The same |
| Left shoulder pieces of a player | The same |

The rules of a body type:

| Type | Meaning |
|---|---|
| u8 | 1 when an odd creature of the body type is mirrored, 0 when none is |
| u8 | Socket of the shield, 0xFF for none |
| u8 | Socket of the left shoulder |
| u8 | Socket of the right shoulder |
| 6 × u16 | The item that is the body type's hair, by the kind of helm from 0 to 5; 0 for none |

A file holds at most 64 sockets, 1,024 body types and 1,024 records of each table of models, and a socket of a body
type has to be one of the file's. The import refuses hair that is not an item of the [item table](item-table.md), and
this goes for the hair of a look too.

Imported files are original data and stay out of the repository.
