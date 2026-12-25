# The body-texture table

A creature that wears a jerkin has no jerkin hung on it. The jerkin is painted on: the
game shows another picture in place of the texture of the body's torso. Which picture
takes the place of which texture is not in a data file. It is in the game's code and in
two tables of names in the executable.

| | Collector's Edition (1.5C) | Steam Edition |
|---|---|---|
| Dresses a creature | `0047e580` | `004994a0` |
| Names the picture of a kind of armour | `0047efe0` | `00495a10` |
| Table of the variants of a body | `00617874` | `0075a058` |
| Kinds of armour | 18 | 18 |
| Sets of armour pictures | 9 | 9 |
| Bodies in the table of variants | 2 | 2 |

Both releases name the same pictures for every body. How the game uses them is in
[monsters-and-items.md](../systems/monsters-and-items.md#the-pictures-on-a-body).

## A swap

The game knows a swap by three texts: the start of a texture's name, a folder, and the
name of a picture. The picture is the file `<folder><picture>.bmp` in the game's folder, a
BMP of 24 bits that is not compressed. It is shown in place of every texture of the body
whose name starts with the first text, whatever the case of the letters
([model-drawing.md](../systems/model-drawing.md#a-picture-in-place-of-a-texture)).

The folders are `grn_texture/monster/` and one for each people of the party, such as
`grn_texture/pchm/`.

## The pictures of armour

An item of armour or a belt names a kind of armour, from 1 to 18, in the field
`body_variant` of its [record](item-table.md#record-layout-in-the-executable). One routine gives the swap for a
kind and a part of the body. It takes:

- the body, a number of the [body table](body-table.md);
- a skin, which is 0 for a creature that is not of the party;
- the kind of armour;
- the part: 0 the torso, 1 the legs, 2 the hands, 3 the feet, 4 the waist;
- where to write the three texts.

It holds a table of 19 rows of five names, made for one body of the party. The first row
has the names of that body's own textures, such as `PCHM_DEFAULT_TORSO`, and each other
row the pictures of one kind of armour. For another body the routine changes letters of
those names and picks another folder, so each people of the party has pictures of its
own. A body that is not one of them gets the names as the table has them.

The importer keeps what the routine gives for skin 0. For the 162 bodies that is 9 sets:
one that 150 bodies share, and eight for the twelve others, four of them for two bodies
each.

## The variants of a body

The second table is for bodies that are not dressed as the party is. It has a block of
288 bytes for each body from body 24 on: eight slots of nine pointers, the name of a
texture and the names of eight pictures. A pointer to an empty text means there is none.

| Slot | Shows |
|---|---|
| 0 | The head, by the hair the creature wears |
| 1 | The torso, by its body armour |
| 2 | The legs, by its leg armour |
| 3 | The feet, by its boots |
| 4 | The hands, by its gloves |
| 5 | The waist, by its belt |
| 6 | The face |
| 7 | The eyes |

Variant 1 is the first picture of a slot. The table holds two bodies, 24 and 25, and the
routine that dresses a creature reads it for body 25 alone. In both releases the block of
body 25 has a single picture: variant 1 of its head. The block of body 24 names pictures
in seven of its slots, and the dresser never comes to it. The pictures of a variant come
from `grn_texture/monster/`.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes these names, to
`body_textures.odl`.

```sh
dltool import <game-dir> <out-dir>                  # writes <out-dir>/body_textures.odl among others
dltool bodytextures <out-dir>/body_textures.odl     # the sets of armour and the variants
```

The importer (`extract_body_textures`) works without fixed addresses:

1. It takes the routine that dresses a creature from the import of the
   [attachment table](attachment-table.md#getting-the-table).
2. Among the routines that the dresser calls it looks for those that take 20 bytes off
   the stack. It runs each in the importer's x86 interpreter with a body past the table,
   skin 0, every kind and every part. The one that writes a name, a folder and a name
   each time is the routine. One and no more has to fit. The importer then runs it for
   every body and keeps each set of 90 swaps once.
3. The dresser has to name the text `grn_texture/monster/`. The table of the variants is
   the table of pointers that the dresser picks from with a register and whose first
   pointer leads to a name. It ends at the smallest address that the dresser compares
   something with and that lies a whole number of blocks past its start.

A name is a file's name without folders, and a folder has to stay inside the game's. An
executable that names anything else is refused.

`odl::data::BodyTextureTable` reads the imported file.

### The imported file

`body_textures.odl` is little-endian: a 24-byte header, then the two parts. A text is a
u8 length and that many characters.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLX` |
| 0x04 | u32 | Format version, 1. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |

| Part | Layout |
|---|---|
| Sets of armour | u32 count, then for each set 18 kinds of 5 parts, each three texts: texture, folder, picture |
| Set of a body past the table | u16 |
| Set of each body | u32 count, then a u16 for each body in order of its number |
| Folder of the variants | A text |
| Variants | u32 count, then for each body an i32 number and 8 slots, each a text for the texture and 8 texts for the pictures |

A file holds at most 256 sets and 1,024 bodies. A name has 62 characters at the most.

Imported files are original data and stay out of the repository.

## Not decoded

- The skins: what the routine names for a member of the party, by the skin the player
  picked.
- The eyes of a body with variants. The dresser takes the variant of the face, and with
  it that of the eyes, from two numbers of the
  [monster's record](data-tables.md#d6monsdat), and leaves the slot of the eyes out when
  it goes through the table. No record of body 25 has those numbers set, and what shows
  the eyes was not read.
