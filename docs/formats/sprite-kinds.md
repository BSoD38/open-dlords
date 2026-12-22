# Sprite kinds

A sprite is a picture that the game draws upright and turned to the camera. The grass,
scrub and flowers of the overworld are sprites, and so are trees in one of their forms. What
a sprite shows and how large it is depends on its kind, a number into a table that is not
in a data file: each executable holds it as initialised data.

| | Collector's Edition (1.5C) | Steam Edition |
|---|---|---|
| Table | `0064cf38` | `00784fe0` |
| Kinds | 30 | 43 |
| Builds the path of a kind's picture and loads it | `0050e4f0` | `00531d80` |
| Makes a sprite | `005112f0` | `00532f80` |
| Draws the sprites of a group | `0052ac20` | `0054f8e0` |

The Steam table is the Collector's Edition one with 13 kinds added: snow-covered variants
of the ground cover (30 to 35) and of the trees (36 to 42).

## The table in the executable

Records of 96 bytes, kind 0 first. A record whose name is empty follows the last kind.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[80] | Name of a file in `sprites/`, upper case, zero-padded: an `.AL8` [texture](al-texture.md) or a `.BMP` |
| 0x50 | u16 | 1, or 2 on kinds 3 and 4. No routine that reads it has been found |
| 0x52 | 6 bytes | `FF FF FF 00 FF FF` in every record. Not read either |
| 0x58 | f32 | Size |
| 0x5C | f32 | Sway, 0.35 to 1 |

## What the game does with a kind

- **Picture.** The game loads `sprites/<name>` the first time a kind is needed and keeps it.
- **Size.** A sprite is `size × scale` world units wide, the scale being that of the single
  sprite, as in a record of [`TERRDATA.OBJ`](terrain.md#scenery-terrdataobj). Its height is
  the width times the picture's height over its width. The game divides the two as whole
  numbers, so a picture that is wider than tall would give a height of 0; none is.
- **Standing on the ground.** A sprite placed at height 0 is put at the height of the
  ground and raised by half its own height.
- **Sway.** While it draws, the game moves the top edge of each sprite: along X by
  `24 × sway × sin(a)` world units and along Z by `36 × sway × sin(a + 270°)`. The angle
  `a` follows the sprite's Z and a clock. Flowers sway least, grass less than scrub and
  trees.
- Every second sprite of a group is drawn mirrored.

## Who uses which kind

- The scenery of the overworld names a kind in each sprite record. It uses the kinds 6, 8
  to 14 and 24 to 28: grass, scrub and flowers, and their swamp variants.
- A table of models inside the executable (1.5C `0063b700`, Steam `00773358`, records of
  100 bytes) names a kind for some models at offset 0x62: the kinds 15 to 21 and 23 for the
  tree and bush models and 29 for model 548. The routine that loads a model (1.5C
  `0050e610`, Steam `00531ec0`) loads that kind with it, and for model 18 the next kind as
  well. That brings in kind 22, the picture of kind 21 at another size. In the Steam release
  models between 1 and 14 name the snow-covered trees, 36 to 42.
- Nothing has been found that uses the kinds 0 to 5, whose pictures are `.BMP` files and
  whose sizes are 3 to 5.5 instead of hundreds of world units, or the Steam kinds 30 to 35.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes the sprite kinds, to
`sprites.odl`.

```sh
dltool import <game-dir> <out-dir>      # writes <out-dir>/items.odl, segments.odl and sprites.odl
dltool sprites <out-dir>/sprites.odl    # every kind with its file, size and sway
```

The importer (`extract_sprite_kinds`) finds the table without fixed addresses:

1. It looks for the text `sprites/%s` and for the instructions that push its address.
2. A routine that starts shortly before such a push is run in the importer's x86
   interpreter with the kind in ECX, for the kinds 0, 1 and 2. The first call the routine
   makes has to be the one that formats the path; the importer notes the name it hands over
   and stops the run.
3. The three names have to lie 96 bytes apart. The first is the table.
4. The code has to name the addresses of the size and the sway of record 0, which is how
   the game reads the two numbers of any kind. Otherwise the layout is not the one above
   and the import fails.
5. The records are read up to the first one without a name. Each has to hold a file name
   padded with zeros, a size above 0 and a sway of 0 or more.

`odl::data::SpriteKindTable` reads the imported file.

### The imported file

`sprites.odl` is little-endian: a 28-byte header, then the kinds in order of their number.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLK` |
| 0x04 | u32 | Format version, 1. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |
| 0x18 | u32 | Number of kinds |

A kind:

| Type | Meaning |
|---|---|
| u8 | Length of the file name |
| chars | File name as the executable spells it: letters, digits and `_`, one dot. The game's files differ from it in letter case |
| f32 | Size |
| f32 | Sway |

Imported files are original data and stay out of the repository.

## Open points

- The u16 at 0x50 of a record.
- When the game draws the sprite that a model names: in place of the model from afar, or
  with it.
- The users of the kinds 0 to 5 and of the Steam kinds 30 to 35.
- The table of models itself.
