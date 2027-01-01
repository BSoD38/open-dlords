# Level files

A level is a set of files in the install root that share one stem, for example `Inn21.bsp`, `Inn21.twd` and `Inn21.lf`.
The game ignores case in file names: the installs mix `crypt32.bsp` with `Crypt32.twd`.

The Collector's Edition has 40 levels. Steam has the same 40, plus `bsp_blank` and `camtestA01`. All files of the 40
shared levels are byte-identical in both versions except `interior_weaponshop11.bol`, in which one monster is placed
elsewhere.

| Files | Contents | Largest | Reader |
|---|---|---|---|
| `.bsp` | Geometry, collision, visibility, entities | 11.2 MiB | `LevelBsp` |
| `.twd` | Wall textures | 17.3 MiB | `LevelTextures` |
| `.lf`, `.ls` | Lightmap rectangle of each face, and the samples | 1.5 and 2.9 MiB | `LevelLightmaps` |
| `.lgt`, `.rgb`, `.int` | Point lights: position, colour, intensity | 16 KiB | `LevelLights` |
| `.nvs`, `.l2n` | Waypoint graph, and the waypoint of each BSP leaf | 26 and 59 KiB | `LevelNavigation` |
| `.bol` | Props, monsters and items placed in the level | 25 KiB | `LevelObjects` |
| `.lfs`, `.lss`, `.db` | Not read by the game, see [below](#files-the-game-does-not-read) | | none |

Each reader checks every reference that it can check on its own (indices, offsets, counts) and throws `FormatError` on a
file that breaks one. The readers parse all 82 levels of both installs.

The scene tables (`D6BOUNnn.DAT` and the like) belong to a segment, not to a level: see
[scene-tables.md](tables/scene-tables.md). [level-drawing.md](../systems/level-drawing.md) describes how the game draws
what the level files hold.

The segment that loads a level decides where the level is placed in the world and which `.bol` file it gets: see
[segment-table.md](tables/segment-table.md).

## Units and axes

- Y is up. Floors are planes whose normal points along Y.
- Lengths in `.bsp`, `.lgt` and `.nvs` are in level units. To get a position in the world, the game multiplies them by
  16, which gives world units (`world_units_per_level_unit`), and then adds the level's origin in the world.
- Positions in `.bol` are already in world units, measured from the level's origin.
- Angles in `.bol` are counted with 1024 to a full turn.

## Geometry: `.bsp`

The layout is that of Quake's BSP, with these differences: the 16-bit indices are widened to 32 bits, a few fields are
added, and the texture and lighting lumps are used for other things.

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Version, 28 |
| 4 | 15 × (u32 offset, u32 length) | The lumps, in the order below |

| Lump | Contents | Record size |
|---|---|---|
| 0 | Entities, as text | |
| 1 | Planes | 20 |
| 2 | Empty in every level (Quake keeps textures here) | |
| 3 | Vertices: 3 floats | 12 |
| 4 | Visibility | |
| 5 | Nodes | 32 |
| 6 | Texture info | 52 |
| 7 | Faces | 26 |
| 8 | One u16 per surface edge (Quake keeps lighting here), see [open points](#open-points) | 2 |
| 9 | Clip nodes | 12 |
| 10 | Leaves | 32 |
| 11 | Mark surfaces: u32 face indices, listed per leaf | 4 |
| 12 | Edges: two u32 vertex indices | 8 |
| 13 | Surface edges: i32 | 4 |
| 14 | Models | 68 |

The game refuses a level with 39,999 nodes or more, or with 79,999 faces or more. The largest shipped level, `moors79`,
has 32,899 nodes and 63,924 faces.

### Plane

| Offset | Type | Meaning |
|---|---|---|
| 0 | 3 floats | Normal |
| 12 | float | Distance from the origin along the normal |
| 16 | i32 | Type: 0, 1, 2 when the normal is exactly the X, Y or Z axis; 3, 4, 5 when it is mostly along X, Y or Z. Ties go to X, then Y |

### Node

| Offset | Type | Meaning |
|---|---|---|
| 0 | i32 | Plane |
| 4 | 2 × i32 | Children: first the side the plane's normal points to, then the other. A negative child `c` is leaf `-(c + 1)` |
| 12 | 3 × i16 | Bounding box minimum |
| 18 | 3 × i16 | Bounding box maximum |
| 24 | u32 | First face |
| 28 | u32 | Number of faces |

### Texture info

| Offset | Type | Meaning |
|---|---|---|
| 0 | 4 floats | S axis `a, b, c` and offset `d`: with `p` a position relative to the anchor, texture s = 4 · (p.x·a + p.y·b + p.z·c) + d, in texels |
| 16 | 4 floats | T axis and offset, likewise |
| 32 | 3 floats | Anchor: a point on the plane of the faces that use this record. The texture is measured from this point, and so are the `.lfs` lightmaps, see [below](#files-the-game-does-not-read) |
| 44 | i32 | Texture, see below |
| 48 | u32 | 0 in every level. The game uses it as a scratch mark while it binds textures |

The texture field is −1 for a face without a texture (315 records), and the game does not draw such a face. Otherwise
the low 12 bits of the field are the index of a texture in the level's `.twd`. Dividing s and t by the size of the
texture gives the texture coordinates, with t counted from the top of the texture. As a rule the axes are 0.5 long,
which gives two texels to a level unit, and the offsets are whole numbers.
[level-drawing.md](../systems/level-drawing.md#texture-coordinates) has the rule as the game computes it and how it was
checked on the files. `odl::level::texture_coordinates` applies the rule.

The higher bits of the texture field are flags:

| Bit | Seen on | What the game does |
|---|---|---|
| `0x1000`, `0x4000`, `0x10000` | `0x1000` on 3 records: hot coals and mercury in `moors79`, rubble in `oldkeep79` | The game clears these bits when it loads the level. The faces with `0x1000` lie on the [leaves of contents −4](#leaf) |
| `0x2000`, `0x8000` | `0x8000` on 58 records: water, lava, `grey` and a few others | The game skips the face when it binds textures, and does not draw it as a wall. A face with `0x8000` and a side field of 0 makes [a water surface](../systems/level-drawing.md#water), which does not show the texture that the record names. Such faces come in pairs on the same vertices, one face for each side |
| `0x20000` | 20 records: stained-glass windows and `bluishstonelght` | The texture is [stretched](../systems/level-drawing.md#stretched-textures): the longer the texture's axes are, the larger the texture is laid |

### Face

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Plane |
| 4 | u16 | Side: 1 when the face faces against the plane's normal |
| 6 | u32 | First surface edge |
| 10 | u32 | Number of surface edges |
| 14 | u32 | Texture info |
| 18 | 4 × u8 | Quake's light styles; 255 everywhere |
| 22 | i32 | Quake's lightmap offset; −1 everywhere. Lighting is in `.lf` and `.ls` |

The surface edges of a face give its vertices in order. A surface edge `e` ≥ 0 gives the first vertex of edge `e`. A
negative surface edge gives the second vertex of edge `−e`. A face has 3 to 28 vertices, wound clockwise as seen from
the front of the face.

After loading a level, the game computes one bit for each vertex of each face, from the cross product of the two edges
that meet at the vertex. The bit appears to tell real corners from vertices that lie collinear on a straight edge.

### Clip node

| Offset | Type | Meaning |
|---|---|---|
| 0 | i32 | Plane |
| 4 | 2 × i32 | Children. A negative child is the contents on that side: −1 open, −2 solid |

### Leaf

| Offset | Type | Meaning |
|---|---|---|
| 0 | i32 | Contents: −1 open, −2 solid, −3 water, −4 see below, −5 lava |
| 4 | i32 | Offset of the leaf's visibility data in lump 4, or −1 |
| 8 | 3 × i16 | Bounding box minimum |
| 14 | 3 × i16 | Bounding box maximum |
| 20 | u32 | First mark surface |
| 24 | u32 | Number of mark surfaces |
| 28 | 4 × u8 | See [open points](#open-points) |

Leaf 0 is the only solid leaf. Every solid side of a node points to it, and every other leaf is the child of exactly one
node. 2,877 leaves have contents −3, 11 have −4 and none has −5.

The game can ask what the contents at a point are (`00405470`, Steam `00407c90`). It knows two liquids: −3 is water and
−5 is lava. No level has a leaf of lava. Two levels have lava, `dungc193` and `KhadsChamber34`. Their lava lies in
leaves of contents −3, as water does, and for a player who walks into it the lava
[is water](../systems/player-movement.md#in-water).

The 11 leaves of contents −4 are in two levels: a bed of hot coals and a pool of mercury in `moors79`, and the rubble
that lies across `oldkeep79`. The faces on top of each of these have [texture flag `0x1000`](#texture-info), and come in
pairs, as the faces of water do with `0x8000`.

In Quake's format, −4 is the value for slime, a third liquid of the level compiler. Neither version of the game asks for
it anywhere: every caller of the routine above compares with −3, −5 or −1. So a body in such a leaf counts as being in
the open and does not swim, and a [waypoint](#waypoints-nvs-and-l2n) there gets no flag.

Only two line traces treat these leaves as anything special, and only because the leaves are not something else:

- One trace ends at whatever is not open (`00406280`). The effects use it (`00416f10`). It ends at such a leaf as it
  does at water.
- The other trace goes through a liquid to where the liquid ends (`00406430`). The game finds the surface of water with
  it (`004172f0`). It goes through such a leaf as it does through water.

### Visibility

The visibility data of a leaf is its potentially visible set (PVS). The set is a bit vector with one bit per leaf,
starting with leaf 1, least significant bit first. The vector covers as many leaves as the visible leaf count of the
first model. It is run-length coded as in Quake: a zero byte is followed by the number of zero bytes that it stands for,
and any other byte is copied. In every level, each leaf that has visibility data can see itself.

`LevelBsp::visible_leaves` expands one bit vector. A leaf without data is treated as seeing
everything.

### Model

| Offset | Type | Meaning |
|---|---|---|
| 0 | 3 floats | Bounding box minimum |
| 12 | 3 floats | Bounding box maximum |
| 24 | 3 floats | Origin |
| 36 | 4 × i32 | Head nodes: `[0]` in the nodes, `[1]` and `[2]` in the clip nodes, `[3]` unused |
| 52 | i32 | Number of visible leaves |
| 56 | u32 | First face |
| 60 | u32 | Number of faces |
| 64 | u32 | Kind: 0 the level itself, 1 a sliding door, 2 a rotating door |

Model 0 is the level. Every other model belongs to exactly one `func_door` entity, and the kind of the model equals the
`d6type` of that entity. The game does not read the kind. When it reads the entities, it overwrites the kind field with
the number of the door that the model belongs to (`00408e70`).

### Entities

Lump 0 is NUL-terminated text in Quake's form: `{`, pairs of quoted keys and values, `}`.
Three classes occur.

| Class | Keys |
|---|---|
| `worldspawn` | `worldtype` (always `0`) |
| `func_door` | `model`, `d6entid`, `d6type`, `d6axis`, `d6maxmove`, `d6rotx`, `d6roty`, `d6rotz`, `d6flags`: see [below](#doors) |
| `light` | `origin`, `d6light` (radius), `d6entid`, `d6type` (always `3`) |

The `light` entities are only some of the lights of a level. The full list is in `.lgt`. Of the 2,282 light entities,
2,193 appear there with the same position, radius and id.

### Doors

The game makes a door of every entity that has a `model` key, whatever the class of the entity, and keeps nothing of the
other entities (`00408e70`). A door is any model of the level that the events of the game move, whether or not it looks
like a door.

| Key | Meaning |
|---|---|
| `model` | `*N`: the model the door is made of |
| `d6entid` | The id of the door. An event names a door by the slot of the level × 100000 + this id. The game's table of ids has room for 2,048 |
| `d6type` | 1 for a door that slides, 2 for one that rotates |
| `d6axis` | 0, 1 or 2 for x, y or z: the axis the door slides along or rotates about |
| `d6maxmove` | Where the door is when it is open, counted from where the file has it. For a door that slides, it is in level units along the axis. For a door that rotates, it is in 1024ths of a turn about the axis. The sign is the direction in which the door moves |
| `d6rotx`, `d6roty`, `d6rotz` | For a door that rotates, a point on its axis of rotation, in level units. Zero for a door that slides |
| `d6flags` | `0` in every level |
| `d6string` | Up to 15 characters that the game keeps with the door. No level has this key |

The file has the vertices of a door in the shut position of the door, in the level's own coordinates like every other
vertex. The origin of the door's model is zero. A rotating door with a `d6maxmove` of 1024 or −1024 has no open and no
shut position: it keeps rotating in one direction. [level-drawing.md](../systems/level-drawing.md#doors) describes how
the game moves a door and draws it in its new position.

Each version has 493 doors, in 35 of its levels. All their numbers are integers, and the ids of the doors in a
level differ from each other and run from 0 to 115.

- 322 doors slide: 60 along x, 211 along y and 51 along z, by 8 to 1,312 units.
- 171 doors rotate, 159 of them about y. 162 rotate by a quarter turn one way or the other, seven by 308, 384 or 480,
  and two doors of `moors79` rotate without end.

`odl::level::doors_of` reads the doors, and `dltool levelents <file.bsp>` lists them.

## Textures: `.twd`

| Offset | Type | Meaning |
|---|---|---|
| 0 | i32 | −666 when every texture has 4 mip levels. In a file without this marker, this field is the number of textures and each texture has one mip level |
| 4 | u32 | Number of textures |

Then for each texture:

| Offset | Type | Meaning |
|---|---|---|
| 0 | char[80] | The path of the source bitmap, with the dot replaced by a NUL, for example `dungmain\bluishstonelght`, NUL, `bmp`, NUL. The bytes after that are leftovers |
| 80 | u32 | Width |
| 84 | u32 | Height |
| 88 | u16[] | The pixels of each mip level, largest level first, each level half the size of the one before. Rows run from top to bottom |

Pixels are RGB565. A texture has to be square, 512, 256 or 128 on each side. Otherwise the game stops with "Invalid
Texture Size in WADFILE". Every shipped file has the −666 marker. The two installs have 2,891 textures between them:
2,275 of size 256, 398 of size 512 and 218 of size 128.

The game identifies a texture by the part of the name before the NUL. Levels that are loaded together share one copy of
it.

## Lightmaps: `.lf` and `.ls`

`.ls` holds the samples:

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Number of bytes that follow |
| 4 | u16[] | Samples, RGB565 |

`.lf` holds one 24-byte record per face of the `.bsp`, in the same order:

| Offset | Type | Meaning |
|---|---|---|
| 0 | i32 | Position of the first sample along the lightmap's s axis, in level units |
| 4 | i32 | The same along the lightmap's t axis |
| 8 | i32 | Width in samples |
| 12 | i32 | Height in samples |
| 16 | u32 | Width × height |
| 20 | i32 | Byte offset of the face's samples in `.ls`, after its 4-byte header |

A face without lighting has zero in all six fields. The game keeps the first four fields as 16-bit integers. While
loading, it brightens every sample a little (red +2, green +4, blue +3, each clamped), and converts the samples to
RGB555 when the display needs that.

The samples lie on a grid with a spacing of 64 level units (`LevelLightmaps::luxel_size`). The grid runs along two
coordinate axes, which are chosen by the plane of the face (`lightmap_axes`). The game keeps the spacing in a global
(1.5C `0060070c`), which the segment loader sets to 64 for every segment with levels.

| Plane type | s axis | t axis |
|---|---|---|
| 0 and 3 (facing X) | Z | Y |
| 1 (flat floor or ceiling) | X | Z |
| 2 and 5 (facing Z) | X | Y |
| 4, normal's Y at least 0.95 | X | Z |
| 4 otherwise | Z and Y when the normal's X outweighs its Z, else X and Y | |

The rectangle of samples reaches one sample beyond the face on every side. Let `lo` and `hi` be the smallest and the
largest coordinate of the face's vertices on an axis. The first sample on that axis is at `floor(lo / 64) × 64 − 64` and
the last one at `ceil(hi / 64) × 64 + 64`.

This rule for the rectangle was worked out from the files, not from the level compiler. It reproduces the rectangle of
all 507,002 lit faces of the Collector's Edition. The axes are those that the drawing code of the game takes from a
plane (1.5C `00404cd0`).

### Where the samples were taken

The files do not say at which point of the face the level compiler computed a sample, but the light itself does. Where a
light of the `.lgt` lies over the interior of a face, the samples are brightest at the foot of the light and get darker
with the distance from the foot. On some two hundred such faces of the Collector's Edition, the samples fit best when
sample `k` is taken to lie a quarter of a step past grid point `k`, on both axes:

```
position of sample k = first sample + 64 × (k + 0.25)
```

This is a measurement, made in two ways:

- The brightest spot on a face can be computed from the brightest sample and the two samples beside it. If the samples
  are taken to lie on the grid points, that spot falls a median 0.26 steps short of the foot of the light on either
  axis.
- Offsets were compared in steps of an eighth. With a quarter, the brightness of the samples around the foot follows the
  distance best, both for nearly half of the faces and on average.

Averaging four points taken half a step apart would give such a quarter, but the level compiler has not been seen.

## Lights: `.lgt`, `.rgb`, `.int`

The three files list the same lights in the same order. The number of lights is the size of `.lgt` divided by 16.

`.lgt`, 16 bytes per light:

| Offset | Type | Meaning |
|---|---|---|
| 0 | 3 floats | Position, in level units |
| 12 | float | Radius. The game multiplies it by 20 |

`.rgb`, 4 bytes per light: red, green, blue, and a zero byte. Without the file every light
is white.

`.int` starts with a u32 that the game skips. It is not the number of lights; it looks like the editor's count of
entities. Then follow 12 bytes per light:

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Intensity: 0 to 250 for most lights, at most 12,000. Without the file it is 0 |
| 4 | u32 | Entity id, unique in the level; equals the `d6entid` of the matching `light` entity |
| 8 | u32 | Zero except on 20 lights each of `dungC180at512` and `dungC193` and on one light of `swampinterior_south_only14`, see [open points](#open-points) |

When the position of each light is followed down the BSP tree, 6,109 of the 6,265 lights land in an open or liquid leaf
whose bounding box contains them. The other 156 sit inside solid geometry.

The lightmaps were made from these lights. The lights also light the props and creatures of the level. For that, the
game keeps position, radius and colour, and does not use the intensity: see
[model-drawing.md](../systems/model-drawing.md#the-light). The range of a light in world units is its radius times 20,
which is the radius times 1.25 in level units. The radii go from 0 to 12,000, and half of the lights have a radius of
250 or less.

## Waypoints: `.nvs` and `.l2n`

`.nvs`:

| Offset | Type | Meaning |
|---|---|---|
| 0 | i32 | −666 |
| 4 | u32 | The game skips it. It is at least the number of waypoints, usually the highest id plus one |
| 8 | u32 | Number of waypoints |

Then 32 bytes per waypoint:

| Offset | Type | Meaning |
|---|---|---|
| 0 | 3 floats | Position, in level units |
| 12 | f32 | 0. With any other number, creatures that are wider than that number would be kept out |
| 16 | 6 × i16 | Linked waypoints by index, −1 for an unused slot |
| 28 | u16 | Flags; the bits `0x01`, `0x02`, `0x08`, `0x10` and `0x20` occur. [creature-behaviour.md](../systems/creature-behaviour.md#wandering) describes what creatures do according to them. An event that moves a [door](#doors) names a waypoint. The game sets bit `0x01` of that waypoint when the door has shut, and clears it when the door has opened (`0045ae10`) |
| 30 | u16 | Id, unique in the level and below 20,000. The game builds a table from id to waypoint. The events that move doors find their waypoint in this table |

`.l2n` has one i32 per leaf of the `.bsp`: the index of the waypoint of that leaf, or −1.

In memory, the game numbers waypoints from 1 and uses 0 for "none". So while loading it adds 1 to every link and to
every `.l2n` entry.

## Objects: `.bol`

The file is a series of 64-byte records. The first record only holds the total number of records, itself included, as a
u32. Each of the other records places one object:

| Offset | Type | Meaning |
|---|---|---|
| 0 | char | Kind: `P` prop, `M` monster, `I` item |
| 1 | char[3] | Number, three decimal digits: a `D6PROP.DAT` record, a `D6MONS.DAT` record, or an item |
| 4 | 3 floats | Position, in world units from the level's origin |
| 16 | 3 floats | Angles about X, Y and Z, 1024 to the turn; whole numbers in every file. [model-drawing.md](../systems/model-drawing.md#the-transform-of-a-prop) describes how they rotate a prop |
| 28 | u32 | 0 |
| 32 | 4 × u8 | Options, which depend on the kind, see below |
| 36 | 28 bytes | 0 |

The game skips records of any other kind. 21 records of kind `B` exist, all numbered 000.

The game keeps a handle for each object under its record number. The number is counted from 1 and offset by the number
of objects of the levels that were loaded before.

Options:

| Kind | Byte | Meaning |
|---|---|---|
| Prop | 0 | A value other than zero hides the prop: the game makes the prop and does not draw it. 64 props |
| Prop | 1 | A value other than zero sets object flag `0x20000`: the prop can only be [used](../systems/scene-logic.md#using-a-prop) from its front |
| Prop | 2 | A value other than zero sets object flag `0x40000`: the prop [cannot be used](../systems/effects/carried-emitters.md#the-changes-to-a-prop). 4 props |
| Prop | 3 | Bit `0x01` sets object flag `0x100000`: the prop can be used without a clear line to it. Bit `0x02` keeps the prop from being set down on the ground, see below |
| Monster | 0 | [Spawn flags](../systems/monsters-and-items.md#a-monster): with `0x01` the monster waits, with `0x08` it stays where it is stored, with `0x10` it hides |
| Monster | 1 | The instance number of the monster: 0 to 5, or 98 and 99 for [statues](../systems/creature-behaviour.md#which-creatures-are-active) |
| Item | 0 | Bit `0x02` gives [a column of smoke](../systems/effects/carried-emitters.md#an-item-that-lies-in-the-world) to an item that has no emitter of its own. One item of each version has 2, the others have 0 |

All levels together have 3,200 props, 254 monsters and 33 items in the Collector's Edition, and 3,290, 256 and 40 in
Steam. The difference comes from the two extra levels of Steam. Counted over every `.bol` of an install, including those
without a `.bsp` of the same name, there are 3,650 props in the Collector's Edition and 3,740 in Steam.

### Props

To make a prop, the game adds the level's origin to the position in the record (`005100c0`, `0050e7e0`):

- The number picks a record of [`D6PROP.DAT`](tables/data-tables.md#props-d6propdat), and the model number in that record
  picks a model of the [model table](tables/model-table.md). The prop gets an object of that model at the scale of the
  model. A record without a model number makes a prop with nothing to draw. No placed prop has such a record.
- A prop whose record has flag `0x20` is **set down on the ground** when it is placed in open space, unless bit `0x02`
  of its option byte 3 is set.
  - Open space means the open space of the second hull of the level's first model, the model that does not move. The
    game follows the clip nodes from the first node of that hull, and a point that lies on a plane goes behind the plane
    (`004173f0`, `00417440`).
  - The floor of that hull lies 2 level units above the floor that is drawn, under each of the 1,351 props it was
    measured for.
  - The game then sets the prop down with its code for moving objects through a level, and does not raise it afterwards
    (`00445d80`, `00416170`): see [monsters-and-items.md](../systems/monsters-and-items.md#setting-an-object-down).
  - The game does this before it makes the [lights](tables/prop-lights.md) of the prop, so the lights are where the prop
    comes to rest.
  - Steam has the same rule (`00533980`).
- A prop with option byte 0 set is made and never drawn, and an emitter that its kind names is stopped. The prop is
  [in the world all the same](../systems/effects/carried-emitters.md#the-changes-to-a-prop): it collides, plays its animations and
  can be used.
- A prop whose record has flag `0x40000` **starts switched off**: the game does not draw its model (the routine that
  draws a prop is at `0048e030`).
  - For a kind of prop without an emitter, the game clears the byte of the prop that says that the prop is shown.
    Something has to switch such a prop on, and a saved game keeps for each prop whether it is shown (`00512f80`).
  - For a kind with an emitter, the game marks the emitter, and the
    [emitter](tables/prop-lights.md#particle-emitters-of-props) emits all the same: such a prop is an emitter without a
    model.
  - 283 of the 3,650 props of the Collector's Edition are of nine kinds that have this flag. 236 of them, of seven
    kinds, have an emitter: 213 gates of shadow, and fires and vapours. None of the 283 has option byte 0 set.
  - Most of the records of these kinds name the model of a padlock, so that model is not seen where these props are
    placed.

Most props are already stored on the ground of that hull. In the levels of the Collector's Edition, 1,875 props are of a
kind that is set down, and the option byte keeps 15 of them in their places. Of the other 1,860, 502 are inside the
solid space of the hull and stay where they are. All of the remaining 1,358 have a floor under them:

- 1,082 are stored exactly where they come to rest, to the last bit.
- 76 are stored within a ten-thousandth of a world unit of that place.
- 130 are stored more than one level unit above it. Those are crates for the most part, with chests, beds, tables and
  the blades of a trap. None of them is over another prop, and the farthest falls 32 level units.

No prop moves sideways. The models allow for the 2 level units: the lowest point of a chest, a table, a bed or a crate
is 2.7 to 5.6 level units below its origin.

In Steam, 1,948 props are of a kind that is set down. 15 are kept in place, 530 are in the solid space and 1,403 are set
down. Of these, 1,100 stay where they are stored and 151 fall by more than a level unit, the farthest by 120.

Every placed prop of the Collector's Edition has a model whose file the install holds. Steam has a level `BSP_BLANK`
with 11 props named `DLII MON TEST`, and it has no files for their models.

`odl::level::placed_props` gives the props of an object file with their models and transforms, each where the game puts
it. `in_open_space` is the test for open space above, and `resting_position` gives the place where a prop that passes
the test comes to rest. There is one kind of prop with flag `0x2000000`. The game sets such a prop down wherever it is,
and then raises it to a height that it computes (`0048f760`). No level places a prop of this kind, and the engine has no
rule for it.

### Monsters and items

[monsters-and-items.md](../systems/monsters-and-items.md) describes what the game makes of an `M` record and of an `I`
record, and where it puts the monster or item. A monster is drawn as the body type of its `D6MONS.DAT` record. An item
is drawn as the model that its record of the [item table](tables/item-table.md) names in the
[item-model table](tables/item-model-table.md).

The monsters of the levels are of 74 body types. Of the 254 monsters of the Collector's Edition, 138 are rotated away
from the heading 0, and 8 are unseen when they are made. The 33 items of the Collector's Edition use 23 models, and the
40 items of Steam use 30.

`odl::level::placed_creatures` and `placed_items` give the monsters and the items of an object file, each with what it
is drawn as and where it is.

## Files the game does not read

Neither executable contains the names of these extensions.

- `.lfs` and `.lss` are a second set of lightmaps. The two files are laid out like `.lf` and `.ls`, but each sample is
  one byte, an intensity from 0 to 31. They hold the same lighting without its colour. On a face, the values follow the
  brightest channel of the colour lightmap closely (median correlation 0.89 over the 7,943 larger axis-aligned faces of
  four levels).

Their rectangles lie in the texture space of the face instead of on coordinate axes. Positions are measured from the
anchor point of the texture info, along the S and T axes taken at unit length. Let `lo` and `hi` be the extent of the
face's vertices. The first sample is at `floor((lo − 1) / 64) × 64` and the last one at `ceil(hi / 64) × 64`. This
reproduces 506,068 of the 507,002 rectangles of the Collector's Edition.

Why the level compiler writes these files is not known. Two explanations fit:

- They may be a cheaper lighting option that never got a setting to switch it on. Over all levels, this set has 42% of
  the samples of the colour set and a fifth of its size, 5.1 against 24.2 MiB.
- They may be the format that the engine used before it had coloured lighting, since a single-channel lightmap in
  texture space is what Quake's tools produce.

The loader of the Collector's Edition opens `.ls` and `.lf` whatever the settings are. When either file is missing, it
loads the level without lightmaps.
- `.db` is the level compiler's log, plain text. Only the Collector's Edition ships it.

## Where the game loads them

Addresses are in the Collector's Edition executable.

| Routine | Does |
|---|---|
| `0052df90` | Loads one level by name and places it in the world |
| `00409f30` | Reads the collision half of a `.bsp`: models, planes, leaves, nodes, clip nodes, entities |
| `0040a3d0` | Reads the rest of the `.bsp` and calls the loaders below |
| `00409ad0` | `.lf` and `.ls` |
| `005377b0` | `.twd` |
| `00412010` | `.lgt`, `.rgb`, `.int` |
| `004a5280` | `.nvs` and `.l2n` |
| `005100c0` | `.bol` |

The Steam executable opens the same extensions.

## Tools

- `dltool level <file.bsp>` prints the size of everything in a level.
- `dltool levelents <file.bsp>` lists its entities, models, textures, lights, waypoints and
  objects.
- `dltool levelobj <file.bsp> <out-dir>` writes the geometry as Wavefront OBJ with one material per texture, and the
  textures as TGA. Positions are written as they are stored. Every face is written, also the faces that the game does
  not draw as walls.
- `dlview <game-dir> --level <name>` shows the walls of a level with their textures and their light, and lets you fly
  through the level ([the viewer](../viewer/levels.md)).

## Open points

- What lump 8 of the `.bsp` is for. It holds a u16 per surface edge, 0 to 30, the same for every use of a vertex. The
  game keeps the lump in memory, and whether anything reads it is not known.
- What the last four bytes of a leaf are. The first byte is a small number that varies from leaf to leaf. The other
  three are 255, or 0 in a few thousand leaves.
- What texture flag `0x2000` was for. The game treats a face with this flag as a liquid of a second kind and makes no
  water surface for it. No shipped face has the flag.
- What the third field of an `.int` record is.
- What the game does with a door's `d6flags` and `d6string`.
- What the `B` objects are, and what the option bytes of props mean beyond the bits listed.
