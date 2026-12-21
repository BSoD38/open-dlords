# Segment table

A *segment* is what the game loads at one time: a piece of the overworld, or a group of
levels that stand side by side in one world. Which levels belong to a segment, where each
one stands, how far the view reaches, how the fog lies and where the party arrives is not
in any data file. The segment loader of each executable holds it as code: one case per
segment number that calls the level reader with a name and ten numbers, and other routines
with the settings. A routine it calls holds the arrivals the same way.

| | Collector's Edition (1.5C) | Steam Edition |
|---|---|---|
| Segment loader | `0043a630` | `0044e0b0` |
| Current segment number | `006a33cc` | `007dab34` |
| Level reader | `0052df90` | `0055fe90` |
| Object reader | `005100c0` | `005352a0` |
| Water texture | `00438fb0` | `00445490` |
| View distance | `0043a600` | `00447220` |
| Fog | `00439050` | `0044df00` |
| Arrival | `004400f0` | `00448660` |
| Entry number | `006a33d0` | `007dab38` |
| Levels loaded, over all segments | 54 | 54 |

Both loaders give the same levels the same places in every segment. They differ in the
[settings](#settings-of-a-segment) of a segment and in two of the
[arrivals](#where-the-party-arrives).

## What the loader does

1. Logs `LOAD SEGMENT: %d START` and clears the lists of the previous segment.
2. Segments 0 to 3 are the overworld: the loader logs `LOAD SEGMENT: %d TERRAIN BEGIN`,
   sets the settings, calls the arrival routine, builds terrain around the place that
   routine gave and reads no level.
3. Segments 4 to 50 go through a switch. A case sets the settings and a few globals, fills
   level 0 with a placeholder named `BSPNULL.$$$` (1.5C `0052df30`) and calls the level
   reader once per level. A segment number without a case sets nothing and reads no level.
   The arrival routine is called after the switch, whatever the segment number.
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
- Segment 39 has a case that sets the settings and then stops the game with
  `SCENE #39 DOES NOT EXIST`. Segments 13, 17 to 33 and 51 to 63 have no case. The scene
  tables of segments 32 and 39 are still shipped and name levels that are never loaded.
- `CAMTESTA01` is a test level. The Collector's Edition loads it in segment 34 without
  shipping its files; the Steam release ships them.
- Level files that no segment loads: `interior_houseb03` in both releases, `bsp_blank` in
  the Steam release, and the object files `shadowrealmv0.bol` and `shadowrealmv0_0.bol`.

Every object id in the scene tables of the segments with levels names a record of the
object file that this table gives for its level: 721 ids in the Collector's Edition and 723
in the Steam release, props for switches and traps and monsters for the rest.

## Settings of a segment

Before the levels, a case of the loader calls three routines whose arguments are imported.
Distances are in world units.

| Setting | Passed | Meaning |
|---|---|---|
| Water texture | A number in ECX | Which file of the `waterart` folder covers the water: the routine picks the name from a table of four (1.5C `00604a38`). A segment that does not call it keeps the texture of the segment before |
| View distance | One number | Where the far side of the view lies (1.5C `00612824`, the far plane built by `00460b90`) |
| Fog | A colour rule in ECX, an opacity in EDX, five numbers | See below |

The five numbers of the fog are two ranges and a number that is 1 in every call. The
opacity is 255 in every call.

- Numbers 1 and 2 are the start and the end of the fog on what the game transforms itself.
  For each vertex, `00551c30` (1.5C) turns the reciprocal of the depth into a factor that
  is 1 up to the start and falls to 0 at the end, and five drawing routines put it in the
  alpha of the vertex's specular colour, which Direct3D takes as the fog of the vertex. Two
  of the five are called by the routines that work with the size of a lightmap sample
  (`0040ab30`, `004054f0`), so the faces of the levels are among what they draw. The
  routine works on both numbers divided by 16. In what unit the depth is has not been
  checked.
- The Collector's Edition does not use the end as given outside the terrain: `00439460`
  takes `end × view distance ÷ 71680`. The Steam release uses the end as given (`00445cc0`).
- Numbers 3 and 4 become Direct3D's fog start and fog end (render states 36 and 37), for
  what Direct3D transforms.
- 255 less the opacity is added to the factor of every vertex (1.5C `00699ab4`).

### The settings in each release

Segments 0 to 3 are the terrain. Segment 39 has settings and no levels.

| Segments | View distance | Colour rule | Fog | Direct3D fog |
|---|---|---|---|---|
| **Collector's Edition** | | | | |
| 0 to 3 | 71680 | 0 | 2560 to 6540 | 25600 to 65400 |
| 15, 36, 37, 40, 41, 43 | 49152 | 1 | 1536 to 7192 | 14336 to 50272 |
| 39 | 65536 | 1 | 1536 to 7192 | 14336 to 65584 |
| 46 | 65536 | 1 | 1536 to 7192 | 14336 to 50272 |
| 9 | 49152 | 2 | 4096 to 6552 | 40960 to 82178 |
| 44, 45 | 53248 | 2 | 4096 to 6552 | 40960 to 82178 |
| The others | 65536 | 2 | 4096 to 6552 | 40960 to 82178 |
| **Steam Edition** | | | | |
| 0, 2, 3 | 106496 | 0 | 3072 to 10400 | 30720 to 106496 |
| 1 | 106496 | 7 | 3072 to 10400 | 30720 to 106496 |
| 15, 36, 37, 39, 40, 41, 43, 46 | 65536 | 1 | 1536 to 6400 | 14336 to 65536 |
| 9 | 49152 | 2 | 4096 to 6552 | 40960 to 82178 |
| 44 | 53248 | 2 | 4096 to 6552 | 40960 to 82178 |
| The others | 65536 | 2 | 4096 to 6552 | 40960 to 82178 |

The water texture is the same in both releases:

| Texture | Segments |
|---|---|
| `skywrapE.bmp` | 0 to 3 |
| `poolwater00.bmp` | 9, 15, 36, 37, 39, 40, 41, 43 |
| `sewerceilingB01.bmp` | 35, 38, 44 to 49 |
| `lavawater00.bmp` | 50 |
| Not set | 4 to 8, 10 to 12, 14, 16, 34, 42 |

### The colour of the fog

The colour rule is kept in `006a353c` (1.5C) and `00439160` makes the colour from it
(Steam `004455c0`). The screen is cleared to the same colour where the sky shows.

| Rule | Colour | Set by |
|---|---|---|
| 0, 1 | From the night colour to the day colour with the daylight | The loader: 0 for the terrain, 1 for levels under the sky |
| 2 | Black | The loader, for closed levels |
| 3 | Fixed | The frame routine, see [below](#changes-while-a-segment-runs) |
| 4 | Fixed | The frame routine, see below |
| 5 | As rule 0 with another day colour | The frame routine, in segment 0 while the party is below 393216 in x and 786432 in z (1.5C `00604a4c`), where the sky has other textures too (`0051a880`) |
| 7, 8 | Steam only: a second pair of night and day colours, mixed with the first by a weight that moves with time | The Steam loader passes 7 for segment 1 |

The daylight (1.5C `004390b0`) comes from a table of one number per hour at `00604d00`,
taken between the hour and the next by the minutes: 0 from 21 to 5 o'clock, 0.25, 0.5 and
0.75 at 6, 7 and 8, 1 from 9 to 17, and 0.75, 0.5 and 0.25 at 18, 19 and 20.

The colours of the Collector's Edition are 16-bit red, green and blue from `00604b64`:

| Address | Colour | Use |
|---|---|---|
| `00604b64` | 48, 108, 120 | Day |
| `00604b6a` | 11, 15, 24 | Night |
| `00604b76` | 11, 15, 24 | Rule 3 |
| `00604b7c` | 8, 24, 28 | Rule 4 |
| `00604b82` | 48, 8, 0 | Day of rule 5 |

The loader sets up the sky (1.5C `0051b650`, Steam `0053f120`) for exactly the segments it
gives rule 1, in both releases: 15, 36, 37, 39, 40, 41, 43 and 46. The terrain sets up its
own.

### Changes while a segment runs

The frame routine of the Collector's Edition (`00442b90`) looks up the level the party
stands on and changes the settings of four segments with it. It puts the loader's settings
back when the party leaves. None of this is imported yet.

| Segment | Where | Change |
|---|---|---|
| 45 | Levels 2 and up | View distance 131072, colour rule 3, fog 4096 to 6552, Direct3D fog 40960 to 132770 |
| 46 | Levels 2 and up | No sky |
| 47, 50 | Levels 2 and up | View distance 32768, fog 1024 to 7370, Direct3D fog 12384 to 33179 |
| Any | While `006b01e4` is set | Colour rule 4, fog 0 to 640, Direct3D fog −25600 to 25600 with opacity 170, or −7072 to 7072 with opacity 255 on the terrain |

The camera routine sets `006b01e4` from a height and a flag of the place it looks at
(`0051c39a`). The colour of rule 4 suggests the camera being under water; this has not been
read further.

### Settings that are not imported

The zoom is the same for every segment: 1.6 in the Collector's Edition (`0040cbf0`) and
1.3 in the Steam release (`0040f8b0`). Its part in the projection has not been decoded.

The rest the loader stores straight into globals, with no routine or text to find them by
in another build of the game:

- A flag at `006b0180` (1.5C) and four numbers from `00614628`. `004653f0` works from
  them: unless the flag is 1 it does something at random, after waits that the numbers
  give in milliseconds. These are probably the random encounters; the routine has not been
  read further.
- The size of a lightmap sample at `0060070c`: 64 for every segment with levels, which is
  the constant of [level.md](level.md#lightmaps-lf-and-ls), and 128 for the terrain.
- `006a3510`, set with the sky and for the terrain, without which `00401590` draws
  nothing; what it draws, when it is dark, has not been read. `006a3514`, which has the
  screen cleared to black under the sky.

## Where the party arrives

The arrival routine (1.5C `004400f0`, Steam `00448660`) writes a place in world units and a
heading for the segment that is being loaded:

| | 1.5C | Steam |
|---|---|---|
| x, y, z | `0311d270`, `0311d26c`, `0311d268` | `0347af04`, `03412404`, `03412880` |
| Heading | `0315e7d0` | `0347af00` |

The heading counts 1024 to a full turn, as the
[angles of a level's objects](level.md#units-and-axes) do.

- **Segment 0** goes by the entry number (1.5C `006a33d0`): 44 places with a heading, for
  the numbers 0 to 44 without 5, all at height 0. Any other number leaves the place as it
  was.
- **Segments 1 to 3** have one place each, whatever the entry number.
- **A segment with levels** has three numbers and a heading. The routine adds the numbers
  to the origin of one of the segment's levels (1.5C `0053e460`) and cuts each sum off
  towards zero. The level reader keeps that origin in the level as three floats, at
  `+0x1b52c` in the Collector's Edition: `(x × 1024, 0, z × 1024)` of its arguments. The
  level is the first of the segment, except in segment 40, which counts from its second
  level, `DLTOWNMAIN72`.
- A segment number without a case sets nothing.

`dltool segments` lists the arrivals. The releases agree on all of them but two: entry 0 of
segment 0 is (1084928, 0, 1497600) with heading 768 in the Collector's Edition and
(1090048, 0, 1496576) with heading 640 in the Steam release, and segment 1 arrives at
(33280, 0, 33280) in the Collector's Edition, as segments 2 and 3 do in both, and at
(1966592, 0, 131584) in the Steam release.

Every arrival of a segment with levels lies inside the footprint of the level it is counted
from. It also lies inside the box around the geometry of one of the segment's levels, in
all three directions: in all 28 such segments of the Steam release and in the 27 of the
Collector's Edition whose level files it ships.

The Steam routine also has a case for segment 20, which the loader reads no level for. It
counts from a pointer (`03350ba0`) that no other instruction touches.

### What the game does with it

The routine that changes segment (1.5C `004442f0`) runs the loader and then:

1. If a place came with the change (`006a33e4` set, place at `0315e550`), that place stands
   in for the arrival. The routine that asks for the change takes a segment, a level and a
   place (`0045f830`), and the place counts from the origin of that level (`006a33d8`).
2. Each member of the party is put at the place or near it and turned to the heading
   (`00440d80`).
3. The entry number goes back to 0.

In the Collector's Edition no instruction stores an entry number other than 0, apart from
the two routines that take one from a network message (`004a0d00`, `004a2470`), and the
host sends the number it holds itself (`004b9b00`). The routines that save and load a game
write and read the four bytes of the segment number and leave the entry number out. So
only entry 0 seems to be within reach in that release; what the other 43 were for is not
known. The Steam release has not been checked for this.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes the segment table, to
`segments.odl`.

```sh
dltool import <game-dir> <out-dir>        # writes <out-dir>/items.odl and segments.odl
dltool segments <out-dir>/segments.odl    # the settings, arrivals and levels of every segment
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
4. A call that passes the text `LOAD SEGMENT: %d TERRAIN BEGIN` makes the segment terrain.
5. A call to the routine that pushes `waterart/%s` sets the water texture. The names are in
   the table that this routine picks from with a register, which is the address in its one
   instruction of the form `[register × 4 + address]`.
6. The one routine that takes 20 bytes of arguments sets the fog.
7. The view distance is part of the projection, so the routine that sets it has the zoom
   set again, through one more routine. Of the routines that the loader calls with one
   number, it is the one from which a second of them is two calls away. The size of the
   number does not tell: the Steam loader also passes 1024 to the routine that reads the
   model of the sky.

How many argument bytes a replaced routine takes off the stack is the operand of its first
`RET`, found by reading its instructions from the entry.

The arrivals come from a second pass, which runs the arrival routine itself with nothing
replaced:

8. The arrival routine is the one routine the loader calls without arguments that, up to
   its first `RET`, loads the segment number and jumps through a table. The entry number is
   the other global it loads there.
9. The level reader files every level it reads in a table, which is the address in its one
   instruction of the form `[register × 4 + address]`. The importer points the entry of
   each level at an address of its own where no memory is.
10. For each segment with terrain or levels, the importer runs the routine with the entry
    numbers 0 to 255. When the routine reads where no memory is, the address tells which
    level it reads and where in a level the origin lies. The importer puts the origin of
    that level of the segment there, from the level reader's arguments, and starts again.
    The sums are turned into integers by the C runtime's own routine, which the
    interpreter runs like any other: it keeps the control word that says how to round.
11. Which global holds what shows in a run with three numbers far apart for an origin: the
    three globals that come out near them are x, y and z, in that order. The heading is the
    one other global that any run sets to something other than 0.
12. The arrival for entry number 255 is the segment's own. The numbers that give another
    one are kept as its entries.

The importer refuses:

- levels that use arguments 5 to 7 or 10, which no shipped segment does and whose reading
  above is therefore untested, and a level without exactly one object file;
- a segment that sets the fog or the view distance more or less than once, or the water
  texture more than once, a fog whose opacity is not 255 or whose fifth number is not 1,
  and a range that does not start at 0 or more and end past its start;
- a segment with levels and no settings;
- a loader in which the arrival routine, the entry number, the three globals of the place
  or the one of the heading cannot be told in the way above;
- a segment whose arrival reads something that is not there and is not the origin of one of
  its own levels, sets a part of the place and the heading only, or sets a heading of 1024
  or more.

| Library | Role |
|---|---|
| `libs/importer` (`odl::importer`) | `extract_segment_table`, over `X86Machine` and `x86_read_routine` |
| `libs/data` (`odl::data`) | Reads the imported file: `SegmentTable`, `Segment`, `SegmentSettings`, `SegmentLevel`, `SegmentArrival`, `SegmentEntry` |

### The imported file

`segments.odl` is little-endian: a 28-byte header, then 64 segments in order of their
number.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLS` |
| 0x04 | u32 | Format version, 3. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |
| 0x18 | u32 | Segment count, 64 |

A segment starts with a u8 of flags: 1 for settings, 2 for terrain, 4 for an arrival of its
own. The last two need the first. The settings follow when there are any:

| Type | Meaning |
|---|---|
| u8, chars | Length and text of the water texture's file name, as a level name with one `.` in it; length 0 when the segment sets none |
| f32 | View distance, above 0 |
| u8 | Colour rule of the fog |
| f32 × 2 | Start and end of the fog |
| f32 × 2 | Direct3D's fog start and fog end |

Then comes a u8 level count, at most 15, and the levels. A segment with levels has
settings, and a terrain segment has no levels.

| Type | Meaning |
|---|---|
| u8, chars | Length and text of the level name: letters, digits and `_`, 1 to 31 of them |
| u8, chars | The same for the name of the object file |
| i32 × 2 | x and z of the origin, in cells |
| i32 × 2 | x and z of the footprint's lowest corner, counted from the origin |
| i32 × 2 | Width and depth of the footprint, above 0 |

After the levels comes the segment's own arrival, when the flags say it has one. A segment
with settings then has a u8 count of entries and the entries, in rising order of their
number; each is a u8 entry number and an arrival.

| Type | Meaning |
|---|---|
| i32 × 3 | x, y and z of the arrival, in world units |
| u16 | Heading, below 1024 |

The party arrives by the entry that has the game's entry number, or else at the segment's
own arrival, or else stays where it was.

Names are spelled as in the executable; the files on disk are not always. The file is
original data: it belongs in the user's data folder and never in the repository.

## Open points

- The settings the frame routine changes by level, the colours of the fog and the settings
  the loader stores straight into globals, above. None is imported.
- The unit of the depth that the fog of a vertex is taken from, and so how the fog's two
  ranges compare. The Direct3D range is ten times the other on the terrain of the
  Collector's Edition.
- What the fifth number of the fog is for. Apart from the loader, only a routine that
  changes the five numbers step by step touches it (1.5C `0049ca10`).
- How the overworld segments 0 to 3 are built, and the objects placed on the terrain.
- What the entry numbers 1 to 44 of segment 0 were for, and whether anything in the Steam
  release sets one.
- How the party's members are spread around the arrival (1.5C `00440d80`), and which way a
  heading of 0 faces.
- The height of an arrival on the terrain, which is 0 for every entry.
- The second box of a level and arguments 5 to 7 and 10 of the level reader, which no
  shipped segment uses.
