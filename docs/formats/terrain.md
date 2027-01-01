# Overworld terrain

The outdoor world is one square of terrain. It is kept in five files, which the game reads a block at a time:

| File | Holds | Reader |
|---|---|---|
| `TERRDATA.GRD` | The heightmap: the height of the ground, the height of the water and the shade at every grid point | `TerrainGridHeader`, `TerrainGrid` |
| `TERRDATA.QAD` | A quadtree over each block: level of detail, and for each tile its texture, water and road | `TerrainQuadHeader`, `TerrainQuadtree` |
| `TERRDATA.TEX` | The ground textures | `TerrainTextureIndex`, `TerrainTexture` |
| `TERRDATA.OBJ` | The trees, rocks and plants of each block | `TerrainObjectIndex`, `TerrainObject` |
| `TERRDATA.LST` | The props, items and monsters placed by hand | `TerrainPlacement` |

The five files lie in the game's folder in the Collector's Edition, and in `Spoke0/` in Steam, whose executable builds
the path as `Spoke%d/%s`. `TerrainFiles` finds the folder and reads single blocks from the files.

The game also reads two other files, which lie in the game's folder in both versions:

- `roadway/roadway.al8`: 14 frames of 256 × 256 pixels with the pieces of road.
- `terrmap/RGBBUMPMAP.BMP`: 64 × 64 8-bit pixels. Their values give the ground
  [a grain of colour](../systems/terrain-drawing.md#the-colour-of-the-ground).

The other files that look like terrain are [not read](#files-the-game-does-not-read).

[terrain-drawing.md](../systems/terrain-drawing.md) describes how the game draws all of this.

Both versions have the same layouts, and the same file sizes for `.GRD` and `.QAD`. The contents differ: the heights
differ throughout, by up to 25,755 units, and Steam has fewer textures and more objects. The tiles of water, of road and
of fixed detail are the same.

## Units and axes

- Y is up. The world is 2,097,152 world units on a side along X and Z, and starts at 0. World units are the same as
  those of the [levels](level.md#units-and-axes).
- The world is 16 × 16 **blocks**. Block `b` lies at column `b % 16` along X and row
  `b / 16` along Z.
- A block is 128 × 128 **cells** of 1024 units, so a block is 131,072 units on a side.
- A **tile** is 2 × 2 cells. Texture, water and road are set per tile, and a tile is the smallest node of the quadtree.
  A block has 64 × 64 tiles.
- Angles are counted with 1024 to a full turn.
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

The heights range from −45,792.48 to 68,184.77 in the Collector's Edition and from −48,748.01 to 66,014.94 in Steam.

A block is 129 × 129 grid points of 10 bytes each, in rows along X: point (x, z) is at index `z × 129 + x`. The last row
and the last column of a block repeat the first row and column of the next block.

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

A block holds seven levels of nodes, one after the other, the finest level first. Level 0 is the 64 × 64 tiles. Level 1
has 32 × 32 nodes of four tiles each, and so on up to level 6, which is the one node that spans the block: 4096 + 1024 +
256 + 64 + 16 + 4 + 1 = 5461. The nodes of a level are in rows along X: node (x, z) of a level with `n` nodes to a side
is at index `z × n + x`.

A node is 20 bytes:

| Offset | Type | Meaning |
|---|---|---|
| 0 | f32 | [Roughness](#roughness), for the [level of detail](#level-of-detail) |
| 4 | f32 | The greatest height among the node's own nine points: its corners, the midpoints of its edges and its centre |
| 8 | 4 × u8 | Level 0: the [ground](#kinds-of-ground) at the tile's corners. Otherwise 0 |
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

The nodes of levels 2 to 6 have no flags. `TerrainQuadtree::parse` refuses a file with any other bit set.

### Level of detail

To draw a block, the game walks its quadtree from the root. At each node it decides whether to draw the node whole or to
go on to the four children of the node. It draws the node whole when

```
(|dx| + |dy| + |dz|) / (points × 8 × max(1, 14 × roughness)) ≥ 1
```

where `dx`, `dy`, `dz` lead from the camera to the ground at the centre of the node, and `points` is the number of grid
points along a side of the node. That is one more than the number of cells: 5 for a node of level 1, 129 for a block.
The 14 is in a variable that the set-up of the terrain writes once (`00536e00`). So a rough node is subdivided from
farther away.

A tile is drawn as a triangle fan of eight triangles around its centre point. It uses the same nine points that give the
tile its greatest height: see [terrain-drawing.md](../systems/terrain-drawing.md#a-tile).

The test is that of Röttger, Heidrich, Slusallek and Seidel, *Real-Time Generation of
Continuous Levels of Detail for Height Fields* (1998), with a minimum resolution of 8 and a
desired resolution of 14.

### Roughness

The roughness is the surface roughness of that method. The editor computed it from the heights and stored it, and the
game reads it from the file. It is in world units per grid point:

1. A node has six height differences: for each of its four edges, between the middle of the edge and the mean of the two
   corners at the ends of the edge; and for each of its two diagonals, between the centre of the node and the mean of
   the two corners of the diagonal. The node's own roughness is the largest of the six, divided by the number of grid
   points along a side of the node: by 3 for a tile, by 129 for a block.
2. The roughness of a tile is its own roughness.
3. The roughness of a larger node is the largest of these values: its own roughness, and 4/7 of what is kept at five
   grid points, which are its centre and the middles of its four edges. What is kept at a grid point is the largest
   roughness among the nodes of every finer level that have a corner there. So a node takes values from its four
   children, from the eight nodes of their level that lie along its edges outside it, and from the smaller nodes that
   touch those five points.

4/7 is `C / (2 (C − 1))` for the minimum resolution `C` of 8. This factor keeps two nodes that lie side by side from
being drawn more than one level apart.

The editor computed the roughness over the whole terrain and not block by block: a node at the edge of a block takes
values from the nodes of the next block. Computed in this way from `TERRDATA.GRD`, the roughness of every one of the
1,398,016 nodes of either version comes out as it is in `TERRDATA.QAD`, within 0.002. That is the error that is left by
rounding heights of tens of thousands to 32 bits.

### Kinds of ground

A ground number names a kind of ground. A tile holds one ground number for each of its corners, in the order (x, z + 2),
(x + 2, z + 2), (x + 2, z), (x, z), counted in cells from the tile's own corner.

Several numbers are variants of one ground. Tiles that share a corner agree on which ground is there, but not
necessarily on the variant:

| Ground | Numbers |
|---|---|
| A | 0, 6, 7 |
| B | 1, 4, 5 |
| C | 2, 3 |
| D | 9, 10, 11 |
| One number each | 8, 12, 16, 17, 18, 19, 20, 21, 22 |

The numbers 13 to 15 and 23 are not used. Each number has a bitmap in `terrtex_tf/`. The texture of the number in
`TERRDATA.TEX` is that bitmap with the colours reduced to 16 bits.

| Number | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 16 | 17 | 18 | 19 | 20 | 21 | 22 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| `terraintextureNN.bmp` | 45 | 50 | 48 | 49 | 51 | 52 | 46 | 47 | 36 | 90 | 91 | 92 | 93 | 97 | 98 | 80 | 81 | 82 | 83 | 84 |

### Orientation of a tile's texture

For each texture, `TERRDATA.TEX` keeps the ground at the bottom left, bottom right, top right and top left of the
texture. The orientation word of a tile says how the texture is mapped onto the tile: the bits `0x0003` are the number
of 90-degree rotations, `quarter_turns`, and `0x4000` mirrors the texture. In the formulas below, `tile[j]` are the
ground numbers of the tile in their own order, and `texture[i]` are those of the texture:

```
not mirrored:  texture[i] = tile[(3 + quarter_turns − i) mod 4]
mirrored:      texture[i] = tile[(i + quarter_turns + 2) mod 4]
```

When the texture is neither rotated nor mirrored, its left side is at the lower X of the tile and its top at the higher
Z. `TerrainQuadtree::Tile::ground_of_texture` gives the right-hand side of the formulas.
[terrain-drawing.md](../systems/terrain-drawing.md#texture-coordinates) describes the texture coordinates that the game
makes from the orientation word.

The rule holds for 1,048,001 of the 1,048,576 tiles of either version. The other 575 lie in one line along the edge of
the region in the south-west corner (blocks 2, 18, 34, 50, 66 and 80 to 82). Their ground numbers name the ground on
both sides of the edge, but their texture shows only the ground of the region itself.

### Water

A tile with the water flag gets a water quad. The corners of the quad are at the water heights of the grid points at the
corners of the tile. A point counts as under water when it lies on such a tile and below the water height there, which
is interpolated between the four corners.

The flag and the water heights are separate data:

- In the Collector's Edition, 97,423 tiles have the flag. On 86,819 of them the water lies above the ground at a corner.
  On the others it lies below the ground, by a fraction of a unit to several thousand units.
- 2,857 tiles without the flag have a water height above the ground at a corner. The game draws no water there.

[terrain-drawing.md](../systems/terrain-drawing.md#water) describes how a water quad is drawn.

## Textures: `TERRDATA.TEX`

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Number of textures: 674 in the Collector's Edition, 659 in Steam |
| 4 | 2560 × 4 × u8 | The ground numbers of each texture: at the bottom left, bottom right, top right and top left of the texture |
| `0x2804` | 2560 × u32 | Offset of each texture |
| `0x5004` | textures | 163,840 bytes each |

The index has room for 2560 textures; unused entries are zero. Texture `i` is at
`0x5004 + i × 163,840`.

A texture is an image of 256 × 256 pixels followed by its mip level of 128 × 128. Pixels are
u16 RGB565, top row first.

A texture whose four ground numbers are equal shows one ground. The other textures blend the grounds of the four corners
into one another.

The file is 110,448,644 bytes in the Collector's Edition and 107,991,044 in Steam.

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
| `0x01` | A prop, drawn as a model. The [`D6PROP.DAT`](tables/data-tables.md#props-d6propdat) record of the prop names the model in the [model table](tables/model-table.md). The scale multiplies the model's own scale |
| `0x02` | Without `0x01`: a sprite, a billboard that turns to face the camera |
| `0x04` | Set on every prop of 19 kinds and on nothing else: the larger trees (16, 18, 21 to 23, 60, 65 to 70, 73 and 74), the volcano (507) and the spires of rock (508 to 511). That is 12,893 props of the Collector's Edition and 7,129 of Steam. Neither version reads the flag: the routine that makes a block's objects tests `0x01` and `0x02` and nothing else of the word |

Every record lies inside its block. A height of 0 stands for the ground at that position: the game puts the object on
the terrain. All sprites and half of the props have a height of 0.

The stored height of the other props is below the ground at their position: by 128 units at least, by about a thousand
as a rule, and by tens of thousands for some of the numbers 508 to 511. All props of one kind are of the same sort,
either with a height of 0 or with a height of their own. [terrain-drawing.md](../systems/terrain-drawing.md#a-prop)
describes what the game makes of a prop.

Sprites are the ground cover: grass, scrub and flowers. A table inside the executable gives the texture and the size of
each kind of sprite: see [sprite-kinds.md](tables/sprite-kinds.md). The terrain uses the kinds 6, 8 to 14 and 24 to 28.

Trees and rocks are props. The leaves of a tree are sprites again, which the game draws at bones of the tree's model:
see [model-table.md](tables/model-table.md#leaves).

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

The file is a u32 count, 910 in both versions, followed by that many records of 52 bytes:

| Offset | Type | Meaning |
|---|---|---|
| 0 | i32 | Kind: 1 prop, 2 item, 3 monster |
| 4 | i32 | −1. In memory, the handle of the object while it exists |
| 8 | i32 | Id, counted from 1. The game keeps the handle of the object in a table under this id |
| 12 | i32 | Number: a `D6PROP.DAT` record, an item, or a `D6MONS.DAT` record |
| 16 | u16 | Monsters: the instance number, the second option of a level's monster record. 0 to 6 |
| 18 | u16 | Flags, below |
| 20 | i32 | Monsters: [spawn flags](../systems/monsters-and-items.md#a-monster). 0, 1, 4, 5, 8, 9 or 12 |
| 24 | 3 × f32 | Position in world units. A height of 0 stands for the height of the ground, as in `TERRDATA.OBJ`: 48 monsters have it, and no prop or item |
| 36 | 3 × f32 | Angles about X, Y and Z |
| 48 | i32 | −1. In a saved game, it says where the state of the object is kept |

| Flag | Meaning |
|---|---|
| `0x01` | The object exists. Set on every record |
| `0x10` | The object is gone: the game does not make it. Never set in the file |
| `0x02`, `0x04`, `0x08`, `0x20` | On a monster, these set the monster's flags `0x4000000`, `0x8000000`, `0x10000000` and `0x10000`. The file has `0x20` on all 95 monsters and `0x02` on four of them |

There are 809 props, 6 items and 95 monsters. When the game has loaded a block, it makes the objects of the block
(`00530c70`). These are the objects of the list whose x and z lie between the corner of the block and 131,072 units
further on.

A saved game keeps its own copy of the list for each segment as `D6SEGnn.LST`, with a `D6SEGnn.NFO` beside it. Without
such a copy, the game reads `TERRDATA.LST`.

The `.NFO` has the state of each object, and the value at offset 48 of the object's record finds it. In 1.5C a state is
written when the block of the object is unloaded (`005310e0`) and into a saved game (`00531460`).

- A monster is kept whole (`00539930`, read by `0053a2b0`), with the state of its script (`00538c70`).
- A prop is written by `00538450` and read by `00538780`. A prop that was opened or broken shows that at once when it is
  made again (`0053b3e0`).

A monster with one of the flags `0x02`, `0x04` and `0x08` is taken off the list for good if it is dead or if it lacks
the flag `0x20` (`00530520`). Steam makes the same two tests (`00562d70`). Its other routines were not read.

The props are the towns and what stands in them: walls, gates, houses, bridges and tents, and the chests, tables, signs
and lanterns in and around them. They are of 209 kinds and lie in 124 of the 256 blocks. A placed prop is made by the
same routine that makes a prop of the scenery and of a level, with all three of its angles and at the scale of its
model: see [terrain-drawing.md](../systems/terrain-drawing.md#placed-objects). Five props are tilted.

A placed monster is spawned by the routine that spawns the monsters of a level (`00510720` calls `0049c220`). The
routine takes the two options as it takes the [monster options](level.md#objects-bol) of a level. Of the 95 monsters, 56
are set down on the ground, 36 stay at the height they are stored at, on what is built there or in it (two of these are
under the ground), and 3 are spawned unseen. The monsters are of 37 body types and are placed on 38 blocks.

A placed item is also made by the routine that makes the items of a level (`00510660` calls `0050e1b0`), with flags that
the code gives it and not the file: see [monsters-and-items.md](../systems/monsters-and-items.md#an-item). The six items
use four models.

## Files the game does not read

Neither executable contains the names of these files, and neither does any library that ships with either version. The
Steam executable makes the path of a file in `Spoke0/` in only one routine (`004471d0`), and the nine calls of that
routine ask for the five files of the terrain and no other.

- `TERRDATA.TOB`: the placed objects as the editor kept them, [below](#terrdatatob).
- `TERRDATA.NFO`: 13,828 bytes, which are its own size as a u32 and then zeros. The file is the same in both versions.
- `terrobj.log`: the editor's list of placed objects, text.
- `ROADBRID.DAT`: text. Only the Collector's Edition ships it.
- `terrmap/RoadMap1024*.bmp`, `roadway/nroadNN.bmp`, `terrtex_tf/` and `terrtex_blend/`: the sources from which the
  editor built the textures and the roads.
- `Spoke0/TERRGRID.RAW` of Steam: 2049 × 2049 f32 values from −21,808.6 to 19,369.8, one for each grid point of the
  terrain, in the order of the blocks' rows.
  - It is fractal noise. Drawn as an image it looks like clouds, with no coast, valley or road of the map in it. Its
    steps grow with distance as those of fractal noise do: 195 units between neighbours, 5,600 over 512 cells.
  - The heights of Steam carry some of this noise. The variation of the Steam heights within 16 to 128 cells has a
    correlation of 0.25 to 0.31 with the variation of the noise there. For the heights of the Collector's Edition the
    correlation is 0.01 to 0.07. So the terrain of Steam was likely roughened with this noise.
  - The heights of Steam are not simply those of the Collector's Edition plus a share of the noise, though. Taken block
    by block, the two together account for 59% of the steps in the Steam heights at the median, and the heights of the
    Collector's Edition alone account for 53%.
- `Spoke0/TREELIST.DAT` of Steam: a u32 count of 1,207,771, followed by the 32-byte records of `TERRDATA.OBJ`.

### `TERRDATA.TOB`

The file is a u32 count of 911, followed by that many records of 120 bytes. The last record is a terminator, with an id
and a second field of −1 and zeros after them. The other 910 are the records of `TERRDATA.LST`, matched by their ids.
The two versions differ only in the base height.

| Offset | Type | Meaning |
|---|---|---|
| 0 | i32 | Id |
| 4 | i32 | 0 |
| 8 | i32 | Kind: 1 prop, 2 item, 3 monster |
| 12 | i32 | Number |
| 16 | f32 | X in cells. Multiplied by 1024, it is the X of the list |
| 20 | f32 | Base height in world units. This is not the height of the ground: as a rule it is 256 units under the ground, and it can be up to thousands of units under or over it. It is 0 on 55 monsters, 48 of which the list leaves to the ground |
| 24 | f32 | Z in cells |
| 28 | f32 | Lift in world units, −4,158 to 21,568, and 0 on half of the records. The base height and the lift together are the height in the list |
| 32 | 3 × f32 | Angles about X, Y and Z, the same as in the list |
| 44 | u32 | Flags of the four extents, `0x01` to `0x20`. `0x08` goes with the second extent, `0x04` with the third and `0x20` with the fourth. 0 on 388 records |
| 48 | 4 × 3 × f32 | Four extents, each made of a number along X, a 0 and a number along Z. The numbers are 0 to 42 and whole except for some halves, so they are in cells |
| 96 | i32 | Props: 0, but 2 or 3 on 14 of them |
| 100 | i32 | Monsters: the instance number, as in the list. Props: 0, except on three |
| 104 | i32 | Monsters: the spawn flags, as in the list. Props: 0, except 3, 6 or 19 on the same 14 |
| 108 | i32 | Monsters: the id of a prop that the monster stands on or in. 40 of the 95 monsters have one: each of the 37 with [spawn flag](../systems/monsters-and-items.md#a-monster) `0x08`, which keeps a monster at the height it is stored at, and three others. Props: 0, except 7 or 20 on 12 of the same 14 |
| 112 | i32 | 0 |
| 116 | i32 | Monsters: the flags of the list without `0x01`. Props and items: the id of another prop, on 535 props and 4 items, and 0 on the others. 44 props name one tree fortress, 37 a tavern |

The 14 props are buildings and bridges of one town, a tavern, two rocks and two campfires. The game does not tell what
their numbers are, or what the editor did within the four extents: nothing reads the file, and the ground within an
extent is not level.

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
| Makes a prop of the scenery, makes a sprite | `005111f0`, `005114f0` | |
| Makes a placed prop, item, monster | `005110f0`, `00510660`, `00510720` | |
| Keeps a placed prop with a large bounding sphere | `00530290` | |

## Tools

- `dltool terrain <game-dir>` prints the size of the terrain, counts its water, roads,
  props and sprites and lists the placed objects.
- `dltool terrainmap <game-dir> <out.tga>` draws the terrain from above as an image of 1024 × 1024 pixels, north up,
  with one pixel for each tile. Each tile has the average colour of its texture and the shade of its centre, and water
  and roads are tinted.

## Open points

These points stay open, since no routine of the game reads the two files:

- What the editor did within the four extents of a record of [`TERRDATA.TOB`](#terrdatatob).
- How the heights of Steam were made, if they were made from those of the Collector's Edition and the noise of
  `TERRGRID.RAW`.

The routines of Steam for the heights, the quadtree and the textures were not read. The files of Steam have the same
layouts as those of the Collector's Edition.
