# Overworld terrain

The outdoor world is one square of terrain kept in five files that the game reads a block at
a time:

| File | Holds | Reader |
|---|---|---|
| `TERRDATA.GRD` | The heightmap: the height of the ground, the height of the water and the shade at every grid point | `TerrainGridHeader`, `TerrainGrid` |
| `TERRDATA.QAD` | A quadtree over each block: level of detail, and for each tile its texture, water and road | `TerrainQuadHeader`, `TerrainQuadtree` |
| `TERRDATA.TEX` | The ground textures | `TerrainTextureIndex`, `TerrainTexture` |
| `TERRDATA.OBJ` | The trees, rocks and plants of each block | `TerrainObjectIndex`, `TerrainObject` |
| `TERRDATA.LST` | The props, items and monsters placed by hand | `TerrainPlacement` |

They lie in the game's folder in the Collector's Edition and in `Spoke0/` in the Steam
release, whose executable builds the path as `Spoke%d/%s`. `TerrainFiles` finds the folder
and reads single blocks from it.

The game also reads `roadway/roadway.al8`, 14 frames of 256 × 256 pixels with the pieces of
road, and `terrmap/RGBBUMPMAP.BMP`, 64 × 64 8-bit pixels whose values give the ground [a
grain of colour](../systems/terrain-drawing.md#the-colour-of-the-ground). Both lie in the
game's folder in either release. The other files that look like terrain are
[not read](#files-the-game-does-not-read).

How the game draws all of it is in
[terrain-drawing.md](../systems/terrain-drawing.md).

Both releases have the same layouts and the same file sizes for `.GRD` and `.QAD`. Their
contents differ: the heights differ throughout, by up to 25,755 units, and the Steam release
has fewer textures and more objects. The tiles of water, of road and of fixed detail are the
same.

## Units and axes

- Y is up. The world is 2,097,152 world units on a side along X and Z, from 0. World units
  are those of the [levels](level.md#units-and-axes).
- The world is 16 × 16 **blocks**. Block `b` lies at column `b % 16` along X and row
  `b / 16` along Z.
- A block is 128 × 128 **cells** of 1024 units, so a block is 131,072 units on a side.
- A **tile** is 2 × 2 cells. It is the unit of texture, water and road, and the smallest
  node of the quadtree. A block has 64 × 64 tiles.
- Angles count 1024 to a full turn.
- Drawn with X to the right and Z upwards, the terrain matches the image
  `maps/WorldMap.bmp`, the map the game shows the player.

The game keeps a window of 4 × 4 blocks around the player in memory.

## Heights: `TERRDATA.GRD`

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Offset of block 0: 24 |
| 4 | u32 | Blocks along X: 16 |
| 8 | u32 | Blocks along Z: 16 |
| 12 | u32 | Cells along a block's side: 128 |
| 16 | f32 | The lowest height in the file |
| 20 | f32 | The highest height in the file |
| 24 | 256 blocks | 166,410 bytes each |

The heights span −45,792.48 to 68,184.77 in the Collector's Edition and −48,748.01 to
66,014.94 in the Steam release.

A block is 129 × 129 grid points of 10 bytes, in rows along X: point (x, z) is at index
`z × 129 + x`. The last row and the last column repeat the first of the next block.

| Offset | Type | Meaning |
|---|---|---|
| 0 | f32 | Height of the ground |
| 4 | f32 | Height of the water's surface, see [water](#water) |
| 8 | u8 | Shade of the ground, 65 to 224 |
| 9 | u8 | 0. In memory the game keeps the [light of light sources](../systems/terrain-drawing.md#lights) here |

The file is 24 + 256 × 166,410 = 42,600,984 bytes.

## Quadtree and tiles: `TERRDATA.QAD`

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Offset of block 0: 20 |
| 4 | u32 | Blocks along X: 16 |
| 8 | u32 | Blocks along Z: 16 |
| 12 | u32 | Cells along a block's side: 128 |
| 16 | u32 | Nodes in a block: 5461 |
| 20 | 256 blocks | 109,220 bytes each |

A block holds seven levels of nodes one after the other, the finest first. Level 0 is the
64 × 64 tiles, level 1 has 32 × 32 nodes of four tiles each, and so on up to level 6, the
one node that spans the block: 4096 + 1024 + 256 + 64 + 16 + 4 + 1 = 5461. Within a level
the nodes are in rows along X: node (x, z) of a level with `n` nodes to a side is at index
`z × n + x`.

A node is 20 bytes:

| Offset | Type | Meaning |
|---|---|---|
| 0 | f32 | [Roughness](#roughness), for the [level of detail](#level-of-detail) |
| 4 | f32 | The highest of the node's own nine points: its corners, the midpoints of its edges and its centre |
| 8 | 4 × u8 | Level 0: the [ground](#ground-numbers) at the tile's corners. Otherwise 0 |
| 12 | u16 | Level 0: index of the tile's texture in `TERRDATA.TEX`. Otherwise 0 |
| 14 | u16 | Level 0: how the texture is oriented, see [orientation](#orientation-of-a-tiles-texture). Otherwise 0 |
| 16 | u16 | Flags |
| 18 | u16 | 0 |

Flags of a tile (level 0):

| Bits | Meaning |
|---|---|
| `0x1000` | Water: the game draws the water's surface over the tile. 97,423 tiles |
| `0x8000` | Road: the game draws a piece of road over the tile. 12,688 tiles |
| `0x00FF` | With road: the piece, a frame of `roadway/roadway.al8`, 0 to 13. The game ignores a road whose piece is 14 or more |
| `0x0300` | With road: 90-degree rotations of the piece |
| `0x2000` | With road: the piece is mirrored |

Flags of a node of level 1:

| Bits | Meaning |
|---|---|
| `0x4000` | The game draws the node as its four tiles however far away it is. 30,909 nodes |

The nodes of levels 2 to 6 have no flags. `TerrainQuadtree::parse` refuses any other bit.

### Level of detail

The game walks a block's quadtree from the root and decides at each node whether to draw it
whole or to go on to its four children. It draws the node whole when

```
(|dx| + |dy| + |dz|) / (points × 8 × max(1, 14 × roughness)) ≥ 1
```

where `dx`, `dy`, `dz` lead from the camera to the ground at the node's centre and `points`
is the number of grid points along the node's side, one more than its cells: 5 for a node of
level 1, 129 for a block. The 14 is in a variable that the set-up of the terrain writes once
(`00536e00`). A rough node is thus subdivided from farther away. A tile is drawn as a
triangle fan of eight triangles around its centre point, with the nine points that also give
its highest height: see [terrain-drawing.md](../systems/terrain-drawing.md#a-tile).

The test is that of Röttger, Heidrich, Slusallek and Seidel, *Real-Time Generation of
Continuous Levels of Detail for Height Fields* (1998), with a minimum resolution of 8 and a
desired resolution of 14.

### Roughness

The roughness is the surface roughness of that method, which the editor computed from the
heights and stored, and which the game reads from the file. It is in world units to a grid
point:

1. A node has six height differences: between the middle of each of its four edges and the
   mean of the two corners at that edge's ends, and between its centre and the mean of the
   two corners of each diagonal. Its own roughness is the largest of them, divided by the
   number of grid points along its side: by 3 for a tile, by 129 for a block.
2. A tile has its own roughness.
3. A larger node has the largest of its own roughness and 4/7 of what is kept at five grid
   points: its centre and the middles of its four edges. What is kept at a grid point is the
   largest roughness among the nodes of every finer level that have a corner there. So a
   node takes from its four children, from the eight nodes of their level that lie along its
   edges outside it, and from the smaller nodes that touch those five points.

4/7 is `C / (2 (C − 1))` for the minimum resolution `C` of 8. It keeps two nodes that lie
side by side from being drawn more than one level apart.

The editor computed this over the whole terrain and not block by block: a node at the edge
of a block takes from the nodes of the next block. Computed so from `TERRDATA.GRD`, the
roughness of every one of the 1,398,016 nodes of either release comes out as in
`TERRDATA.QAD`, within 0.002, which is what the rounding of heights of tens of thousands
to 32 bits leaves.

### Ground numbers

A ground number names a kind of ground, and a tile holds one for each of its corners, in the
order (x, z + 2), (x + 2, z + 2), (x + 2, z), (x, z) in cells from the tile's own corner.

Several numbers are variants of one ground. Tiles that share a corner agree on the ground
there, not on the variant:

| Ground | Numbers |
|---|---|
| A | 0, 6, 7 |
| B | 1, 4, 5 |
| C | 2, 3 |
| D | 9, 10, 11 |
| One number each | 8, 12, 16, 17, 18, 19, 20, 21, 22 |

The numbers 13 to 15 and 23 are not used. Each number has a bitmap in `terrtex_tf/`: its
texture in `TERRDATA.TEX` is that bitmap with the colours reduced to 16 bits.

| Number | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 16 | 17 | 18 | 19 | 20 | 21 | 22 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| `terraintextureNN.bmp` | 45 | 50 | 48 | 49 | 51 | 52 | 46 | 47 | 36 | 90 | 91 | 92 | 93 | 97 | 98 | 80 | 81 | 82 | 83 | 84 |

### Orientation of a tile's texture

`TERRDATA.TEX` keeps, for each texture, the ground at the texture's bottom left, bottom
right, top right and top left. A tile's orientation word says how the texture is mapped onto
the tile: bits `0x0003` are the 90-degree rotations, `quarter_turns`, and `0x4000` mirrors
it. With `tile[j]` the tile's ground numbers in their own order and `texture[i]` the
texture's:

```
not mirrored:  texture[i] = tile[(3 + quarter_turns − i) mod 4]
mirrored:      texture[i] = tile[(i + quarter_turns + 2) mod 4]
```

Unrotated and unmirrored, the texture's left is the tile's lower X and its top the higher Z.
`TerrainQuadtree::Tile::ground_of_texture` gives the right-hand side. The texture
coordinates the game makes of the word are in
[terrain-drawing.md](../systems/terrain-drawing.md#texture-coordinates).

The rule holds for 1,048,001 of the 1,048,576 tiles of either release. The other 575 lie in
one line along the edge of the region in the south-west corner (blocks 2, 18, 34, 50, 66 and
80 to 82): their ground numbers name the ground on both sides of the edge, their texture
shows only the region's own.

### Water

A tile with the water flag gets a water quad whose corners are at the water heights of the
grid points at the tile's corners. A point counts as under water when it lies on such a tile
and below the water height there, taken between the four corners.

The flag and the heights are separate data. In the Collector's Edition the water lies above
the ground at a corner of 86,819 of the 97,423 marked tiles; on the others it lies below the
ground, by a fraction of a unit to several thousand. 2,857 tiles without the flag have a
water height above the ground at a corner; the game draws no water there. How a water quad
is drawn is in [terrain-drawing.md](../systems/terrain-drawing.md#water).

## Textures: `TERRDATA.TEX`

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Number of textures: 674 in the Collector's Edition, 659 in the Steam release |
| 4 | 2560 × 4 × u8 | The ground numbers of each texture: the texture's bottom left, bottom right, top right, top left |
| `0x2804` | 2560 × u32 | Offset of each texture |
| `0x5004` | textures | 163,840 bytes each |

The index has room for 2560 textures; unused entries are zero. Texture `i` is at
`0x5004 + i × 163,840`.

A texture is an image of 256 × 256 pixels followed by its mip level of 128 × 128. Pixels are
u16 RGB565, top row first.

A texture whose four numbers are equal shows one ground. The others blend the grounds of
the four corners into one another.

The file is 110,448,644 bytes in the Collector's Edition and 107,991,044 in the Steam
release.

## Scenery: `TERRDATA.OBJ`

| Offset | Type | Meaning |
|---|---|---|
| 0 | 256 × u32 | Offset of each block's first record |
| `0x400` | 256 × u32 | Number of records of each block |
| `0x800` | records | 32 bytes each, block after block |

| Offset | Type | Meaning |
|---|---|---|
| 0 | i16 | Number: a `D6PROP.DAT` record or a sprite kind |
| 2 | u16 | Flags |
| 4 | 3 × f32 | Position in world units |
| 16 | 3 × f32 | Angles about X, Y and Z. Only Y is ever set |
| 28 | f32 | Scale |

| Flag | Meaning |
|---|---|
| `0x01` | A prop: a model, which the prop's [`D6PROP.DAT`](tables/data-tables.md#d6propdat) record names in the [model table](tables/model-table.md). The scale multiplies the model's own |
| `0x02` | Without `0x01`: a sprite, a billboard that turns to face the camera |
| `0x04` | Set on every prop of 19 kinds and on nothing else: the larger trees (16, 18, 21 to 23, 60, 65 to 70, 73 and 74), the volcano (507) and the spires of rock (508 to 511). 12,893 props of the Collector's Edition and 7,129 of the Steam release. Neither release reads it: the routine that makes a block's objects tests `0x01` and `0x02` and nothing else of the word |

Every record lies inside its block. A height of 0 stands for the ground at that position:
the game puts the object on the terrain. All sprites and half of the props have it. The
other props have a height below the ground at their position: by 128 units at least, about a
thousand as a rule, and tens of thousands for some of the numbers 508 to 511. A kind of prop
is of one sort or the other throughout; see
[terrain-drawing.md](../systems/terrain-drawing.md#a-prop) for what the game makes of a
prop.

Sprites are the ground cover: grass, scrub and flowers. Their kinds are a table inside the
executable that gives the texture and the size of each; see
[sprite-kinds.md](tables/sprite-kinds.md). The terrain uses the kinds 6, 8 to 14 and 24 to 28.
Trees and rocks are props. The leaves of a tree are sprites again, which the game draws at
bones of the tree's model: see [model-table.md](tables/model-table.md#leaves).

| | Collector's Edition | Steam |
|---|---|---|
| Props | 37,973 | 32,040 |
| Props with a height of their own | 18,751 | 14,388 |
| Scale of props | 0.5 to 1.49 | 0.5 to 2.48 |
| Sprites | 1,010,990 | 1,147,148 |
| Scale of sprites | 0.41 to 1 | 0.27 to 0.99 |
| Most records in a block | 12,235 | 15,103 |
| File size | 33,568,864 | 37,736,064 |

## Placed objects: `TERRDATA.LST`

A u32 count, 910 in both releases, then that many records of 52 bytes:

| Offset | Type | Meaning |
|---|---|---|
| 0 | i32 | Kind: 1 prop, 2 item, 3 monster |
| 4 | i32 | −1. In memory, the handle of the object while it exists |
| 8 | i32 | Id, counted from 1. The game keeps the object's handle in a table under it |
| 12 | i32 | Number: a `D6PROP.DAT` record, an item, or a `D6MONS.DAT` record |
| 16 | u16 | Monsters: the instance number, the second option of a level's monster record. 0 to 6 |
| 18 | u16 | Flags, below |
| 20 | i32 | Monsters: [spawn flags](../systems/monsters-and-items.md#a-monster). 0, 1, 4, 5, 8, 9 or 12 |
| 24 | 3 × f32 | Position in world units. A height of 0 stands for the ground's, as in `TERRDATA.OBJ`: 48 monsters have it, and no prop or item |
| 36 | 3 × f32 | Angles about X, Y and Z |
| 48 | i32 | −1. In a saved game, where the state of the object is kept |

| Flag | Meaning |
|---|---|
| `0x01` | The object exists. Set on every record |
| `0x10` | The object is gone: the game does not make it. Never set in the file |
| `0x02`, `0x04`, `0x08`, `0x20` | On a monster, set the monster's flags `0x4000000`, `0x8000000`, `0x10000000` and `0x10000`. The file has `0x20` on all 95 monsters and `0x02` on four of them |

There are 809 props, 6 items and 95 monsters. The game makes the objects of a block when it
has loaded the block (`00530c70`): those of the list whose x and z lie from the block's
corner up to the next block's, 131,072 units on. A saved game keeps its own copy of the
list for each segment as `D6SEGnn.LST`, with a `D6SEGnn.NFO` beside it; without one the
game reads `TERRDATA.LST`.

The `.NFO` has the state of each object, which the value at offset 48 finds. In 1.5C it is
written when the block of the object is unloaded (`005310e0`) and into a saved game
(`00531460`). A monster is kept whole (`00539930`, read by `0053a2b0`), with the state of its
script (`00538c70`); a prop by `00538450`, read by `00538780`. One that was opened or broken
shows that at once when it is made again (`0053b3e0`). A monster with one of the flags `0x02`,
`0x04` and `0x08` that is dead, or that lacks `0x20`, is struck off the list for good
(`00530520`). Steam's `00562d70` makes the same two tests; its other routines were not read.

The props are the towns and what stands in them: walls, gates, houses, bridges and tents,
and the chests, tables, signs and lanterns in and around them, 209 kinds in 124 of the 256
blocks. A prop is made by the routine that makes a prop of the scenery and of a level, by
all three of its angles and at the scale of its model: see
[terrain-drawing.md](../systems/terrain-drawing.md#what-is-placed-by-hand). Five props are
tilted.

A monster is spawned by the routine that spawns a level's (`00510720` calls `0049c220`), which
takes the two options as it takes a level's [monster options](level.md#objects-bol). 56 of
the 95 are set down on the ground, 36 stay at the height they are stored at, on what is
built there or in it, two of them under the ground, and 3 are spawned unseen. They are of 37
body types and are placed on 38 blocks.

An item is made by the routine that makes a level's too (`00510660` calls `0050e1b0`), with
flags that the code gives it and not the file: see
[monsters-and-items.md](../systems/monsters-and-items.md#an-item). The six items lie as
four models.

## Files the game does not read

Neither executable contains the names of these files, nor does any library that ships with
either release. The Steam executable makes the path of a file in `Spoke0/` in one routine
alone (`004471d0`), and its nine calls ask for the five files of the terrain and no other.

- `TERRDATA.TOB`: the placed objects as the editor kept them, [below](#terrdatatob).
- `TERRDATA.NFO`: 13,828 bytes, its own size as a u32 and then zeros. The same in both
  releases.
- `terrobj.log`: the editor's list of placed objects, text.
- `ROADBRID.DAT`: text. Only the Collector's Edition ships it.
- `terrmap/RoadMap1024*.bmp`, `roadway/nroadNN.bmp`, `terrtex_tf/` and `terrtex_blend/`:
  what the editor built the textures and the roads from.
- `Spoke0/TERRGRID.RAW` of the Steam release: 2049 × 2049 f32 from −21,808.6 to 19,369.8,
  one for each grid point of the terrain, in the order of the blocks' rows. It is fractal
  noise. Drawn as an image it is clouds, with no coast, valley or road of the map in it, and
  its steps grow with distance as those of such noise do: 195 units between neighbours, 5,600
  over 512 cells. The heights of the Steam release carry some of it: what they vary by within
  16 to 128 cells has a correlation of 0.25 to 0.31 with what the noise varies by there,
  against 0.01 to 0.07 for the Collector's Edition's. So it is likely what the Steam
  release's terrain was roughened with. Its heights are not the Collector's Edition's plus a
  share of the noise, though: block by block the two together account for 59% of the steps
  of its heights at the median, and the Collector's Edition's alone for 53%.
- `Spoke0/TREELIST.DAT` of the Steam release: a u32 count of 1,207,771, then the 32-byte
  records of `TERRDATA.OBJ`.

### `TERRDATA.TOB`

A u32 count of 911, then that many records of 120 bytes. The last is a terminator, with an
id and a second field of −1 and zeros after them. The other 910 are the records of
`TERRDATA.LST`, by their ids. The two releases differ in the base height alone.

| Offset | Type | Meaning |
|---|---|---|
| 0 | i32 | Id |
| 4 | i32 | 0 |
| 8 | i32 | Kind: 1 prop, 2 item, 3 monster |
| 12 | i32 | Number |
| 16 | f32 | X in cells: times 1024, the X of the list |
| 20 | f32 | Base height in world units. Not the ground's: 256 units under it as a rule, and up to thousands under or over it. 0 on 55 monsters, 48 of which the list leaves to the ground |
| 24 | f32 | Z in cells |
| 28 | f32 | Lift in world units, −4,158 to 21,568 and 0 on half of the records. The base height and the lift together are the height of the list |
| 32 | 3 × f32 | Angles about X, Y and Z, those of the list |
| 44 | u32 | Flags of the four extents, `0x01` to `0x20`. `0x08` goes with the second extent, `0x04` with the third and `0x20` with the fourth. 0 on 388 records |
| 48 | 4 × 3 × f32 | Four extents, each a number along X, a 0 and a number along Z: 0 to 42 and whole but for some halves, so in cells |
| 96 | i32 | Props: 0, but 2 or 3 on 14 of them |
| 100 | i32 | Monsters: the instance number of the list. Props: 0, but for three |
| 104 | i32 | Monsters: the spawn flags of the list. Props: 0, but 3, 6 or 19 on the same 14 |
| 108 | i32 | Monsters: the id of a prop, on 40 of the 95: on each of the 37 with [spawn flag](../systems/monsters-and-items.md#a-monster) `0x08`, which keeps a monster at the height it is stored at, and on three others. The prop is what the monster stands on or in. Props: 0, but 7 or 20 on 12 of the same 14 |
| 112 | i32 | 0 |
| 116 | i32 | Monsters: the flags of the list without `0x01`. Props and items: the id of another prop, on 535 props and 4 items, and 0 on the others. 44 props name one tree fortress, 37 a tavern |

The 14 props are buildings and bridges of one town, a tavern, two rocks and two campfires.
What their numbers are, and what the editor did within the four extents, cannot be told from
the game: nothing reads the file, and the ground within an extent is not level.

## Where the game loads them

| Routine | 1.5C | Steam |
|---|---|---|
| Opens the five files | `005320b0` | `00563f10` |
| Sets the terrain up | `00536e00` | `00568f60` |
| Reads the header and a block of `.GRD` | `0052f110`, `0052f190` | |
| Reads the header and a block of `.QAD` | `0052f670`, `0052f6d0` | |
| Reads the header and a texture of `.TEX` | `0052edd0`, `0052ef30` | |
| Reads the header of `.OBJ` and makes a block's objects | `00531960`, `00531aa0` | `00563820` for the objects |
| Loads `.LST` and makes a block's objects | `005306b0`, `00530c70` | `005624b0`, `005628d0`; `005635b0` picks the file |
| Decides between a node and its children | `00534470` | |
| Draws a tile | `00535300` | |
| Makes a vertex of a grid point | `00536760` | `00566cb0` |
| Gives a texture by its index | `0052efb0` | `00560d00` |
| Loads `terrmap/RGBBUMPMAP.BMP` | `0052f0b0` | `00560ff0` |
| Gives the water height at a position | `00533d50` | |
| Makes a prop of the scenery, a sprite | `005111f0`, `005114f0` | |
| Makes a placed prop, item, monster | `005110f0`, `00510660`, `00510720` | |
| Keeps a placed prop with a large bounding sphere | `00530290` | |

## Tools

- `dltool terrain <game-dir>` prints the size of the terrain, counts its water, roads,
  props and sprites and lists the placed objects.
- `dltool terrainmap <game-dir> <out.tga>` draws the terrain from above, one pixel for each
  tile, 1024 × 1024, north up: each tile in the average colour of its texture and the shade
  of its centre, with water and roads tinted.

## Open points

These stay open, since no routine of the game reads the two files:

- What the editor did within the four extents of a record of
  [`TERRDATA.TOB`](#terrdatatob).
- How the heights of the Steam release were made, if of the Collector's Edition's and the
  noise of `TERRGRID.RAW`.

The Steam release's routines for the heights, the quadtree and the textures were not read:
its files have the layouts of the Collector's Edition's.
