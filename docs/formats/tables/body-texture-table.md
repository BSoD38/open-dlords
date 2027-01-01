# The body-texture table

When a creature wears a jerkin, no jerkin mesh is attached to it. The jerkin is a texture swap: the game draws the
torso of the body with another texture. No data file says which texture replaces which. This is in the game's code and
in two tables of names in the executable.

| | Collector's Edition (1.5C) | Steam |
|---|---|---|
| Dresses a creature | `0047e580` | `004994a0` |
| Dresses a player character | `004825a0` | `00498fb0` |
| Dresses the figure of the screen on which a character is made | `004e2a00` | `004fca30` |
| Names the texture of a kind of armour | `0047efe0` | `00495a10` |
| Names the textures of a player's head | `00481390` | `00497db0` |
| Table of the variants of a body type | `00617874` | `0075a058` |
| Kinds of armour | 18 | 18 |
| Sets of armour textures | 9 | 9 |
| Body types in the table of variants | 2 | 2 |
| Body types with the textures of a player | 13 | 13 |

Both versions name the same textures for every body type.
[monsters-and-items.md](../../systems/monsters-and-items.md#texture-swaps-on-a-body) describes how the game uses them,
and for a player character [the section on its
looks](../../systems/monsters-and-items.md#the-looks-of-a-player-character) does.

## How a texture swap works

The game describes a swap by three strings:

- the start of the name of the texture to replace;
- a folder;
- the name of the substitute texture.

The substitute is the file `<folder><name>.bmp` in the game's folder, an uncompressed 24-bit BMP. It replaces every
texture of the body whose name starts with the first string, regardless of letter case
([model-drawing.md](../../systems/model-drawing.md#texture-swaps)).

The folders are `grn_texture/monster/` and one for each people of the player, such as `grn_texture/pchm/`.

## Armour textures

An item of armour or a belt names a kind of armour, from 1 to 18, in the field `body_variant` of its
[record](item-table.md#record-layout-in-the-executable). One routine gives the swap for a kind of armour and a part of
the body. It takes:

- the body type, an entry of the [body table](body-table.md);
- a skin, which is 0 for a creature that is not of the player;
- the kind of armour;
- the part: 0 the torso, 1 the legs, 2 the hands, 3 the feet, 4 the waist;
- where to write the three strings.

The routine holds a table of 19 rows of five names, written for one body type of the player.

- The first row has the names of that body type's own textures, such as `PCHM_DEFAULT_TORSO`.
- Each other row has the substitutes of one kind of armour.

For another body type of the player, the routine changes letters of these names and picks another folder, so each people
of the player has textures of its own. A body type that is not one of the player's gets the names as the table has them.

For the creatures, the importer keeps what the routine gives for skin 0. For the 162 body types that is 9 sets: one set
that 150 body types share, and eight sets for the twelve other body types. Four of those eight sets are used by two body
types each.

The game ships no file for some of the names:

- Kinds 9, 11, 12 and 16 have a torso and no other part, and no item puts them on another part.
- Two names that an item does call for are missing: the gloves of kind 2 for the urgoth, the dwarf, the wylvan, the
  zaur and the thrall, and the torso of kind 12 for every body type but the two of the women.

No player character ever needs either of the two. The dresser, the routine that dresses a creature, loads the file
without a test, and a file that does not open ends the game: the loader reports the error to the routine that writes it
to `debug.log` and leaves the program (loader 1.5C `004024e0`, Steam `004045f0`; error routine 1.5C `00551440`).

- The gloves of kind 2 are the gloves of item 163 alone. This item has no model and no icons in either version, and no
  shop, treasure or monster's gear has it.
- The torso of kind 12 is the torso of items 407 and 703, which only a woman can wear.

The engine keeps the texture that the part had. Nothing reaches this case.

## The textures of a player character

The player picks one of three skins and one of four colours of hair for the character
([monsters-and-items.md](../../systems/monsters-and-items.md#the-looks-of-a-player-character)). Two routines name
textures by this choice: the routine above goes by the skin, and a second routine names the textures of the head.

**The parts of the body.** For a player character, the routine above is also asked for kind 0, which is a part that
wears nothing.

- For skin 0 it then names the body's own texture, so `PCHM_DEFAULT_TORSO` is replaced by
  `grn_texture/pchm/PCHM_DEFAULT_TORSO.bmp`.
- For another skin it puts the name of the skin in the place of `DEFAULT`: `PCHM_BLACK_TORSO`.

The textures of the torso, the legs, the hands and the feet depend on the skin for every body type. The texture of the
waist depends on the skin only for the women and for the zaur.

| Body types | Skin 0 | Skin 1 | Skin 2 |
|---|---|---|---|
| 30, 32 humans; 49 dwarf | `DEFAULT` | `BLACK` | `ASIAN` |
| 65, 66 elves | `DEFAULT` | `FATHIEN` | `ASIAN` |
| 33, 80 urgoth | `DEFAULT` | `DARK` | `GREY` |
| 64, 81 wylvan | `DEFAULT` | `DARK` | `ORANGE` |
| 76, 82 zaur | `DEFAULT` | `BROWN` | `GREY` |
| 75, 78 thrall | `DEFAULT` | `BROWN` | `GREEN` |

A kind of armour that leaves skin bare has a texture for each skin, such as `PCHM_BLACK_CHAINA_TORSO`. These are the
torso of up to six kinds and the gloves of kinds 3 and 6, and for the zaur also the legs of fourteen kinds. Every other
kind and part is named as for skin 0.

**The head.** The second routine takes a body type, a skin and a colour of hair. It has the game replace up to four
textures:

| Texture | Substitute | Body types |
|---|---|---|
| `<body>_DEFAULT_FACE` | `<body>_<skin>_FACE` | All |
| `<body>_DEFAULT_EYES_O` | `<body>_<skin>_EYES_O` | Humans, elves, urgoth |
| `<body>_DEFAULT_HEAD` | `<body>_<skin>_HEADHAIR<colour>`, with `BLACK`, `BLONDE`, `BROWN` or `RED` | Humans, elves, dwarf |
| `<body>_DEFAULT_HEAD` | `<body>_<skin>_HEAD` | Wylvan, zaur, thrall |
| `<body>_DEFAULT_TAIL` | `<body>_<skin>_TAIL` | Wylvan, zaur |
| `MASK_PCUM_DEFAULT_BEARDTEETHA` | `PCUM_<skin>_BEARDTEETH` | Urgoth |
| `MASK_WYLVANMANEB` | `PCWM_<skin>_WYLVANMANE` | Wylvan |

`<body>` is the four letters of the body type, such as `PCHM`, and the substitutes are in the folder of the body type.
The colour of the hair is therefore a texture of the scalp, and only three peoples have such textures. The hair itself
is an item ([attachment-table.md](attachment-table.md#player-character-hair)).

Thirteen body types have these textures:

- the nine that the player picks from;
- body types 78, 80, 81 and 82, which monsters have and which the routines name as the thrall, the urgoth, the wylvan
  and the zaur.

Body type 78 is a thrall guard with a model of its own. Of the textures named for this body type, the model has only
those of the boots and the belt, so nothing else of it would change.

Apart from the names without a file mentioned above, every substitute is a file that the game ships. It has the
dimensions of the one texture of the body type's model that it replaces.

## The variants of a body type

The second table is for body types that are not dressed in the way the player is. It has a block of 288 bytes for each
body type from body type 24 on. A block is eight slots of nine pointers: the name of a texture and the names of eight
substitutes. A pointer to an empty string means there is no name.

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

Variant 1 is the first substitute of a slot. The table holds two body types, 24 and 25, but the routine that dresses a
creature reads it only for body type 25.

- In both versions, the block of body type 25 has a single substitute: variant 1 of its head.
- The block of body type 24 names substitutes in seven of its slots, but the dresser never reads them.

The substitutes of a variant come from `grn_texture/monster/`.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes these names, to
`body_textures.odl`.

```sh
dltool import <game-dir> <out-dir>                  # writes <out-dir>/body_textures.odl among others
dltool bodytextures <out-dir>/body_textures.odl     # the sets of armour, the variants and a player's textures
```

The importer (`extract_body_textures`) works without fixed addresses:

1. It takes the routine that dresses a creature from the import of the
   [attachment table](attachment-table.md#getting-the-table).
2. Among the routines that the dresser calls, it looks for those that take 20 bytes off the stack. It runs each of them
   in the importer's x86 interpreter with a body type past the table, skin 0, every kind and every part. The routine it
   wants is the one that writes a name, a folder and a name each time. Exactly one routine has to fit. The importer then
   runs it for every body type and keeps each set of 90 swaps once.
3. The dresser has to name the string `grn_texture/monster/`. The table of the variants is the table of pointers that
   the dresser picks from with a register and whose first pointer leads to a name. It ends at the smallest address that
   the dresser compares something with and that lies a whole number of blocks past the start of the table.
4. The routine of step 2 has other callers: the routine that dresses a player character and the routine that dresses the
   figure of the screen on which a character is made. The routine of the head is one that both of these call and that
   takes 12 bytes off the stack.
   - The importer runs each such routine with every routine it calls replaced.
   - The call that is handed the format `%s%s.bmp` gives the folder and the substitute. The next call that takes one
     argument on the stack gives the name of the texture.
   - The game names a head again only if the skin or the colour has changed since it last named one, so the importer
     asks for another look first.
   - Exactly one routine has to name something for some body type.
5. A body type for which the routine of the head names something is a body type of a player. For each of these, the
   importer keeps the head of every skin and colour. It also keeps what the routine of step 2 gives for every skin,
   every kind from 0 on and every part.

A name is a file's name without folders, and a folder has to stay inside the game's folder. The importer refuses an
executable that names anything else.

`odl::data::BodyTextureTable` reads the imported file.

### The imported file

`body_textures.odl` is little-endian: a 24-byte header, then the two parts. A string is
a u8 length and that many characters.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLX` |
| 0x04 | u32 | Format version, 2. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |

| Part | Layout |
|---|---|
| Sets of armour | u32 count, then for each set 18 kinds of 5 parts, each three strings: texture, folder, substitute |
| Set of a body type past the table | u16 |
| Set of each body type | u32 count, then a u16 for each body type in order of its number |
| Folder of the variants | A string |
| Variants | u32 count, then for each body type an i32 number and 8 slots, each a string for the texture and 8 strings for the substitutes |
| Players | u32 count, then for each body type an i32 number and its three skins. A skin is 19 kinds of 5 parts, from kind 0 on, each three strings as above, and then four heads, one for each colour of hair: a u32 count and that many swaps of three strings, in the order in which the game replaces them |

A file holds at most 256 sets and 1,024 body types, and a head at most 16 swaps. A name has
62 characters at the most.

Imported files are original data and stay out of the repository.

## Open points

- How the eyes of a body type with variants are shown. The dresser takes the variant of the face, and with it the
  variant of the eyes, from two numbers of the [monster's record](data-tables.md#monsters-d6monsdat). It leaves the slot of the
  eyes out when it goes through the table. No record of body type 25 has those two numbers set, and it is not known what
  shows the eyes.
