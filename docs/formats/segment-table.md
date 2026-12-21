# Segment table

A *segment* is what the game loads at one time: a piece of the overworld, or a group of
levels that stand side by side in one world. Which levels belong to a segment, and where each
one stands, is not in any data file. The segment loader of each executable holds it as code:
one case per segment number that calls the level reader with a name and ten numbers.

| | Collector's Edition (1.5C) | Steam Edition |
|---|---|---|
| Segment loader | `0043a630` | `0044e0b0` |
| Current segment number | `006a33cc` | `007dab34` |
| Level reader | `0052df90` | `0055fe90` |
| Object reader | `005100c0` | `005352a0` |
| Levels loaded, over all segments | 54 | 54 |

Both loaders give the same levels the same places in every segment. They differ only in the
[other settings](#other-settings-of-a-segment) of a segment.

## What the loader does

1. Logs `LOAD SEGMENT: %d START` and clears the lists of the previous segment.
2. Segments 0 to 3 are the overworld: the loader builds terrain and reads no level.
3. Segments 4 to 50 go through a switch. A case sets a few globals, fills level 0 with a
   placeholder named `BSPNULL.$$$` (1.5C `0052df30`) and calls the level reader once per
   level. A segment number without a case reads no level.
4. The scene tables of the segment are read (see [scene-tables.md](scene-tables.md)).
5. If no saved objects exist for the segment (1.5C `00515fd0` answers −1), a second switch
   calls the object reader once per level, with the name of an object file and the number
   of the level it belongs to.

The level reader appends the level to three lists, which is where the level numbers of the
scene tables come from: the first level read is level 1. The list of names has 16 entries,
so a segment holds at most 15 levels.

| List | 1.5C | Entry |
|---|---|---|
| Names | `009399c0` | 32 bytes |
| Loaded levels | `00939bc0` | pointer |
| Footprints | `0093dc40` | four i32: min x, min z, max x, max z |
| Count | `0077c770` | |

## Arguments of the level reader

The name is in EDX and the numbers are on the stack. Places count *cells* of 1024 world
units.

| Argument | Meaning |
|---|---|
| 1, 2 | x and z of the cell where the level's origin stands |
| 3, 4 | Width and depth of the level's footprint |
| 5, 6, 7 | Subtracted from x, the height and z of the origin. Always 0 |
| 8, 9 | x and z of the footprint's lowest corner, counted from the origin |
| 10 | Non-zero registers the level in the container passed in ECX and leaves out the last step of loading. Always 0 |

The origin of the level in the world is `(x × 1024, 0, z × 1024)`. Everything in the level's
files is measured from it: see [level.md](level.md#units-and-axes).

The footprint is the rectangle from `(x + min x, z + min z)` to that corner plus width and
depth. The game finds the level at a position with it (1.5C `00417510`): it takes the first
level, in loading order, whose footprint holds the cell of the position, the low sides
included and the high sides not. A second routine (1.5C `00416920`) turns the four sides of
a level's footprint into planes; what it is for is not known.

The level reader also stores a second box in the level itself, from `x − 2` to
`x + width + 2` and the same in z, which does not take the corner into account. No reader of
it is known.

The geometry of every level lies inside its footprint, which is a little larger, except
`NAGA_CHAMBER_FINAL26`, which reaches up to 12 cells past it.

## The segments

Levels are in loading order, so the first is level 1. A level's objects come from the `.bol`
file of the same name unless another is given.

| Segment | Levels |
|---|---|
| 0 to 3 | Overworld |
| 4 | `DOJO02` |
| 5 | `INN21` |
| 6 | `TOWER22` |
| 7 | `TEMPLE05` |
| 8 | `WEAPON05` |
| 9 | `GUILDDUNGEON30` |
| 10 | `APOTHECARY07` |
| 11 | `VARTUGGFORTRESS17` |
| 12 | `GALDRYNSCHAMBER18` |
| 14 | `INTERIOR_MANOR66` with objects `INTERIOR_MANOREND` |
| 15 | `DLTOWNMANORA30` with objects `DLTOWNMANORA30INV` |
| 16 | `INTERIOR_MANOR66` with objects `INTERIOR_MANORINV` |
| 34 | `CAMTESTA01` |
| 35 | `DUNGC180AT512` |
| 36 | `DLTOWNMANORA30`, `INTERIOR_JAIL04` |
| 37 | `DLTOWNMANORB08` |
| 38 | `CRYPT32` |
| 40 | `INTERIOR_INN23`, `DLTOWNMAIN72`, `INTERIOR_WEAPONSHOP11`, `INTERIOR_HOUSEA02`, `INTERIOR_DOJO06`, `INTERIOR_MAGE16`, `INTERIOR_AGUSTUS08` |
| 41 | `DLTOWNCHURCH32`, `INTERIOR_TEMPLE12`, `INTERIOR_APOTHECARY04` |
| 42 | `INTERIOR_MANOR66` |
| 43 | `DLTOWNTHIEF11`, `INTERIOR_CURIO10`, `MANSION20` |
| 44 | `DLTOWNSEWER129` |
| 45 | `DLSHADOWRUINSB97`, then `SHADOWREALMV0` twelve times with objects `SHADOWREALMV0_1` to `SHADOWREALMV0_12` |
| 46 | `MAZEA17`, `SWAMPINTERIOR_SOUTH_ONLY14` |
| 47 | `MOORS79`, `NAGA_CHAMBER_FINAL26` |
| 48 | `TOMB20` |
| 49 | `OLDKEEP79` |
| 50 | `DUNGC193`, `KHADSCHAMBER34` |

Things the table shows:

- One level can serve several segments with different objects: `INTERIOR_MANOR66` is the
  level of segments 14, 16 and 42, and `DLTOWNMANORA30` of segments 15 and 36.
- Segment 45 places the same level twelve times, 200 cells apart, each with its own objects.
- The levels of a segment stand apart: no two footprints overlap, and the closest pair
  leaves 23 cells between them.
- Segment 39 has a case that stops the game with `SCENE #39 DOES NOT EXIST`. Segments 13,
  17 to 33 and 51 to 63 have no case. The scene tables of segments 32 and 39 are still
  shipped and name levels that are never loaded.
- `CAMTESTA01` is a test level. The Collector's Edition loads it in segment 34 without
  shipping its files; the Steam release ships them.
- Level files that no segment loads: `interior_houseb03` in both releases, `bsp_blank` in
  the Steam release, and the object files `shadowrealmv0.bol` and `shadowrealmv0_0.bol`.

Every object id in the scene tables of the segments with levels names a record of the
object file that this table gives for its level: 721 ids in the Collector's Edition and 723
in the Steam release, props for switches and traps and monsters for the rest.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes the segment table, to
`segments.odl`.

```sh
dltool import <game-dir> <out-dir>        # writes <out-dir>/items.odl and segments.odl
dltool segments <out-dir>/segments.odl    # every level with its objects, place and footprint
```

The importer does not look for the table in the loader's code. It runs the loader:

1. It finds the loader as the routine that pushes the text `LOAD SEGMENT: %d START`, and the
   segment number as the last global that routine loads before pushing it.
2. For each segment number from 0 to 63 it writes the number into that global and runs the
   loader in the importer's x86 interpreter with every call replaced: the routine that was
   called does not run, the interpreter takes its arguments off the stack as that routine
   would have, and answers −1. To the loader that answer is a container that was allocated
   and a segment without saved objects.
3. A call to the routine that pushes `%s.bsp` is a level being read, and one to the routine
   that pushes `%s.BOL` an object file. The importer notes their arguments.

How many argument bytes a replaced routine takes off the stack is the operand of its first
`RET`, found by reading its instructions from the entry. The importer refuses a loader whose
levels use arguments 5 to 7 or 10, which no shipped segment does and whose reading above is
therefore untested, and a level without exactly one object file.

| Library | Role |
|---|---|
| `libs/importer` (`odl::importer`) | `extract_segment_table`, over `X86Machine` and `x86_read_routine` |
| `libs/data` (`odl::data`) | Reads the imported file: `SegmentTable`, `Segment`, `SegmentLevel` |

### The imported file

`segments.odl` is little-endian: a 28-byte header, then 64 segments in order of their
number.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLS` |
| 0x04 | u32 | Format version, 1. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |
| 0x18 | u32 | Segment count, 64 |

A segment is a u8 level count, at most 15, followed by its levels:

| Type | Meaning |
|---|---|
| u8, chars | Length and text of the level name: letters, digits and `_`, 1 to 31 of them |
| u8, chars | The same for the name of the object file |
| i32 × 2 | x and z of the origin, in cells |
| i32 × 2 | x and z of the footprint's lowest corner, counted from the origin |
| i32 × 2 | Width and depth of the footprint, above 0 |

Names are spelled as in the executable, in capitals; the files on disk are not. The file is
original data: it belongs in the user's data folder and never in the repository.

## Other settings of a segment

Each case of the loader also sets values that are not imported yet, because what they do
is not decoded. Unlike the levels, some differ between the releases.

| Routine (1.5C) | What is passed | Seen in 1.5C |
|---|---|---|
| `00438fb0` | Index of a texture in `waterart`: `skywrapE.bmp`, `sewerceilingB01.bmp`, `poolwater00.bmp`, `lavawater00.bmp` | 0 on the overworld; 1 in segments 35, 38 and 44 to 49; 2 in segments 9, 15, 36, 37, 39, 40, 41 and 43; 3 in segment 50; not called for the others |
| `0043a600` | A distance | 71680 on the overworld; 49152 in segments 9, 15, 36, 37, 40, 41 and 43; 53248 in segments 44 and 45; 65536 in the others |
| `00439050` | A mode, 255 and five numbers | Mode 0 with one set of numbers on the overworld, mode 1 with another in segments 15, 36, 37, 39, 40, 41, 43 and 46, mode 2 with a third in the others |
| `0040cbf0` | One number | 1.6 everywhere |
| `00439160` | Nothing; it works from the mode in `006a353c` | |

Segments 15, 36, 37, 39, 40, 41, 43 and 46 also set bit 0 of `006a350c`, which brings one
more call, to `0051b650`.

The Steam loader makes the matching calls with other numbers in places: 1.3 instead of 1.6,
and 106496 instead of 71680 for the distance on the overworld.

## Open points

- The other settings of a segment, above.
- How the overworld segments 0 to 3 are built, and the objects placed on the terrain.
- What sets the segment number when the party goes from one segment to another, and where
  the party arrives.
- The second box of a level and arguments 5 to 7 and 10 of the level reader, which no
  shipped segment uses.
