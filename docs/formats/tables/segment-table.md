# Segment table

A *segment* is what the game loads at one time: a piece of the overworld, or a group of levels placed side by side in
one world. No data file says which levels belong to a segment, where each level is placed, how far the view reaches,
what the fog looks like or where the player arrives.

The segment loader of each executable holds all of this as code. It has one case for each segment number. The case calls
the level reader with a name and ten numbers for each level, and calls other routines with the settings. A routine that
the loader calls holds the arrival positions in the same way, and another routine makes the colour of the fog.

| | Collector's Edition (1.5C) | Steam |
|---|---|---|
| Segment loader | `0043a630` | `0044e0b0` |
| Current segment number | `006a33cc` | `007dab34` |
| Level reader | `0052df90` | `0055fe90` |
| Object reader | `005100c0` | `005352a0` |
| Water texture | `00438fb0` | `00445490` |
| View distance | `0043a600` | `00447220` |
| Fog | `00439050` | `0044df00` |
| Fog colour | `00439160` | `004455c0` |
| Colour rule | `006a353c` | `007dadb4` |
| Daylight | `004390b0` | `00445500` |
| Frame routine | `00442b90` | `00451a40` |
| Arrival | `004400f0` | `00448660` |
| Entry number | `006a33d0` | `007dab38` |
| Levels loaded, over all segments | 54 | 54 |

