# Segment table

A *segment* is what the game loads at one time: a piece of the overworld, or a group of
levels placed side by side in one world. Which levels belong to a segment, where each one is
placed, the view distance, the fog and where the player arrives is not in any data file. The
segment loader of each executable holds it as code: one case per segment number that calls
the level reader with a name and ten numbers, and other routines with the settings. A
routine it calls holds the arrivals the same way, and another makes the colour of the fog.

| | Collector's Edition (1.5C) | Steam Edition |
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

Both loaders give the same levels the same positions in every segment. They differ in the
[settings](#settings-of-a-segment) of a segment, in the
[colours of the fog](#the-colour-of-the-fog) and in two of the
[arrivals](#where-the-player-arrives).

## What the loader does

1. Logs `LOAD SEGMENT: %d START` and clears the lists of the previous segment.
2. Segments 0 to 3 are the overworld: the loader logs `LOAD SEGMENT: %d TERRAIN BEGIN`, sets
   the settings, calls the arrival routine, builds terrain around the position that routine
   gave and reads no level.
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

The name is in EDX and the numbers are on the stack. Positions are in *cells* of 1024 world
units.

| Argument | Meaning |
|---|---|
| 1, 2 | x and z of the cell of the level's origin |
| 3, 4 | Width and depth of the level's footprint |
| 5, 6, 7 | Subtracted from x, the height and z of the origin. Always 0 |
| 8, 9 | x and z of the footprint's lowest corner, relative to the origin |
| 10 | Non-zero registers the level in the container passed in ECX and skips the last step of loading. Always 0 |

The origin of the level in the world is `(x × 1024, 0, z × 1024)`. Everything in the level's
files is relative to it: see [level.md](../level.md#units-and-axes).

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
- The levels of a segment lie apart: no two footprints overlap, and the closest pair leaves
  23 cells between them.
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

`odl::assets::LevelLibrary` loads a level as a segment has it, with that segment's object
file. By its name alone it takes the segment whose object file is named like the level, or
else the first segment that has the level.

## Settings of a segment

Before the levels, a case of the loader calls three routines whose arguments are imported.
Distances are in world units.

| Setting | Passed | Meaning |
|---|---|---|
| Water texture | A number in ECX | Which file of the `waterart` folder is the [environment map of the water](../../systems/level-drawing.md#water): the routine picks the name from a table of four (1.5C `00604a38`). A segment that does not call it keeps the texture of the segment before |
| View distance | One number | The distance of the far plane (1.5C `00612824`, the far plane built by `00460b90`) |
| Fog | A colour rule in ECX, an opacity in EDX, five numbers | See below |

The five numbers of the fog are two ranges and a number that is 1 in every call. The
opacity is 255 in every call.

- Numbers 1 and 2 are the start and the end of the fog on what the game transforms itself.
  For each vertex, `00551c30` (1.5C) turns the reciprocal of the depth into a factor that
  is 1 up to the start and falls to 0 at the end, and five drawing routines put it in the
  alpha of the vertex's specular colour, which Direct3D takes as the fog of the vertex. Two
  of the five are called by the routines that work with the size of a lightmap sample
  (`0040ab30`, `004054f0`), so the faces of the levels are among what they draw. The
  routine works on both numbers divided by 16, and the depth it is given is a tenth of
  the depth in level units (`0040d9a0`). One unit of the two numbers is so 0.625 level
  units: 10 world units, ten of the units of numbers 3 and 4. The Steam release keeps the
  depth otherwise and comes to the same (`00585720`). The sums are in
  [level-drawing.md](../../systems/level-drawing.md#fog).
- The Collector's Edition does not use the end as given outside the terrain: `00439460`
  takes `end × view distance ÷ 71680`. The Steam release uses the end as given (`00445cc0`).
- Numbers 3 and 4 become Direct3D's fog start and fog end (render states 36 and 37), for
  what Direct3D transforms.
- The factor of every such vertex is multiplied by the opacity, and 255 minus the opacity
  is added (1.5C `00604b88`, `00699ab4`): a vertex takes that share of its fog.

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

Every level with water is in segments that set a texture, and the same one where it is in
two: `poolwater00.bmp` for the water of four levels, `sewerceilingB01.bmp` for that of
seven, and `lavawater00.bmp` for the lava of two.

### The colour of the fog

The loader stores the colour rule in a global of the game (1.5C `006a353c`) before it hands
the same number to the fog routine. The colour routine (1.5C `00439160`, Steam `004455c0`)
makes a colour from that global every frame and sets it as Direct3D's fog colour, render
state 34 (1.5C `0040e640`). The screen is cleared to the same colour where the sky shows.

A rule has a colour for the night and one for the day. Each of red, green and blue is

    night + (day − night) × daylight

clamped to the range 0 to 255. The Collector's Edition truncates the fraction and the Steam
release rounds to the nearest integer.

| Rule | Night, 1.5C | Day, 1.5C | Night, Steam | Day, Steam | Set by |
|---|---|---|---|---|---|
| 0, 1 | 11, 15, 24 | 48, 108, 120 | 12, 16, 24 | 40, 70, 120 | The loader: 0 for the terrain, 1 for levels under the sky |
| 2 | 0, 0, 0 | 0, 0, 0 | 0, 0, 0 | 0, 0, 0 | The loader, for closed levels |
| 3 | 11, 15, 24 | 11, 15, 24 | 11, 15, 24 | 11, 15, 24 | The frame routine, see [below](#changes-while-a-segment-runs) |
| 4 | 8, 24, 28 | 8, 24, 28 | 8, 24, 28 | 8, 24, 28 | The frame routine |
| 5 | 11, 15, 24 | 48, 8, 0 | 12, 16, 24 | 48, 8, 0 | The frame routine, in a part of segment 0 where the sky has other textures too (1.5C `0051a880`) |
| 7, 8 | | | 8, 10, 18 | 112, 130, 160 | The Steam loader passes 7 for segment 1, and the frame routine sets 7 there |

A number without a rule gives black: 6 and up in the Collector's Edition, 6 and 9 and up in
the Steam release. Nothing sets rule 8, and nothing tells it from rule 7: the two are cases
of one piece of the colour routine.

The daylight (1.5C `004390b0`, Steam `00445500`) comes from a table of one number per hour
(1.5C `00604d00`), interpolated linearly between the hour and the next by the minutes and
seconds, the last hour wrapping round to the first:

| Hour | 0 to 4 | 5 | 6 | 7 | 8 | 9 to 17 | 18 | 19 | 20 | 21 | 22, 23 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Collector's Edition | 0 | 0 | 0.25 | 0.5 | 0.75 | 1 | 0.75 | 0.5 | 0.25 | 0 | 0 |
| Steam Edition | 0 | 0.25 | 0.5 | 0.7 | 0.9 | 1 | 0.9 | 0.7 | 0.5 | 0.25 | 0 |

Two more routines of the Collector's Edition ask for the daylight: `0051ac40`, which makes
[the light of the day on the terrain](../../systems/terrain-drawing.md#the-light-of-the-day),
and the part of the fog routine that passes 0.8 minus the daylight, and no less than 0, on
to `0052cf60`: it is the intensity of [the stars](../../systems/sky-drawing.md#the-stars).

The colours are 16-bit integers in the data of the executable, from `00604b64` in the
Collector's Edition and `00754a9c` in the Steam release, and the rules are the cases of a
switch. The importer takes both from the colour routine itself: see
[Getting the table](#getting-the-table).

The Steam release adds two things to the routine, neither of which is imported. The engine
has the first, as [the weather](../../systems/sky-drawing.md#the-steam-releases-sky-of-models),
and not the second:

- Under rules 0 and 1, while `008c0088` is 3, the colour is a grey: 0.384, 0.504 and 0.552
  of what the blue would have been. That global holds a number from 0 to 3, which
  `00533680` draws anew at random when the hour changes, one time in twelve. A routine that
  makes a colour for a light (`004a4800`) turns grey with it as well. It is [the
  weather](../../systems/sky-drawing.md#the-steam-releases-sky-of-models), and 3 is an overcast
  sky.
- Rules 7 and 8 blend their colour with that of rule 0 by a weight from 0 to 255
  (`007dadac`). The fog routine sets the weight to 255 for these two rules and a countdown
  to 10000 (`00754a98`), which the colour routine lowers by the time of a frame
  (`007f0580`). Each time it runs out it starts again at 39 and the weight moves by 1: up
  while `008c09b0` is set, down while it is not, and at 0 the rule becomes 1. The frame
  routine sets `008c09b0` in three parts of segment 1. If the time of a frame is in
  milliseconds, this is a mist that lies in those parts and lifts within 10 seconds outside
  them, 10 seconds after the segment was loaded at the earliest.

The loader sets up the sky (1.5C `0051b650`, Steam `0053f120`) for exactly the segments it
gives rule 1, in both releases: 15, 36, 37, 39, 40, 41, 43 and 46. The terrain sets up its
own. The colour routine treats rules 0 and 1 alike. What the sky is made of is in
[sky-drawing.md](../../systems/sky-drawing.md).

### Changes while a segment runs

The frame routine (1.5C `00442b90`, Steam `00451a40`) looks up the level the player is on
(1.5C `00417510`), or its position on the terrain, and changes the settings with it. It
stores the colour rule itself and calls the parts of the view distance routine and of the
fog routine that take the numbers alone.

| Segment | Where | Collector's Edition | Steam Edition |
|---|---|---|---|
| 0 | x below 393216 and z below 786432 | Colour rule 5 | Colour rule 5, fog 2560 to 6540, Direct3D fog 25600 to 65400 |
| 1 | z below 364544, or x above 1196032 and z below 847872, or x below 425984 and z above 1718272 | | Colour rule 7, see above |
| 45 | Levels 2 and up | View distance 131072, colour rule 3, fog 4096 to 6552, Direct3D fog 40960 to 132770 | View distance 131072, colour rule 3, fog 3072 to 12800, Direct3D fog 30720 to 131072 |
| 46 | Levels 2 and up | No sky | No sky |
| 47, 50 | Levels 2 and up | View distance 32768, fog 1024 to 7370, Direct3D fog 12384 to 33179 | View distance 32768, fog 1024 to 3200, Direct3D fog 10240 to 32768 |
| Any with levels | While the flag below is set | Colour rule 4, fog 0 to 640, Direct3D fog −25600 to 25600, opacity 170 | The same |
| 0 to 3 | While the flag below is set | Colour rule 4, fog 0 to 640, Direct3D fog −7072 to 7072 | Colour rule 4, fog 0 to 1728, Direct3D fog 0 to half the loader's end |

The flag is `006b01e4` in the Collector's Edition and `007f0f2c` in the Steam release, and
says that [the camera is under water](../../systems/sky-drawing.md#under-water): the follow
camera sets it while the player it follows is wholly under the surface.

The rows of segments 45, 47 and 50 are imported, as settings of the levels they hold for:
levels 2 to 13 of segment 45 and level 2 of segments 47 and 50. `dltool segments` lists
them. The other rows are not imported: they go by the player's position or by a flag that
the importer has no way to find, or they set flags of the sky. Nor is the flag that the
routine sets on level 2 of segments 47 and 50 (1.5C `006a3514`, Steam `007dac8c`), which
[has the screen cleared to black](#settings-that-are-not-imported).

The routine notes that it has changed the settings (1.5C `006a3608`) and puts the loader's
back once, when the player is on level 1 again: the fog from where the fog routine kept
the loader's numbers (1.5C `00604ce8` and on), the view distance from a number of its own.
In the Steam release that number is 53248 for segment 45, whose loader sets 65536, so
level 1 has a shorter view distance after a visit to another level than before. The
imported table leaves this out: level 1 has the segment's settings.

The settings of a camera under water are stored once as well, when the flag changes: the
routine keeps what the flag was (1.5C `006a3544`, Steam `007dadbc`). When the camera comes
out it puts the loader's settings back and forgets that it changed any, so the row of the
level or of the place is stored again on the next frame. The row that was stored last
holds. A camera that goes under inside the part of segment 0 has the fog of the water, and
one that comes into that part under water has the fog of the part. The mist of segment 1 is
the one row that is stored on every frame, and the routine leaves it out while the flag is
set (`00451bf3`).

The engine has the rows that are not imported as rules of its own. With it the water wins
over the part of segment 0 whichever came first.

| Row | In the engine |
|---|---|
| Segment 0 | `terrain::under_red_sky`, in [terrain-drawing.md](../../systems/terrain-drawing.md#fog) |
| Segment 46 | `sky::over_level`, in [sky-drawing.md](../../systems/sky-drawing.md) |
| Under water, levels | `level::fog_under_water`, in [level-drawing.md](../../systems/level-drawing.md#fog) |
| Under water, terrain | `terrain::under_water`, in [terrain-drawing.md](../../systems/terrain-drawing.md#fog) |
| Segment 1 | Not there: the engine draws the one terrain and [does not tell its four segments apart](../../systems/terrain-drawing.md#open-points) |

### The random encounters

The loader stores a flag and four numbers straight into globals (1.5C `006b0180` and
`00614628` to `00614634`, Steam `007f0ec8` and `00757d80` to `00757d8c`): the same five for
every segment first, then others in the cases of the segments that have their own. They are
the settings of the creatures that the game spawns around the player at random, which its
event scripts call generated encounters. They are imported, and `dltool segments` lists
them.

| Stored | `SegmentEncounters` | Meaning |
|---|---|---|
| Flag | `on` | 0 where the game spawns such creatures, 1 where it spawns none |
| Number 1 | `wait` | Milliseconds from one check by the clock to the next |
| Number 2 | `distance` | How far the player walks from one check to the next, in world units |
| Number 3 | `wait_after_fight` | Milliseconds from the end of a fight to the next check by the clock |
| Number 4 | `rest` | Milliseconds after creatures were spawned that do not count towards the next ones |

Both releases store the same:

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

The option [RANDOM ENCOUNTERS](../configuration.md#gameoptdat-collectors-edition) keeps four
numbers of its own (1.5C `006a3384` to `006a3390`, set by `004349c0`; Steam `007daae8` to
`007daaf4`, set by `004401f0`), and the game adds one to each of the segment's wherever it
reads it:

| Option | Wait | Distance | After a fight | Rest |
|---|---|---|---|---|
| Less | +5000 | +5120 | +120000 | +120000 |
| Normal | 0 | 0 | 0 | 0 |
| More | −2000 | −3072 | −60000 | −60000 |

Three routines read the numbers. The addresses are those of the Collector's Edition; the
Steam release has the same three at `0047b810`, `0044ab40` and `0044b830`.

- The encounter routine (`004653f0`) does nothing while the flag is 1, nor while a second
  flag holds it (`006b0184`, Steam `007f0ecc`), which the game sets for as long as one of
  its screens is up (`004ecf40`), outside a network game. The player it is called for has to
  be there and, outside a network game, alive. In a network game one who joined does
  nothing, and the host takes a player at random among those that live (`00463f30`). It
  counts a wait (`006b0188`) and a rest (`006b018c`) down by the time of the frame, and
  counts the time since the rest ran out up (`006b0198`). Called by the clock it goes on
  only when the wait has run out, and only while a count of milliseconds is at 0
  (`00778b94`): the loop of the talk with a character (`0043e300`) sets that count to 60,000
  with each of its turns and to 0 when it ends, and the frame counts it down (`004d0d80`).
  It sets the wait to number 1 again. Then it spawns creatures if all of this holds:
  - Fewer than 25 creatures with bit `0x04000000` of their flags are about (`004637e0`
    counts them; the bit is taken for a creature spawned this way). The routine counts apart
    those of them that fight, which are all but [the
    bystanders](data-tables.md#the-flags-of-a-creature).
  - In segment 0, for a player of level 1 or 2: no more of them fight than the player has
    levels.
  - The player is in none of [the boxes](encounter-table.md#the-boxes) that a table of the
    executable gives for the level (`00615028`, read by `00463690`).
  - Where n of them that fight are still about: a number drawn below (8 − players) × n is
    0, which is one chance in that product. The number of player characters is `0319efe4`,
    8 at the most.
  - The seconds since the rest ran out are no fewer than a number drawn at random: below
    35 in a level, and on the terrain below four times (15 − players), which is 56 for one
    player and 28 for eight.

  `00464540` spawns the creatures: [random-encounters.md](../../systems/random-encounters.md)
  has how, and [encounter-table.md](encounter-table.md) the tables of the executable that
  it draws them from. The rest is then number 4, and the wait 0. The Steam routine has the
  same tests with the same numbers.
- The routine that moves the player (`00442420`) adds up how far it went (`006a3574`).
  Past number 2 it starts again from 0 and calls the encounter routine in a way that
  passes over the wait.
- The frame's own routine (`00442a80`) calls the encounter routine by the clock. While a
  byte is set (`006a33ed`) it does not, and holds the wait at number 3 instead; the routine
  that moves the player does not add up the distance then either. `00442380` sets the byte
  while a creature outside the player is there and alive, is not a character whose script
  says to leave it out, and is in a
  [mode](../../systems/creature-behaviour.md#the-modes-of-a-creature) other than going about
  (1), staying (−1, 8, 9), dormant (13) and passed over (17). A free creature (0) counts
  only while one of its two timers runs, which a strike sets to its wait and half a second
  more (`0042cbb0`). That leaves a creature with its shield up, one that is held or was just
  struck, and one waiting out what it just did: the byte is taken here for a fight going on,
  which makes number 3 the wait after one.
- The rest at a fire (`004e8bd0`, the game's screen 18) calls it too, in a network game
  alone: once for each hour of the game's clock that goes by, with one chance in 3, and in
  the way that passes over the wait. It sets the second flag for as long as the player
  rests, so outside a network game a rest brings no encounter. Using a prop with flag
  `0x4000000` opens that screen. The Steam release has no such call, and its screen 18 is
  empty; how it rests was not read.

Picking up an item whose [trigger](item-table.md#record-layout-in-the-executable) has the number 2 turns the
encounters on (`0042a810`, Steam `004365b0`): the Dragon Staff and the Sewer Bridge Key.

An event can change the flag and the tables: [opcode
104](scene-tables.md#event-scripts-eventsdcl-and-eventscod) of `EVENTS.DCL`, whose script is
`@SETGENENCSTATUS`, "Set Gen Enc Status and Table#". Its first argument turns the encounters
on with 1 and off with 0, and −1 leaves them as they are; the second, unless it is −1, is
written into [the list of the levels' tables](encounter-table.md#the-table-of-a-place)
(`006154c8`) for the level that the third names, or for every level of the segment when that
is −1 (`00463310`). Any first argument but 0 and −1 turns them on. The third is compared
with the level of each record of the player's segment as it is, so it counts the levels from
1, and with −1 the record for every level gets the table too.

Nine triggers of each release run it, with the same arguments in both:

| Segment | Trigger | When | What |
|---|---|---|---|
| 16 | 101 | Once, when state 37 is set | Off |
| 37 | 4 | Once, when state 37 is set | Off |
| 45 | 493, 495 | Once | On |
| 49 | 134 | Once, when state 53 changes | On |
| 49 | 135, 138 | On entry | Table 12 for every level |
| 49 | 136 | On entry | Table 13 for every level |
| 49 | 137 | When state 62 is set | Table 13 for every level |

The game keeps the flag and the four numbers with the state of the segment. The routine
that writes a segment's own state file when the player leaves it, and for a saved game
(`00515f20`), ends in one that writes the segment's number and then these five (`00515020`,
Steam `00538860`); the one that reads the file (`00515fd0`) reads them back (`005156b0`,
Steam `00538ed0`). The loader reads that file after its own stores. So what an event or a
pick-up has changed holds when the player comes back, and in a saved game. The tables that
an event gave the levels are kept apart, and [only those of two
segments](encounter-table.md#the-table-of-a-place) come back from a saved game.

### Settings that are not imported

The zoom is the same for every segment: 1.6 in the Collector's Edition (`0040cbf0`) and
1.3 in the Steam release (`0040f8b0`). The size of the screen is divided by it in
[the game's perspective](../../systems/camera.md#the-perspective).

The rest the loader stores straight into globals, with no routine or string to find them by
in another build of the game:

- The size of a lightmap sample at `0060070c`: 64 for every segment with levels, which is
  the constant of [level.md](../level.md#lightmaps-lf-and-ls), and 128 for the terrain.
- `006a3510`, set with the sky and for the terrain, without which `00401590` draws
  nothing: it draws [the stars](../../systems/sky-drawing.md#the-stars). `006a3514`, which
  has the screen cleared to black under the sky.

## Where the player arrives

The arrival routine (1.5C `004400f0`, Steam `00448660`) writes a position in world units and
a heading for the segment that is being loaded:

| | 1.5C | Steam |
|---|---|---|
| x, y, z | `0311d270`, `0311d26c`, `0311d268` | `0347af04`, `03412404`, `03412880` |
| Heading | `0315e7d0` | `0347af00` |

The heading counts 1024 to a full turn, as the
[angles of a level's objects](../level.md#units-and-axes) do.

- **Segment 0** goes by the entry number (1.5C `006a33d0`): 44 positions with a heading, for
  the numbers 0 to 44 without 5, all at height 0. Any other number leaves the position as it
  was.
- **Segments 1 to 3** have one position each, whatever the entry number.
- **A segment with levels** has three numbers and a heading. The routine adds the numbers to
  the origin of one of the segment's levels (1.5C `0053e460`) and truncates each sum towards
  zero. The level reader keeps that origin in the level as three floats, at `+0x1b52c` in
  the Collector's Edition: `(x × 1024, 0, z × 1024)` of its arguments. The level is the
  first of the segment, except in segment 40, which counts from its second level,
  `DLTOWNMAIN72`.
- A segment number without a case sets nothing.

`dltool segments` lists the arrivals. The releases agree on all of them but two: entry 0 of
segment 0 is (1084928, 0, 1497600) with heading 768 in the Collector's Edition and
(1090048, 0, 1496576) with heading 640 in the Steam release, and segment 1 arrives at
(33280, 0, 33280) in the Collector's Edition, as segments 2 and 3 do in both, and at
(1966592, 0, 131584) in the Steam release.

Every arrival of a segment with levels lies inside the footprint of the level it is counted
from. It also lies inside the bounding box of the geometry of one of the segment's levels,
on all three axes: in all 28 such segments of the Steam release and in the 27 of the
Collector's Edition whose level files it ships.

The Steam routine also has a case for segment 20, which the loader reads no level for. It
counts from a pointer (`03350ba0`) that no other instruction touches.

### What the game does with it

The routine that changes segment (1.5C `004442f0`) runs the loader and then:

1. If a position came with the change (`006a33e4` set, position at `0315e550`), that
   position replaces the arrival, and the heading is the one that the player had before the
   change. A position comes from [event opcode
   42](scene-tables.md#event-scripts-eventsdcl-and-eventscod), and from a routine that takes
   a segment, a level and a position (`0045f830`). It is relative to the origin of that
   level (`006a33d8`), or of the overworld when the level is −1.
2. Each player character is put at the position or near it and rotated to the heading
   (`00440d80`).
3. The entry number goes back to 0.

An event that asks for the change can name a switch of the new segment (`00603c1c`). Once
the player is there the game gives that switch and its ring the position asked for, writes
its flag and has the triggers that follow the flag take that for a change (`00454a20`).
The game changes segment when the segment asked for (`006a33d4`) is not the one it is in
(`006a33cc`), which the main loop looks at every frame (`004449a0`). No trigger of either
release asks for the segment that it is in.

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
dltool import <game-dir> <out-dir>        # writes segments.odl among others
dltool segments <out-dir>/segments.odl    # every segment, the fog colours and the daylight
```

The importer does not look for the table in the loader's code. It runs the loader:

1. It finds the loader as the routine that pushes the string `LOAD SEGMENT: %d START`, and
   the segment number as the last global that routine loads before pushing it.
2. For each segment number from 0 to 63 it writes the number into that global and runs the
   loader in the importer's x86 interpreter with every call replaced: the routine that was
   called does not run, the interpreter takes its arguments off the stack as that routine
   would have, and answers −1. To the loader that answer is a container that was allocated
   and a segment without saved objects.
3. A call to the routine that pushes `%s.bsp` is a level being read, and one to the routine
   that pushes `%s.BOL` an object file. The importer notes their arguments.
4. A call that passes the string `LOAD SEGMENT: %d TERRAIN BEGIN` makes the segment terrain.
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

The [random encounters](#the-random-encounters) are stored by the loader itself, so the
importer notes every store of four bytes that a run makes outside the stack. The flag and
the numbers are where a store of 0 or 1 is followed at once by four stores of numbers from
1000 to 1000000 to four globals in a row. A segment's are the last that its run stores
there.

The arrivals come from a second pass, which runs the arrival routine itself with nothing
replaced:

8. The arrival routine is the one routine the loader calls without arguments that, up to
   its first `RET`, loads the segment number and jumps through a table. The entry number is
   the other global it loads there.
9. The level reader files every level it reads in a table, which is the address in its one
   instruction of the form `[register × 4 + address]`. The importer points the entry of each
   level at an unmapped address of its own.
10. For each segment with terrain or levels, the importer runs the routine with the entry
    numbers 0 to 255. When the routine reads unmapped memory, the address tells which level
    it reads and the offset of the origin in a level. The importer puts the origin of that
    level of the segment there, from the level reader's arguments, and starts again. The
    sums are turned into integers by the C runtime's own routine, which the interpreter runs
    like any other: it keeps the control word that says how to round.
11. Which global holds what shows in a run with three numbers far apart for an origin: the
    three globals that come out near them are x, y and z, in that order. The heading is the
    one other global that any run sets to something other than 0.
12. The arrival for entry number 255 is the segment's own. The numbers that give another
    one are kept as its entries.

The colours of the fog come from a third pass, which runs the colour routine:

13. The global of the colour rule is the one that, in every run of the loader, last had the
    number stored to it that the loader then hands to the fog routine. The colour routine is
    the one routine the loader calls without arguments that loads that global.
14. No renderer is there when the routine runs. The pointers that lead to it read as zero,
    so the call of its method names no routine of the executable. The importer takes that
    call for `SetRenderState`: the second argument has to be 34, the fog colour, and the
    third is the colour.
15. The importer runs the routine with the rule numbers 0 to 255 and notes the routines it
    calls. The daylight routine is the one of them that picks from a table with a register
    and loads a single global, which is the hour. The minutes and seconds are 0 in the
    executable as it is loaded, so the routine, run for each hour from 0 to 23, leaves the
    table's number for that hour on the floating-point stack.
16. Each rule number is then run twice more, with the daylight routine replaced by one that
    answers 0 and by one that answers 1: the night colour and the day colour. Number 255
    stands for a number without a rule. The table ends with the last rule that a segment
    or a level goes by or that gives another colour than number 255.

The settings of single levels come from a fourth pass, which runs the frame routine:

17. The frame routine calls the colour routine. So do the loader and a part of the fog
    routine. The importer leaves out the calls that lie between the loader's entry and the
    last call the loader made in any run. Around each call that is left it looks for the
    routine it belongs to: of the addresses up to 8192 bytes before it that some instruction
    calls, and from which the segment number is loaded before a `RET`, the first from which
    a run arrives at that call. There has to be exactly one such routine.
18. A run has every call replaced, as for the loader, and each answers the level number,
    which is what the routine that looks up the level under the player would answer. The
    first page of memory is mapped, as the routine looks at the player's position through
    a pointer that nothing has set. The run ends at the call of the colour routine.
19. The importer runs the routine for each level of each segment. A call of the view
    distance routine, or of a routine that it calls with one number, sets the view
    distance. A call of a routine that the fog routine hands its five numbers on to sets
    the fog, and a store to the global of the colour rule sets the rule. A call of the fog
    routine itself sets both, as it does for the loader.
20. What a run sets replaces the segment's own settings on that level. A level whose
    settings come out as the segment's has none of its own.

The importer refuses:

- levels that use arguments 5 to 7 or 10, which no shipped segment does and whose reading
  above is therefore untested, and a level without exactly one object file;
- a segment that sets the fog or the view distance more or less than once, or the water
  texture more than once, a fog whose opacity is not 255 or whose fifth number is not 1,
  and a range that does not start at 0 or more and end past its start;
- a segment with levels and no settings;
- a loader whose runs show no such stores of the random encounters, or show them at more
  than one place;
- a loader in which the arrival routine, the entry number, the three globals of the position
  or the one of the heading cannot be told in the way above;
- a segment whose arrival reads unmapped memory that is not the origin of one of its own
  levels, sets a part of the position and the heading only, or sets a heading of 1024 or
  more;
- a loader in which the global of the colour rule or the colour routine cannot be told in
  the way above, and a segment that goes by rule 255;
- a colour routine that sets another render state than the fog colour or none at all, that
  calls no routine or more than one that could give the daylight, or whose colours the
  daylight does not change, and a daylight outside 0 to 1;
- an executable in which step 17 finds no frame routine or more than one;
- a level on which the frame routine sets two view distances, the fog more than once, a fog
  that is not opaque or whose fifth number is not 1, colour rule 255 or numbers that a
  segment's settings could not have, or on which it does not come to the colour routine.

| Module | Role |
|---|---|
| `engine/importer` (`odl::importer`) | `extract_segment_table`, over `X86Machine` and `x86_read_routine` |
| `engine/data` (`odl::data`) | Reads the imported file: `SegmentTable`, `Segment`, `SegmentSettings`, `SegmentEncounters`, `SegmentLevel`, `SegmentArrival`, `SegmentEntry`, `FogColour` |

`Segment::settings_on` gives the settings for the level the player is on. `FogColour::at`
gives the colour of a rule for a daylight, rounded to the nearest integer as the Steam
release does, and `SegmentTable::daylight_at` the daylight at a time of the day.

### The imported file

`segments.odl` is little-endian: a 28-byte header, 64 segments in order of their number,
then the colours of the fog and the daylight.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLS` |
| 0x04 | u32 | Format version, 6. A file of another version is imported again |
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
| u8 | 1 where the game starts [random encounters](#the-random-encounters), else 0 |
| i32 × 4 | Their four numbers |

Then comes a u8 level count, at most 15, and the levels. A segment with levels has
settings, and a terrain segment has no levels.

| Type | Meaning |
|---|---|
| u8, chars | Length and text of the level name: letters, digits and `_`, 1 to 31 of them |
| u8, chars | The same for the name of the object file |
| i32 × 2 | x and z of the origin, in cells |
| i32 × 2 | x and z of the footprint's lowest corner, relative to the origin |
| i32 × 2 | Width and depth of the footprint, above 0 |
| u8 | 1 when the level has settings of its own, else 0 |
| f32, u8, f32 × 4 | Only then: the view distance, the colour rule and the two ranges of the fog, as in the segment's settings. The water texture is the segment's |

After the levels comes the segment's own arrival, when the flags say it has one. A segment
with settings then has a u8 count of entries and the entries, in ascending order of their
number; each is a u8 entry number and an arrival.

| Type | Meaning |
|---|---|
| i32 × 3 | x, y and z of the arrival, in world units |
| u16 | Heading, below 1024 |

The player arrives by the entry that has the game's entry number, or else at the segment's
own arrival, or else stays where it was.

After the last segment:

| Type | Meaning |
|---|---|
| u8 | Count of colour rules, at most 255. Every segment's colour rule is below it |
| u8 × 6 per rule | Red, green and blue of the night colour, then of the day colour |
| f32 × 24 | Daylight at each full hour from 0 to 23, from 0 to 1 |

Names are spelled as in the executable; the files on disk are not always. The file is
original data: it belongs in the user's data folder and never in the repository.

## Open points

- The mist of the Steam release's segment 1, which the engine does not have.
- Of the random encounters: the tables of the executable that the creatures are spawned from
  (`00615028`, `006154c8`, `00615ef0`) and the routine that spawns them (`00464540`), and how
  the Steam release rests at a fire.
- The Steam release's fog after a change of its [view
  distance](../configuration.md#the-view-distance-of-the-steam-release). Its frame routine
  (`00453d80`) compares the distance in tiles with the one it saw last, and on a change
  sets the fog again (`0044deb0`): the loader's two starts, an end of 100 times the tiles
  and Direct3D's end at the far plane, which is 1,024 times the tiles. A segment loaded
  after one with another distance so gets 6400 and 65536 with 64 tiles, 4800 and 49152 with
  48, 5200 and 53248 with 52, in place of the 6552 and 82178 that its loader passed; one
  loaded after a segment with the same distance keeps the loader's. The table above has the
  loader's numbers. Which of the two the game shows where was not worked out, and the
  engine draws the loader's.
- What the fifth number of the fog is for. Apart from the loader, only a routine that
  changes the five numbers step by step touches it (1.5C `0049ca10`).
- How the overworld segments 0 to 3 are built, and the objects placed on the terrain.
- What the entry numbers 1 to 44 of segment 0 were for, and whether anything in the Steam
  release sets one.
- How player characters are spread around the arrival (1.5C `00440d80`), and which
  direction a heading of 0 faces.
- The height of an arrival on the terrain, which is 0 for every entry.
- The second box of a level and arguments 5 to 7 and 10 of the level reader, which no
  shipped segment uses.
