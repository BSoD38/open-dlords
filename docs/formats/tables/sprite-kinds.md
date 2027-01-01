# Sprite kinds

A sprite is a billboard: a textured quad that the game draws facing the camera. The grass, scrub and flowers of the
overworld are sprites, and so are the leaves of its trees and bushes. The kind of a sprite says what it shows and how
large it is. The kind is an index into a table. This table is not in a data file: each executable holds it as
initialised data.

| | Collector's Edition (1.5C) | Steam |
|---|---|---|
| Table | `0064cf38` | `00784fe0` |
| Kinds | 30 | 43 |
| Builds the path of a kind's texture and loads it | `0050e4f0` | `00531d80` |
| Makes a sprite | `005112f0` | `00532f80` |
| Draws the sprites of a group | `0052ac20` | `0054f8e0` |
| Sprites a group holds | 49 | 100 |

The Steam table is the Collector's Edition table with 13 kinds added: snow-covered variants of the ground cover (30 to
35) and of the trees (36 to 42).

## The table in the executable

A kind is a record of 96 bytes, and kind 0 comes first. The last kind is followed by a record with an empty name.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[80] | Name of a file in `sprites/`, upper case, zero-padded: an `.AL8` [texture](../al-texture.md) or a `.BMP` |
| 0x50 | u16 | 1, or 2 on kinds 3 and 4. No routine that reads this number has been found |
| 0x52 | 6 bytes | `FF FF FF 00 FF FF` in every record. No routine that reads these bytes has been found either |
| 0x58 | f32 | Size |
| 0x5C | f32 | Sway, 0.35 to 1 |

## What the game does with a kind

The game loads `sprites/<name>` the first time it needs a kind, and keeps the texture. It draws two things with sprites:
ground cover and leaves.

### Ground cover

Ground cover is the grass, scrub and flowers of the overworld, and their swamp variants. Each sprite record of
[`TERRDATA.OBJ`](../terrain.md#scenery-terrdataobj), the scenery of the overworld, names a kind. The scenery uses the
kinds 6, 8 to 14 and 24 to 28. The routines in the table above make and draw these sprites. Only the loader of the
scenery has them made.

- **Size.** A sprite is `size × scale` world units wide, where the scale comes from the record of the single sprite. The
  height is the width times the texture's height divided by the texture's width. The game does that division in
  integers, so a texture wider than it is tall would give a height of 0. No texture is like that.
  - The textures of the kinds 9 and 10 are twice as high as wide.
  - The texture of kind 26, a flower of the swamp, is 128 by 251 pixels. That is five rows short of twice as high as
    wide, so the game makes the sprite as high as it is wide, and the texture is squeezed.
- **Placement on the ground.** If a sprite is placed at height 0, or anywhere inside a level, the game puts it at the
  height of the ground and raises it by half its own height. The sprite stays vertical.
- **Groups.** The game keeps the sprites in groups, one for each square of 4,096 units, in the order of the file. A
  group holds 49 sprites, in Steam 100, and the game refuses one more with an error. No square of the overworld has that
  many: the most is 43, and in Steam 65. Every second sprite of a group is drawn with its texture mirrored.
- **Sway.** While the game draws, it moves the top edge of each sprite to and fro in a wind. The edge moves sideways to
  the camera, and half as far again along the camera's view direction. The distance is the kind's sway times the wind's
  amplitude. The amplitude is 256 units in the Collector's Edition and 128 in Steam, an eighth more or less with the
  gust. Flowers sway least, and grass sways less than scrub.

[The ground cover](../../systems/terrain-drawing.md#the-ground-cover) describes how the game draws these sprites.

### Leaves

A tree or a bush is a model whose leaves are sprites. The [model table](model-table.md) names the sprite kind of the
leaves:

- 15 to 21 and 23 for the trees and bushes;
- 29 for the potted tree;
- in Steam, 36 to 42 for trees and bushes with snow on them.

One model has two kinds of leaves, 21 and 22, which are the same texture at two sizes.

The game draws a leaf at each bone of the model that is named for a leaf. The leaf is a billboard quad that faces the
camera fully. It is `size` world units on a side for a model at its own scale, and a wind rolls it to and fro. The
kind's sway is not used. [model-table.md](model-table.md#leaves) has the rules.

### Unused kinds

Nothing has been found that uses these kinds:

- 0 to 5, whose textures are `.BMP` files and whose sizes are 3 to 5.5, not hundreds of world units;
- 30 to 35, the snow-covered ground cover of Steam.

No code names one of these kinds by a constant, the scenery does not use them, and no model has them as leaves.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes the sprite kinds, to
`sprites.odl`.

```sh
dltool import <game-dir> <out-dir>      # writes <out-dir>/sprites.odl among others
dltool sprites <out-dir>/sprites.odl    # every kind with its file, size and sway
```

The importer (`extract_sprite_kinds`) finds the table without fixed addresses:

1. It looks for the string `sprites/%s` and for the instructions that push the address of this string.
2. It runs a routine that starts shortly before such a push in the importer's x86 interpreter, with the kind in ECX, for
   the kinds 0, 1 and 2. The first call the routine makes has to be the one that formats the path. The importer notes
   the name that the routine passes to that call, and stops the run.
3. The three names have to lie 96 bytes apart. The first name is the start of the table.
4. The code has to name the addresses of the size and the sway of record 0, because that is how the game reads these two
   numbers of any kind. Otherwise the layout is not the one above and the import fails.
5. The importer reads the records up to the first one without a name. Each record has to hold a file name padded with
   zeros, a size above 0 and a sway of 0 or more.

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

- What the u16 at 0x50 of a record is.
- Whether anything was meant to use the kinds 0 to 5 and the Steam kinds 30 to 35.