Both loaders put the same levels at the same positions in every segment. They differ in the
[settings](#settings-of-a-segment) of a segment, in the [colours of the fog](#the-colour-of-the-fog) and in two of the
[arrivals](#where-the-player-arrives).

## What the loader does

1. It logs `LOAD SEGMENT: %d START` and clears the lists of the previous segment.
2. Segments 0 to 3 are the overworld. For these the loader logs `LOAD SEGMENT: %d TERRAIN BEGIN`, sets the settings,
   calls the arrival routine and builds terrain around the position that the routine gave. It reads no level.
3. Segments 4 to 50 go through a switch. A case sets the settings and a few globals, fills level 0 with a placeholder
   named `BSPNULL.$$$` (1.5C `0052df30`) and calls the level reader once for each level. A segment number without a case
   sets nothing and reads no level. The loader calls the arrival routine after the switch, whatever the segment number.
4. It reads the scene tables of the segment (see [scene-tables.md](scene-tables.md)).
5. If there are no saved objects for the segment (1.5C `00515fd0` answers −1), a second switch calls the object reader
   once for each level, with the name of an object file and the number of the level that the file belongs to.

The level reader adds the level to three lists. The level numbers of the scene tables come from the order in these
lists: the first level read is level 1. The list of names has 16 entries, so a segment holds at most 15 levels.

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

The name is passed in EDX and the numbers are passed on the stack. Positions are in *cells* of 1024 world units.

| Argument | Meaning |
|---|---|
| 1, 2 | x and z of the cell of the level's origin |
| 3, 4 | Width and depth of the level's footprint |
| 5, 6, 7 | Subtracted from x, the height and z of the origin. Always 0 |
| 8, 9 | x and z of the footprint's lowest corner, relative to the origin |
| 10 | Non-zero registers the level in the container passed in ECX and skips the last step of loading. Always 0 |

The origin of the level in the world is `(x × 1024, 0, z × 1024)`. All positions in the level's files are relative to
the origin (see [level.md](../level.md#units-and-axes)).

The footprint of a level is a rectangle. It starts at `(x + min x, z + min z)` and extends by the width and the depth.

- The game uses the footprint to find the level at a position (1.5C `00417510`). It takes the first level, in loading
  order, whose footprint holds the cell of the position. The low sides of the footprint count as inside, the high sides
  do not.
- A second routine turns the four sides of a level's footprint into planes (1.5C `00416920`). It is not known what this
  is for.

The level reader also stores a second box in the level itself. It goes from `x − 2` to `x + width + 2`, and the same in
z, and it ignores the corner. Nothing is known to read this box.

The geometry of each level lies inside its footprint, which is a little larger than the geometry. The exception is
`NAGA_CHAMBER_FINAL26`, which reaches up to 12 cells past its footprint.

The geometry of every level lies inside its footprint, which is a little larger, except
`NAGA_CHAMBER_FINAL26`, which reaches up to 12 cells past it.

## The segments

Levels are listed in loading order, so the first is level 1. The objects of a level come from the `.bol` file with the
same name as the level, unless the table names another file.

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

The table shows these points:

- One level can serve several segments with different objects. `INTERIOR_MANOR66` is the level of segments 14, 16 and
  42, and `DLTOWNMANORA30` is used by segments 15 and 36.
- Segment 45 places the same level twelve times, 200 cells apart, each time with different objects.
- The levels of a segment lie apart: no two footprints overlap, and the two closest have 23 cells between them.
- Segment 39 has a case that sets the settings and then stops the game with `SCENE #39 DOES NOT EXIST`. Segments 13, 17
  to 33 and 51 to 63 have no case. The scene tables of segments 32 and 39 are still shipped, and they name levels that
  are never loaded.
- `CAMTESTA01` is a test level. The Collector's Edition loads it in segment 34 but does not ship its files. Steam ships
  them.
- Some level files are loaded by no segment: `interior_houseb03` in both versions, `bsp_blank` in Steam, and the object
  files `shadowrealmv0.bol` and `shadowrealmv0_0.bol`.

The scene tables of the segments that have levels refer to objects by id. Every such id names a record of the object
file that the table above gives for the level. There are 721 ids in the Collector's Edition and 723 in Steam: props for
switches and traps, and monsters for the rest.

`odl::assets::LevelLibrary` loads a level the way a segment has it, with the object file of that segment. When it is
given only the name of a level, it takes the segment whose object file has the same name as the level. If there is none,
it takes the first segment that has the level.

## Settings of a segment

A case of the loader calls three routines before it reads the levels. The arguments of these routines are imported.
Distances are in world units.

| Setting | Passed | Meaning |
|---|---|---|
| Water texture | A number in ECX | Which file of the `waterart` folder is the [environment map of the water](../../systems/level-drawing.md#water): the routine picks the name from a table of four (1.5C `00604a38`). A segment that does not call it keeps the texture of the segment before |
| View distance | One number | The distance of the far plane (1.5C `00612824`, the far plane built by `00460b90`) |
| Fog | A colour rule in ECX, an opacity in EDX, five numbers | See below |

The five numbers of the fog are two ranges and a number that is 1 in every call. The opacity is 255 in every call. The
two ranges work like this:

- **Numbers 1 and 2** are the start and the end of the fog on geometry that the game transforms itself.
  - For each vertex, the game turns the reciprocal of the depth into a factor (1.5C `00551c30`). The factor is 1 up to
    the start and falls to 0 at the end.
  - Five drawing routines put the factor in the alpha of the vertex's specular colour. Direct3D takes this alpha as the
    fog of the vertex.
  - Two of the five are called by the routines that work with the size of a lightmap sample (`0040ab30`, `004054f0`), so
    the faces of the levels are among the things they draw.
  - The factor routine works on both numbers divided by 16, and the depth that it is given is a tenth of the depth in
    level units (`0040d9a0`). One unit of numbers 1 and 2 is therefore 0.625 level units. That is 10 world units, or ten
    times the unit of numbers 3 and 4.
  - Steam stores the depth differently, but the result is the same (`00585720`).
  - The formulas are in [level-drawing.md](../../systems/level-drawing.md#fog).
- Outside the terrain, the Collector's Edition does not use the end as given. It takes `end × view distance ÷ 71680`
  (`00439460`). Steam uses the end as given (`00445cc0`).
- **Numbers 3 and 4** become Direct3D's fog start and fog end (render states 36 and 37), for the geometry that Direct3D
  transforms.
- The factor of every vertex that the game transforms itself is multiplied by the opacity, and 255 minus the opacity is
  added (1.5C `00604b88`, `00699ab4`). So a vertex gets that share of its fog.

### The settings in each version

Segments 0 to 3 are the terrain. Segment 39 has settings but no levels.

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
| **Steam** | | | | |
| 0, 2, 3 | 106496 | 0 | 3072 to 10400 | 30720 to 106496 |
| 1 | 106496 | 7 | 3072 to 10400 | 30720 to 106496 |
| 15, 36, 37, 39, 40, 41, 43, 46 | 65536 | 1 | 1536 to 6400 | 14336 to 65536 |
| 9 | 49152 | 2 | 4096 to 6552 | 40960 to 82178 |
| 44 | 53248 | 2 | 4096 to 6552 | 40960 to 82178 |
| The others | 65536 | 2 | 4096 to 6552 | 40960 to 82178 |

The water texture is the same in both versions:

| Texture | Segments |
|---|---|
| `skywrapE.bmp` | 0 to 3 |
| `poolwater00.bmp` | 9, 15, 36, 37, 39, 40, 41, 43 |
| `sewerceilingB01.bmp` | 35, 38, 44 to 49 |
| `lavawater00.bmp` | 50 |
| Not set | 4 to 8, 10 to 12, 14, 16, 34, 42 |

Every level with water is in a segment that sets a texture. A level that is in two segments gets the same texture in
both: `poolwater00.bmp` for the water of four levels, `sewerceilingB01.bmp` for the water of seven, and
`lavawater00.bmp` for the lava of two.

### The colour of the fog

The loader stores the colour rule in a global of the game and then passes the same number to the fog routine (1.5C
`006a353c`). Every frame, the colour routine makes a colour from that global (1.5C `00439160`, Steam `004455c0`) and
sets it as Direct3D's fog colour, render state 34 (1.5C `0040e640`). The screen is cleared to the same colour where the
sky shows.

A rule has a colour for the night and a colour for the day. Each of red, green and blue is

    night + (day − night) × daylight

clamped to the range 0 to 255. The Collector's Edition cuts off the fraction, and Steam rounds to the nearest integer.

| Rule | Night, 1.5C | Day, 1.5C | Night, Steam | Day, Steam | Set by |
|---|---|---|---|---|---|
| 0, 1 | 11, 15, 24 | 48, 108, 120 | 12, 16, 24 | 40, 70, 120 | The loader: 0 for the terrain, 1 for levels under the sky |
| 2 | 0, 0, 0 | 0, 0, 0 | 0, 0, 0 | 0, 0, 0 | The loader, for closed levels |
| 3 | 11, 15, 24 | 11, 15, 24 | 11, 15, 24 | 11, 15, 24 | The frame routine, see [below](#settings-that-change-during-play) |
| 4 | 8, 24, 28 | 8, 24, 28 | 8, 24, 28 | 8, 24, 28 | The frame routine |
| 5 | 11, 15, 24 | 48, 8, 0 | 12, 16, 24 | 48, 8, 0 | The frame routine, in a part of segment 0 where the sky has other textures too (1.5C `0051a880`) |
| 7, 8 | | | 8, 10, 18 | 112, 130, 160 | The Steam loader passes 7 for segment 1, and the frame routine sets 7 there |

A number without a rule gives black: 6 and up in the Collector's Edition, and 6 and 9 and up in Steam. Nothing sets rule
8, and nothing tells it apart from rule 7: both are handled by the same piece of the colour routine.

The daylight comes from a table with one number for each hour (1.5C `00604d00`). The game interpolates linearly between
the current hour and the next by the minutes and seconds, and the last hour wraps round to the first (1.5C `004390b0`,
Steam `00445500`):

| Hour | 0 to 4 | 5 | 6 | 7 | 8 | 9 to 17 | 18 | 19 | 20 | 21 | 22, 23 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Collector's Edition | 0 | 0 | 0.25 | 0.5 | 0.75 | 1 | 0.75 | 0.5 | 0.25 | 0 | 0 |
| Steam | 0 | 0.25 | 0.5 | 0.7 | 0.9 | 1 | 0.9 | 0.7 | 0.5 | 0.25 | 0 |

Two more routines of the Collector's Edition use the daylight:

- `0051ac40` makes [the light of the day on the terrain](../../systems/terrain-drawing.md#the-light-of-the-day);
- a part of the fog routine passes 0.8 minus the daylight, but no less than 0, to `0052cf60`. This value is the
  intensity of [the stars](../../systems/sky-drawing.md#the-stars).

The colours are 16-bit integers in the data of the executable, from `00604b64` in the Collector's Edition and `00754a9c`
in Steam. The rules are the cases of a switch. The importer takes both from the colour routine itself (see
[Getting the table](#getting-the-table)).

Steam adds two things to the colour routine. Neither is imported. The engine has the first, as
[the weather](../../systems/sky-drawing.md#steams-sky-models), but not the second.

- **The overcast grey.** Under rules 0 and 1, while `008c0088` is 3, the colour is a grey: 0.384, 0.504 and 0.552 of
  what the blue would have been. That global holds a number from 0 to 3. One time in twelve, when the hour changes, a
  new number is drawn at random (`00533680`). A routine that makes a colour for a light turns grey with it as well
  (`004a4800`). The number is [the weather](../../systems/sky-drawing.md#steams-sky-models), and 3 is an
  overcast sky.
- **The mist.** Rules 7 and 8 blend their colour with the colour of rule 0 by a weight from 0 to 255 (`007dadac`).
  - The fog routine sets the weight to 255 for these two rules, and a countdown to 10000 (`00754a98`).
  - The colour routine lowers the countdown by the time of a frame (`007f0580`). Each time the countdown runs out, it
    starts again at 39 and the weight moves by 1: up while `008c09b0` is set, and down while it is not. At 0 the rule
    becomes 1.
  - The frame routine sets `008c09b0` in three parts of segment 1.
  - If the time of a frame is in milliseconds, this is a mist that lies in those three parts and lifts within 10 seconds
    outside them, at the earliest 10 seconds after the segment was loaded.

The loader sets up the sky for exactly the segments that it gives rule 1, in both versions: 15, 36, 37, 39, 40, 41, 43
and 46 (1.5C `0051b650`, Steam `0053f120`). The terrain sets up its own sky. The colour routine treats rules 0 and 1 the
same. [sky-drawing.md](../../systems/sky-drawing.md) describes what the sky is made of.

### Settings that change during play

The frame routine changes the settings as the player moves. It looks up the level that the player is on (1.5C
`00417510`), or the player's position on the terrain (1.5C `00442b90`, Steam `00451a40`). It stores the colour rule
itself, and calls the parts of the view distance routine and of the fog routine that take only the numbers.

| Segment | Where | Collector's Edition | Steam |
|---|---|---|---|
| 0 | x below 393216 and z below 786432 | Colour rule 5 | Colour rule 5, fog 2560 to 6540, Direct3D fog 25600 to 65400 |
| 1 | z below 364544, or x above 1196032 and z below 847872, or x below 425984 and z above 1718272 | | Colour rule 7, see above |
| 45 | Levels 2 and up | View distance 131072, colour rule 3, fog 4096 to 6552, Direct3D fog 40960 to 132770 | View distance 131072, colour rule 3, fog 3072 to 12800, Direct3D fog 30720 to 131072 |
| 46 | Levels 2 and up | No sky | No sky |
| 47, 50 | Levels 2 and up | View distance 32768, fog 1024 to 7370, Direct3D fog 12384 to 33179 | View distance 32768, fog 1024 to 3200, Direct3D fog 10240 to 32768 |
| Any with levels | While the flag below is set | Colour rule 4, fog 0 to 640, Direct3D fog −25600 to 25600, opacity 170 | The same |
| 0 to 3 | While the flag below is set | Colour rule 4, fog 0 to 640, Direct3D fog −7072 to 7072 | Colour rule 4, fog 0 to 1728, Direct3D fog 0 to half the loader's end |

The flag is `006b01e4` in the Collector's Edition and `007f0f2c` in Steam. It says that [the camera is under
water](../../systems/sky-drawing.md#under-water): the follow camera sets it while the player that it follows is
completely under the surface.

The rows of segments 45, 47 and 50 are imported, as settings of the levels where they apply: levels 2 to 13 of segment
45 and level 2 of segments 47 and 50. `dltool segments` lists them. The other rows are not imported, because they depend
on the player's position or on a flag that the importer has no way to find, or because they set flags of the sky. The
importer also leaves out the flag that the routine sets on level 2 of segments 47 and 50 (1.5C `006a3514`, Steam
`007dac8c`), which [has the screen cleared to black](#settings-that-are-not-imported).

**Going back to the loader's settings.** The routine notes that it has changed the settings (1.5C `006a3608`). When the
player is on level 1 again, it puts the loader's settings back, once:

- the fog comes from the place where the fog routine kept the loader's numbers (1.5C `00604ce8` and on);
- the view distance comes from a number of the frame routine's own. In Steam that number is 53248 for segment 45, whose
  loader sets 65536. So after a visit to another level, level 1 has a shorter view distance than before. The imported
  table leaves this out: level 1 has the segment's settings.

**Under water.** The settings of a camera under water are also stored only once, when the flag changes. The routine
keeps the old value of the flag (1.5C `006a3544`, Steam `007dadbc`). When the camera comes out, the routine puts the
loader's settings back and forgets that it changed any, so the row of the level or of the place is stored again on the
next frame. The row that was stored last applies:

- a camera that goes under water inside the part of segment 0 gets the fog of the water;
- a camera that comes into that part while under water gets the fog of the part.

The mist of segment 1 is the only row that is stored on every frame, and the routine skips it while the flag is set
(`00451bf3`).

The engine has its own rules for the rows that are not imported. In the engine the water wins over the part of segment
0, whichever came first.

| Row | In the engine |
|---|---|
| Segment 0 | `terrain::under_red_sky`, in [terrain-drawing.md](../../systems/terrain-drawing.md#fog) |
| Segment 46 | `sky::over_level`, in [sky-drawing.md](../../systems/sky-drawing.md) |
| Under water, levels | `level::fog_under_water`, in [level-drawing.md](../../systems/level-drawing.md#fog) |
| Under water, terrain | `terrain::under_water`, in [terrain-drawing.md](../../systems/terrain-drawing.md#fog) |
| Segment 1 | Not there: the engine draws the one terrain and [does not tell its four segments apart](../../systems/terrain-drawing.md#open-points) |

### The random encounters

The loader stores a flag and four numbers directly into globals (1.5C `006b0180` and `00614628` to `00614634`, Steam
`007f0ec8` and `00757d80` to `00757d8c`). It first stores the same five values for every segment, and the cases of the
segments that have their own values then store others. These are the settings of the creatures that the game spawns at
random around the player, which the event scripts call generated encounters. They are imported, and `dltool segments`
lists them.

| Stored | `SegmentEncounters` | Meaning |
|---|---|---|
| Flag | `on` | 0 where the game spawns such creatures, 1 where it spawns none |
| Number 1 | `wait` | Milliseconds from one check by the clock to the next |
| Number 2 | `distance` | How far the player walks from one check to the next, in world units |
| Number 3 | `wait_after_fight` | Milliseconds from the end of a fight to the next check by the clock |
| Number 4 | `rest` | Milliseconds after creatures were spawned that do not count towards the next ones |

Both versions store the same:

| Segments | Encounters | Wait | Distance | After a fight | Rest |
|---|---|---|---|---|---|
| 0 to 3, 48 | On | 5000 | 5120 | 60000 | 30000 |
| 15, 16, 34, 36 to 39, 41, 46 | On | 10000 | 5120 | 240000 | 30000 |
| 40 | On | 4000 | 3072 | 60000 | 15000 |
| 43 | On | 5000 | 4096 | 60000 | 20000 |
| 47 | On | 10000 | 5120 | 180000 | 30000 |
| 50 | On | 10000 | 5120 | 180000 | 60000 |
| 44, 49 | Off | 5000 | 5120 | 60000 | 30000 |
| The others | Off | 10000 | 5120 | 240000 | 30000 |

The option [RANDOM ENCOUNTERS](../configuration.md#gameoptdat-collectors-edition) keeps four numbers of its own (1.5C
`006a3384` to `006a3390`, set by `004349c0`; Steam `007daae8` to `007daaf4`, set by `004401f0`). Wherever the game reads
one of the segment's numbers, it adds the option's number to it:

| Option | Wait | Distance | After a fight | Rest |
|---|---|---|---|---|
| Less | +5000 | +5120 | +120000 | +120000 |
| Normal | 0 | 0 | 0 | 0 |
| More | −2000 | −3072 | −60000 | −60000 |

Three routines read the numbers. The addresses below are those of the Collector's Edition. Steam has the same three at
`0047b810`, `0044ab40` and `0044b830`.

- **The encounter routine** (`004653f0`) decides whether creatures are spawned.
  - It does nothing while the flag is 1. It also does nothing while a second flag holds it back (`006b0184`, Steam
    `007f0ecc`). The game sets the second flag for as long as one of its screens is up, outside a network game
    (`004ecf40`).
  - The player it is called for has to be there and, outside a network game, alive. In a network game, a player who
    joined does nothing, and the host takes a random player among those who are alive (`00463f30`).
  - It counts down a wait (`006b0188`) and a rest (`006b018c`) by the time of the frame, and counts up the time since
    the rest ran out (`006b0198`).
  - When the clock calls it, it goes on only when the wait has run out, and only while a count of milliseconds is at 0
    (`00778b94`). The loop of the talk with a character sets that count to 60,000 on each of its turns and to 0 when the
    talk ends (`0043e300`), and the frame counts it down (`004d0d80`).
  - It sets the wait to number 1 again.
  - Then it spawns creatures if all of these are true:
    - Fewer than 25 creatures with bit `0x04000000` of their flags are around (`004637e0` counts them; the bit is taken
      to mean that a creature was spawned this way). The routine counts separately those of them that fight, which are
      all but [the bystanders](data-tables.md#the-flags-of-a-creature).
    - In segment 0, for a player of level 1 or 2: no more of these creatures fight than the player has levels.
    - The player is in none of [the boxes](encounter-table.md#areas-without-encounters) that a table of the executable gives for the
      level (`00615028`, read by `00463690`).
    - If n of the fighting creatures are still around: a random number below (8 − players) × n is 0, which is one chance
      in that product. The number of player characters is `0319efe4`, 8 at the most.
    - The seconds since the rest ran out are no fewer than a random number. In a level this number is below 35. On the
      terrain it is below four times (15 − players), which is 56 for one player and 28 for eight.
  - `00464540` spawns the creatures. [random-encounters.md](../../systems/random-encounters.md) describes how, and
    [encounter-table.md](encounter-table.md) describes the tables of the executable that the creatures are drawn from.
    The rest is then number 4, and the wait 0.
  - The Steam routine has the same tests with the same numbers.
- **The routine that moves the player** adds up how far the player went (`00442420`, `006a3574`). When the sum passes
  number 2, it starts again from 0 and calls the encounter routine in a way that ignores the wait.
- **The frame's own routine** calls the encounter routine by the clock (`00442a80`). While a byte is set (`006a33ed`),
  it does not, and holds the wait at number 3 instead. The routine that moves the player does not add up the distance
  then either.
  - The byte is set while a creature other than the player is there and alive, is not a character whose script says to
    leave it out, and is in a [mode](../../systems/creature-behaviour.md#the-modes-of-a-creature) other than going about
    (1), staying (−1, 8, 9), dormant (13) and passed over (17) (`00442380`).
  - A free creature (0) counts only while one of its two timers runs. A strike sets these timers to its wait and half a
    second more (`0042cbb0`).
  - This leaves a creature with its shield up, a creature that is held or was just struck, and a creature that is
    waiting out what it just did. The byte is taken here to mean that a fight is going on, which makes number 3 the wait
    after a fight.

**Rest at a fire.** The rest at a fire also calls the encounter routine, but only in a network game (`004e8bd0`, the
game's screen 18). It calls it once for each hour of the game's clock that goes by, with one chance in 3, and in the way
that ignores the wait. The rest sets the second flag for as long as the player rests, so outside a network game a rest
brings no encounter. Using a prop with flag `0x4000000` opens that screen. Steam has no such call, and its screen 18 is
empty. How Steam rests has not been read.

Picking up an item whose [trigger](item-table.md#record-layout-in-the-executable) has the number 2 turns the encounters
on (`0042a810`, Steam `004365b0`). These items are the Dragon Staff and the Sewer Bridge Key.

An event can change the flag and the tables. It uses
[opcode 104](scene-tables.md#event-scripts-eventsdcl-and-eventscod) of `EVENTS.DCL`, whose script is `@SETGENENCSTATUS`,
"Set Gen Enc Status and Table#" (`00463310`):

- The first argument turns the encounters on with 1 and off with 0. With −1 it leaves them as they are. Any first
  argument but 0 and −1 turns them on.
- The second argument, unless it is −1, is written into
  [the list of the levels' tables](encounter-table.md#which-table-a-place-has) (`006154c8`) for the level that the third
  argument names. When the third argument is −1, it is written for every level of the segment.
- The third argument is compared as it is with the level of each record of the player's segment, so it counts the levels
  from 1. With −1, the record for every level gets the table too.

Nine triggers of each version run this opcode, with the same arguments in both:

| Segment | Trigger | When | What |
|---|---|---|---|
| 16 | 101 | Once, when state 37 is set | Off |
| 37 | 4 | Once, when state 37 is set | Off |
| 45 | 493, 495 | Once | On |
| 49 | 134 | Once, when state 53 changes | On |
| 49 | 135, 138 | On entry | Table 12 for every level |
| 49 | 136 | On entry | Table 13 for every level |
| 49 | 137 | When state 62 is set | Table 13 for every level |

The game keeps the flag and the four numbers with the state of the segment:

- A segment's own state file is written when the player leaves the segment, and for a saved game. The routine that
  writes it (`00515f20`) ends in one that writes the segment's number and then these five values (`00515020`, Steam
  `00538860`).
- The routine that reads the file (`00515fd0`) reads the values back (`005156b0`, Steam `00538ed0`).
- The loader reads that file after it has made its own stores.

So what an event or a pick-up has changed is still there when the player comes back, and in a saved game. The tables
that an event gave the levels are kept separately, and [only those of two
segments](encounter-table.md#which-table-a-place-has) come back from a saved game.

### Settings that are not imported

The zoom is the same for every segment: 1.6 in the Collector's Edition (`0040cbf0`) and 1.3 in Steam (`0040f8b0`).
[The game's perspective](../../systems/camera.md#the-perspective) divides the size of the screen by it.

The loader stores the rest directly into globals, with no routine or string by which to find them in another build of
the game:

- The size of a lightmap sample at `0060070c`: 64 for every segment with levels, which is
  the constant of [level.md](../level.md#lightmaps-lf-and-ls), and 128 for the terrain.
- `006a3510`, set with the sky and for the terrain. Without it, `00401590`, which draws
  [the stars](../../systems/sky-drawing.md#the-stars), draws nothing.
- `006a3514`, which has the screen cleared to black under the sky.

## Where the player arrives

The arrival routine writes a position in world units and a heading for the segment that is being loaded (1.5C
`004400f0`, Steam `00448660`):

| | 1.5C | Steam |
|---|---|---|
| x, y, z | `0311d270`, `0311d26c`, `0311d268` | `0347af04`, `03412404`, `03412880` |
| Heading | `0315e7d0` | `0347af00` |

A full turn of the heading is 1024, as for the [angles of a level's objects](../level.md#units-and-axes).

- **Segment 0** goes by the entry number (1.5C `006a33d0`). It has 44 positions with a heading, for the numbers 0 to 44
  except 5, all at height 0. Any other number leaves the position as it was.
- **Segments 1 to 3** have one position each, whatever the entry number.
- **A segment with levels** has three numbers and a heading. The routine adds the numbers to the origin of one of the
  segment's levels (1.5C `0053e460`) and truncates each sum towards zero.
  - The level reader keeps that origin in the level as three floats, at `+0x1b52c` in the Collector's Edition:
    `(x × 1024, 0, z × 1024)` of its arguments.
  - The level is the first of the segment, except in segment 40, which counts from its second level, `DLTOWNMAIN72`.
- A segment number without a case sets nothing.

`dltool segments` lists the arrivals. The two versions agree on all of them but two:

| Arrival | Collector's Edition | Steam |
|---|---|---|
| Segment 0, entry 0 | (1084928, 0, 1497600), heading 768 | (1090048, 0, 1496576), heading 640 |
| Segment 1 | (33280, 0, 33280), as segments 2 and 3 do in both versions | (1966592, 0, 131584) |

Every arrival of a segment with levels lies inside the footprint of the level that it is counted from. It also lies, on
all three axes, inside the bounding box of the geometry of one of the segment's levels. This holds in all 28 such
segments of Steam, and in the 27 of the Collector's Edition whose level files it ships.

The Steam routine also has a case for segment 20, for which the loader reads no level. The case counts from a pointer
(`03350ba0`) that no other instruction touches.

### Changing segment

The routine that changes the segment runs the loader and then does this (1.5C `004442f0`):

1. A position may have come with the change (`006a33e4` set, position at `0315e550`). If so, it replaces the arrival,
   and the heading is the one that the player had before the change. Such a position comes from [event opcode
   42](scene-tables.md#event-scripts-eventsdcl-and-eventscod), and from a routine that takes a segment, a level and a
   position (`0045f830`). It is relative to the origin of that level (`006a33d8`), or of the overworld when the level is
   −1.
2. Each player character is put at the position or near it, and rotated to the heading (`00440d80`).
3. The entry number goes back to 0.

An event that asks for the change can name a switch of the new segment (`00603c1c`). Once the player is there, the game
gives that switch and its ring the position that was asked for, writes the switch's flag, and has the triggers that
follow the flag treat this as a change (`00454a20`).

The game changes the segment when the segment asked for (`006a33d4`) is not the current one (`006a33cc`). The main loop
checks this every frame (`004449a0`). No trigger of either version asks for the segment that it is in.

In the Collector's Edition, only two routines store an entry number other than 0, and both take it from a network
message (`004a0d00`, `004a2470`). The host sends the number that it holds itself (`004b9b00`). The routines that save
and load a game write and read the four bytes of the segment number and leave out the entry number. So only entry 0
seems to be reachable in that version. It is not known what the other 43 were for. Steam has not been checked for this.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes the segment table, to `segments.odl`.

```sh
dltool import <game-dir> <out-dir>        # writes segments.odl among others
dltool segments <out-dir>/segments.odl    # every segment, the fog colours and the daylight
```

The importer does not look for the table in the loader's code. It runs the loader:

1. It finds the loader as the routine that pushes the string `LOAD SEGMENT: %d START`. It finds the segment number as
   the last global that this routine loads before it pushes the string.
2. For each segment number from 0 to 63, it writes the number into that global and runs the loader in the importer's x86
   interpreter with every call replaced. The called routine does not run. The interpreter takes the routine's arguments
   off the stack as the routine would have, and answers −1. To the loader, that answer is a container that was allocated
   and a segment without saved objects.
3. A call to the routine that pushes `%s.bsp` is a level being read, and a call to the routine that pushes `%s.BOL` is
   an object file being read. The importer notes their arguments.
4. A call that passes the string `LOAD SEGMENT: %d TERRAIN BEGIN` makes the segment terrain.
5. A call to the routine that pushes `waterart/%s` sets the water texture. The names are in the table that this routine
   picks from with a register. The table's address is in the routine's one instruction of the form
   `[register × 4 + address]`.
6. The one routine that takes 20 bytes of arguments sets the fog.
7. The view distance is part of the projection, so the routine that sets it has the zoom set again, through one more
   routine. Among the routines that the loader calls with one number, it is the one from which a second of them is two
   calls away. The size of the number does not identify it: the Steam loader also passes 1024 to the routine that reads
   the model of the sky.

To know how many argument bytes a replaced routine takes off the stack, the importer reads the routine's instructions
from its entry. The number is the operand of its first `RET`.

The loader stores the [random encounters](#the-random-encounters) itself, so the importer notes every store of four
bytes that a run makes outside the stack. It recognises the flag and the numbers by their pattern: a store of 0 or 1,
followed at once by four stores of numbers from 1000 to 1000000 to four globals in a row. A segment's values are the
last such stores in its run.

The arrivals come from a second pass, which runs the arrival routine itself with nothing replaced:

How many argument bytes a replaced routine takes off the stack is the operand of its first
`RET`, found by reading its instructions from the entry.

The [random encounters](#the-random-encounters) are stored by the loader itself, so the
importer notes every store of four bytes that a run makes outside the stack. The flag and
the numbers are where a store of 0 or 1 is followed at once by four stores of numbers from
1000 to 1000000 to four globals in a row. A segment's are the last that its run stores
there.

The arrivals come from a second pass, which runs the arrival routine itself with nothing
replaced:

8. The arrival routine is the one routine that the loader calls without arguments and that, up to its first `RET`, loads
   the segment number and jumps through a table. The entry number is the other global that it loads there.
9. The level reader files every level that it reads in a table. The table's address is in the reader's one instruction
   of the form `[register × 4 + address]`. The importer points the entry of each level at a separate unmapped address.
10. For each segment with terrain or levels, the importer runs the routine with the entry numbers 0 to 255. When the
    routine reads unmapped memory, the address tells which level it is reading and the offset of the origin in a level.
    The importer then puts the origin of that level of the segment there, from the level reader's arguments, and starts
    again. The C runtime's own routine turns the sums into integers. The interpreter runs it like any other routine, and
    it keeps the control word that says how to round.
11. A run with three numbers far apart for an origin shows which global holds what: the three globals that come out near
    those numbers are x, y and z, in that order. The heading is the one other global that any run sets to something
    other than 0.
12. The arrival for entry number 255 is the segment's own arrival. The entry numbers that give a different one are kept
    as the segment's entries.

The colours of the fog come from a third pass, which runs the colour routine:

13. The global of the colour rule is the one that, in every run of the loader, was last given the number that the loader
    then passes to the fog routine. The colour routine is the one routine that the loader calls without arguments and
    that loads that global.
14. There is no renderer when the routine runs. The pointers that lead to it read as zero, so the call of its method
    names no routine of the executable. The importer takes that call to be `SetRenderState`: the second argument has to
    be 34, the fog colour, and the third is the colour.
15. The importer runs the routine with the rule numbers 0 to 255 and notes the routines that it calls. Among them, the
    daylight routine is the one that picks from a table with a register and loads a single global, which is the hour.
    The minutes and seconds are 0 in the executable as it is loaded. So a run of the daylight routine for each hour from
    0 to 23 leaves the table's number for that hour on the floating-point stack.
16. Each rule number is then run twice more, with the daylight routine replaced once by one that answers 0 and once by
    one that answers 1. This gives the night colour and the day colour. Number 255 stands for a number without a rule.
    The table ends with the last rule that a segment or a level uses, or that gives a colour other than that of number
    255.

The settings of single levels come from a fourth pass, which runs the frame routine:

17. The frame routine calls the colour routine. So do the loader and a part of the fog routine. The importer leaves out
    the calls that lie between the loader's entry and the last call that the loader made in any run. For each call that
    is left, it looks for the routine that the call belongs to. It tries the addresses up to 8192 bytes before the call
    that some instruction calls, and from which the segment number is loaded before a `RET`. It takes the first of them
    from which a run arrives at that call. There has to be exactly one such routine.
18. A run has every call replaced, as for the loader, and each replaced call answers the level number, which is what the
    routine that looks up the level under the player would answer. The first page of memory is mapped, because the frame
    routine looks at the player's position through a pointer that nothing has set. The run ends at the call of the
    colour routine.
19. The importer runs the routine for each level of each segment:
    - a call of the view distance routine, or of a routine that it calls with one number, sets the view distance;
    - a call of a routine that the fog routine passes its five numbers on to sets the fog;
    - a store to the global of the colour rule sets the rule;
    - a call of the fog routine itself sets both the fog and the rule, as it does for the loader.
20. What a run sets replaces the segment's own settings on that level. A level whose settings come out the same as the
    segment's has none of its own.

The importer refuses:

- levels that use arguments 5 to 7 or 10. No shipped segment does, so the meaning of these arguments given above is
  untested;
- a level without exactly one object file;
- a segment that sets the fog or the view distance more or less than once, or the water texture more than once;
- a fog whose opacity is not 255 or whose fifth number is not 1, and a range that does not start at 0 or more and end
  past its start;
- a segment with levels and no settings;
- a loader whose runs show no stores of the random encounters as described above, or show them at more than one place;
- a loader in which the arrival routine, the entry number, the three globals of the position or the global of the
  heading cannot be identified in the way above;
- a segment whose arrival reads unmapped memory that is not the origin of one of its own levels, sets only a part of the
  position and the heading, or sets a heading of 1024 or more;
- a loader in which the global of the colour rule or the colour routine cannot be identified in the way above, and a
  segment that uses rule 255;
- a colour routine that sets another render state than the fog colour, or none at all;
- a colour routine that calls no routine that could give the daylight, or more than one;
- a colour routine whose colours the daylight does not change, and a daylight outside 0 to 1;
- an executable in which step 17 finds no frame routine or more than one;
- a level on which the frame routine sets two view distances or the fog more than once, sets a fog that is not opaque or
  whose fifth number is not 1, sets colour rule 255 or numbers that a segment's settings could not have, or on which the
  routine does not reach the colour routine.

| Module | Role |
|---|---|
| `engine/importer` (`odl::importer`) | `extract_segment_table`, over `X86Machine` and `x86_read_routine` |
| `engine/data` (`odl::data`) | Reads the imported file: `SegmentTable`, `Segment`, `SegmentSettings`, `SegmentEncounters`, `SegmentLevel`, `SegmentArrival`, `SegmentEntry`, `FogColour` |

`Segment::settings_on` gives the settings for the level that the player is on. `FogColour::at` gives the colour of a
rule for a daylight, rounded to the nearest integer as in Steam. `SegmentTable::daylight_at` gives the daylight at a
time of the day.

### The imported file

`segments.odl` is little-endian: a 28-byte header, 64 segments in order of their number, then the colours of the fog and
the daylight.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLS` |
| 0x04 | u32 | Format version, 6. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |
| 0x18 | u32 | Segment count, 64 |

A segment starts with a u8 of flags: 1 for settings, 2 for terrain, 4 for an arrival of its own. The flags 2 and 4 are
only allowed together with flag 1. The settings follow when there are any:

| Type | Meaning |
|---|---|
| u8, chars | Length and text of the water texture's file name, as a level name with one `.` in it; length 0 when the segment sets none |
| f32 | View distance, above 0 |
| u8 | Colour rule of the fog |
| f32 × 2 | Start and end of the fog |
| f32 × 2 | Direct3D's fog start and fog end |
| u8 | 1 where the game starts [random encounters](#the-random-encounters), else 0 |
| i32 × 4 | Their four numbers |

Then come a u8 level count, at most 15, and the levels. A segment with levels has settings, and a terrain segment has no
levels.

| Type | Meaning |
|---|---|
| u8, chars | Length and text of the level name: letters, digits and `_`, 1 to 31 of them |
| u8, chars | The same for the name of the object file |
| i32 × 2 | x and z of the origin, in cells |
| i32 × 2 | x and z of the footprint's lowest corner, relative to the origin |
| i32 × 2 | Width and depth of the footprint, above 0 |
| u8 | 1 when the level has settings of its own, else 0 |
| f32, u8, f32 × 4 | Only then: the view distance, the colour rule and the two ranges of the fog, as in the segment's settings. The water texture is the segment's |

After the levels comes the segment's own arrival, when the flags say that it has one. A segment with settings then has a
u8 count of entries, followed by the entries in ascending order of their number. Each entry is a u8 entry number and an
arrival.

| Type | Meaning |
|---|---|
| i32 × 3 | x, y and z of the arrival, in world units |
| u16 | Heading, below 1024 |

When the player arrives, the game uses the entry that has its entry number. If there is no such entry, it uses the
segment's own arrival. If the segment has none, the player stays where it was.

After the last segment:

| Type | Meaning |
|---|---|
| u8 | Count of colour rules, at most 255. Every segment's colour rule is below it |
| u8 × 6 per rule | Red, green and blue of the night colour, then of the day colour |
| f32 × 24 | Daylight at each full hour from 0 to 23, from 0 to 1 |

Names are spelled as in the executable. The names of the files on disk do not always match this spelling. The file is
original data: it belongs in the user's data folder and never in the repository.

## Open points

- The mist of segment 1 in Steam, which the engine does not have.
- Of the random encounters: the tables of the executable that the creatures are spawned from (`00615028`, `006154c8`,
  `00615ef0`) and the routine that spawns them (`00464540`), and how Steam rests at a fire.
- The fog in Steam after a change of its
  [view distance](../configuration.md#the-view-distance-in-steam).
  - The Steam frame routine compares the distance in tiles with the distance that it saw last (`00453d80`). On a change
    it sets the fog again (`0044deb0`): the loader's two starts, an end of 100 times the tiles, and Direct3D's end at
    the far plane, which is 1,024 times the tiles.
  - So a segment that is loaded after a segment with another distance gets 6400 and 65536 with 64 tiles, 4800 and 49152
    with 48, and 5200 and 53248 with 52, in place of the 6552 and 82178 that its loader passed. A segment that is loaded
    after one with the same distance keeps the loader's numbers.
  - The table above has the loader's numbers. Which of the two the game shows where has not been worked out, and the
    engine draws the loader's numbers.
- What the fifth number of the fog is for. Apart from the loader, only a routine that changes the five numbers step by
  step touches it (1.5C `0049ca10`).
- How the overworld segments 0 to 3 are built, and the objects placed on the terrain.
- What the entry numbers 1 to 44 of segment 0 were for, and whether anything in Steam sets one.
- How player characters are spread around the arrival (1.5C `00440d80`), and which
  direction a heading of 0 faces.
- The height of an arrival on the terrain, which is 0 for every entry.
- The second box of a level and arguments 5 to 7 and 10 of the level reader, which no
  shipped segment uses.
