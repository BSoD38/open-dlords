# Level files

A level is a set of files sharing one stem in the install root, for example `Inn21.bsp`,
`Inn21.twd`, `Inn21.lf`. File names are matched without regard to case; the installs mix
`crypt32.bsp` with `Crypt32.twd`.

The Collector's Edition has 40 levels. The Steam release has the same 40 plus `bsp_blank`
and `camtestA01`. Every file of the 40 shared levels is byte-identical in both releases
except `interior_weaponshop11.bol`, where one monster is placed elsewhere.

| Files | Contents | Largest | Reader |
|---|---|---|---|
| `.bsp` | Geometry, collision, visibility, entities | 11.2 MiB | `LevelBsp` |
| `.twd` | Wall textures | 17.3 MiB | `LevelTextures` |
| `.lf`, `.ls` | Lightmap rectangle of each face, and the samples | 1.5 and 2.9 MiB | `LevelLightmaps` |
| `.lgt`, `.rgb`, `.int` | Point lights: position, colour, intensity | 16 KiB | `LevelLights` |
| `.nvs`, `.l2n` | Waypoint graph, and the waypoint of each BSP leaf | 26 and 59 KiB | `LevelNavigation` |
| `.bol` | Props, monsters and items placed in the level | 25 KiB | `LevelObjects` |
| `.lfs`, `.lss`, `.db` | Not read by the game, see [below](#files-the-game-does-not-read) | | none |

Every reader checks the references it can check on its own (indices, offsets, counts) and
throws `FormatError` on a file that breaks them. The readers parse all 82 levels of both
installs.

The scene tables (`D6BOUNnn.DAT` and the like) belong to a segment, not to a level, see
[scene-tables.md](tables/scene-tables.md). How the game draws what these files hold is in
[level-drawing.md](../systems/level-drawing.md).

Where a level is placed in the world, and which `.bol` file it gets, depends on the segment
that loads it: see [segment-table.md](tables/segment-table.md).

## Units and axes

- Y is up. Floors are planes whose normal points along Y.
- Lengths in `.bsp`, `.lgt` and `.nvs` are in level units. The game multiplies them by 16 to
  get world units and then adds the level's origin in the world
  (`world_units_per_level_unit`).
- Positions in `.bol` are already in world units, measured from the level's origin.
- Angles in `.bol` count 1024 to a full turn.

## Geometry: `.bsp`

The layout is Quake's BSP with the 16-bit indices widened to 32 bits, a few fields added and
the texture and lighting lumps put to other uses.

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

The game refuses a level with 39,999 nodes or 79,999 faces, or more. The largest shipped
level, `moors79`, has 32,899 and 63,924.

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
| 32 | 3 floats | Anchor: a point on the plane of the faces that use this record, which the texture is measured from. The `.lfs` lightmaps are measured from it too, see [below](#files-the-game-does-not-read) |
| 44 | i32 | Texture, see below |
| 48 | u32 | 0 in every level. The game uses it as a scratch mark while it binds textures |

The texture field is −1 for a face without a texture (315 records), which the game does not
draw. Otherwise its low 12 bits are the index of a texture in the level's `.twd`. Dividing s
and t by the texture's size gives texture coordinates, with t counted from the texture's
top. The axes are 0.5 long as a rule, two texels to a level unit, and the offsets are whole
numbers. [level-drawing.md](../systems/level-drawing.md#texture-coordinates) has the rule as
the game computes it and how it was checked on the files; `odl::level::texture_coordinates`
applies it.

Higher bits of the texture field are flags:

| Bit | Seen on | What the game does |
|---|---|---|
| `0x1000`, `0x4000`, `0x10000` | `0x1000` on 3 records: hot coals and mercury in `moors79`, rubble in `oldkeep79` | Cleared when the level is loaded. The faces with `0x1000` lie on the [leaves of contents −4](#leaf) |
| `0x2000`, `0x8000` | `0x8000` on 58 records: water, lava, `grey` and a few others | The face is skipped when textures are bound, and is not drawn as a wall. With `0x8000` and a side field of 0 it makes [a water surface](../systems/level-drawing.md#water), which does not show the texture the record names. Such faces come in pairs, one of each side on the same vertices |
| `0x20000` | 20 records: stained-glass windows and `bluishstonelght` | The texture is [stretched](../systems/level-drawing.md#stretched-textures): the longer its axes, the larger it is laid |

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

A face's vertices come from its surface edges in order. A surface edge `e` ≥ 0 gives the
first vertex of edge `e`; a negative one gives the second vertex of edge `−e`. Faces have 3
to 28 vertices, wound clockwise as seen from the front of the face.

After loading, the game computes one bit per vertex of each face from the cross product of
the two edges that meet there. It appears to tell real corners from collinear vertices on a
straight edge.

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

Leaf 0 is the one solid leaf: every solid side of a node points to it, and every other leaf
is the child of exactly one node. Contents −3 marks 2,877 leaves, −4 marks 11 and −5 none.

The game asks what a point is in (`00405470`, Steam `00407c90`), and of the liquids it knows
two: −3 is water and −5 is lava. No level has a leaf of lava. The lava of the two levels that
have any, `dungc193` and `KhadsChamber34`, lies in leaves of contents −3 as water does, and
[is water](../systems/player-movement.md#in-water) to a player that walks into it.

The 11 leaves of contents −4 are in two levels: a bed of hot coals and a pool of mercury in
`moors79`, and the rubble that lies across `oldkeep79`. The faces on top of each have
[texture flag `0x1000`](#texture-info), and come in pairs as the faces of water do with
`0x8000`. It is the value that Quake's format has for slime, a third liquid of the level
compiler. Neither release asks for it anywhere: every caller of the routine above compares
with −3, −5 or −1. So a body in such a leaf is in the open, and does not swim, and a
[waypoint](#waypoints-nvs-and-l2n) there gets no flag. Only two line traces meet these
leaves, by what they are not. The one that ends at whatever is not open (`00406280`), which
the effects ask for (`00416f10`), ends at one as at water. The one that goes through a
liquid to where it ends (`00406430`), by which the game finds the surface of water
(`004172f0`), goes through one as through water.

### Visibility

A leaf's visibility data is its potentially visible set (PVS), a bit vector with one bit per
leaf starting with leaf 1, least significant bit first. The vector covers as many leaves as
the first model's visible leaf count. It is run-length coded as in Quake: a zero byte is
followed by a count of zero bytes it stands for; any other byte is copied. In every level
each leaf that has visibility data can see itself.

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

Model 0 is the level. Every other model belongs to exactly one `func_door` entity, and its
kind equals that entity's `d6type`. The game does not read the kind: when it reads the
entities it writes in its place the number of the door that the model belongs to
(`00408e70`).

### Entities

Lump 0 is NUL-terminated text in Quake's form: `{`, pairs of quoted keys and values, `}`.
Three classes occur.

| Class | Keys |
|---|---|
| `worldspawn` | `worldtype` (always `0`) |
| `func_door` | `model`, `d6entid`, `d6type`, `d6axis`, `d6maxmove`, `d6rotx`, `d6roty`, `d6rotz`, `d6flags`: see [below](#doors) |
| `light` | `origin`, `d6light` (radius), `d6entid`, `d6type` (always `3`) |

The `light` entities are only a part of the level's lights. The full list is in `.lgt`, where
2,193 of the 2,282 light entities appear with the same position, radius and id.

### Doors

The game makes a door of every entity that has a `model` key, whatever its class, and keeps
nothing of the others (`00408e70`). A door is any model of the level that the game's events
move, whether it looks like a door or not.

| Key | Meaning |
|---|---|
| `model` | `*N`: the model the door is made of |
| `d6entid` | The door's id. An event names a door by the level's slot × 100000 + this id. The game's table of ids has room for 2,048 |
| `d6type` | 1 for a door that slides, 2 for one that rotates |
| `d6axis` | 0, 1 or 2 for x, y or z: the axis the door slides along or rotates about |
| `d6maxmove` | Where the door is when open, counted from where the file has it: in level units along the axis for a door that slides, in 1024ths of a turn about it for one that rotates. Its sign is the direction the door moves in |
| `d6rotx`, `d6roty`, `d6rotz` | For a door that rotates, a point on its axis of rotation, in level units. Zero for one that slides |
| `d6flags` | `0` in every level |
| `d6string` | Up to 15 characters that the game keeps with the door. No level has the key |

The vertices of a door are in its shut position, in the level's own coordinates like every
other vertex of the file, and its model's origin is zero. A rotating door whose `d6maxmove`
is 1024 or −1024 has no open and no shut position: it rotates on, one way.
[level-drawing.md](../systems/level-drawing.md#doors) has how the game moves a door and
draws it where it has moved to.

Either release has 493 doors, in 35 of its levels. 322 slide, 60 along x, 211 along y and 51
along z, by 8 to 1,312 units. 171 rotate, 159 of them about y: 162 by a quarter turn one way
or the other, seven by 308, 384 or 480, and two of `moors79` without end. Every number is an
integer. The ids of a level's doors differ and run from 0 to 115.

`odl::level::doors_of` reads them, and `dltool levelents <file.bsp>` lists them.

## Textures: `.twd`

| Offset | Type | Meaning |
|---|---|---|
| 0 | i32 | −666 when every texture has 4 mip levels. Without it this field is the count and textures have one mip level |
| 4 | u32 | Number of textures |

Then for each texture:

| Offset | Type | Meaning |
|---|---|---|
| 0 | char[80] | The source bitmap's path with its dot replaced by a NUL, for example `dungmain\bluishstonelght`, NUL, `bmp`, NUL. Bytes after that are leftovers |
| 80 | u32 | Width |
| 84 | u32 | Height |
| 88 | u16[] | Pixels of each mip level, largest first, each level half the size of the one before. Rows run top to bottom |

Pixels are RGB565. Width and height must be equal and 512, 256 or 128; the game stops with
"Invalid Texture Size in WADFILE" otherwise. Every shipped file has the −666 marker. Across
both installs there are 2,891 textures: 2,275 of 256, 398 of 512, 218 of 128.

The game identifies a texture by the part of the name before the NUL and shares one copy
between levels that are loaded together.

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
| 4 | i32 | Likewise along its t axis |
| 8 | i32 | Width in samples |
| 12 | i32 | Height in samples |
| 16 | u32 | Width × height |
| 20 | i32 | Byte offset of the face's samples in `.ls`, after its 4-byte header |

A face without lighting has all six fields at zero. The game keeps the first four fields as
16-bit integers. While loading it brightens every sample a little (red +2, green +4, blue
+3, each clamped), and converts to RGB555 when the display needs that.

Samples lie on a grid of 64 level units (`LevelLightmaps::luxel_size`) along two coordinate
axes chosen from the face's plane (`lightmap_axes`). The game keeps that size in a global
(1.5C `0060070c`), which the segment loader sets to 64 for every segment with levels.

| Plane type | s axis | t axis |
|---|---|---|
| 0 and 3 (facing X) | Z | Y |
| 1 (flat floor or ceiling) | X | Z |
| 2 and 5 (facing Z) | X | Y |
| 4, normal's Y at least 0.95 | X | Z |
| 4 otherwise | Z and Y when the normal's X outweighs its Z, else X and Y | |

The rectangle reaches one sample beyond the face on every side. With `lo` and `hi` the
smallest and largest coordinate of the face's vertices on an axis, the first sample is at
`floor(lo / 64) × 64 − 64` and the last at `ceil(hi / 64) × 64 + 64`.

The rule of the rectangle was derived from the files, not from the level compiler, and
reproduces the rectangle of all 507,002 lit faces of the Collector's Edition. The axes are
those the game's drawing code takes from a plane (1.5C `00404cd0`).

### Where the samples were taken

The files do not say at which point of the face the level compiler computed a sample. The
light itself does: under a light of the `.lgt` that lies over the interior of a face, the
samples are brightest at the light's foot and darken with the distance from it. On some two
hundred such faces of the Collector's Edition, the samples fit best when sample `k` is taken
to lie a quarter of a step past grid point `k`, on both axes:

```
position of sample k = first sample + 64 × (k + 0.25)
```

With the samples taken to lie on the grid points instead, the brightest spot, computed from
the brightest sample and the two beside it, falls a median 0.26 steps short of the light's
foot on either axis. And of offsets an eighth of a step apart, a quarter makes the
brightness of the samples around the foot follow the distance best, for nearly half of the
faces and on average. This is a measurement. Averaging four points taken half a step apart
would give such a quarter, but the level compiler has not been seen.

## Lights: `.lgt`, `.rgb`, `.int`

The three files list the same lights in the same order. The number of lights is the size of
`.lgt` divided by 16.

`.lgt`, 16 bytes per light:

| Offset | Type | Meaning |
|---|---|---|
| 0 | 3 floats | Position, in level units |
| 12 | float | Radius. The game multiplies it by 20 |

`.rgb`, 4 bytes per light: red, green, blue, and a zero byte. Without the file every light
is white.

`.int` starts with a u32 the game skips. It is not the number of lights; it looks like the
editor's count of entities. Then 12 bytes per light:

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Intensity: 0 to 250 for most lights, at most 12,000. Without the file it is 0 |
| 4 | u32 | Entity id, unique in the level; equals `d6entid` of the matching `light` entity |
| 8 | u32 | Zero except on 20 lights each of `dungC180at512` and `dungC193` and one of `swampinterior_south_only14`, see [open points](#open-points) |

Followed down the BSP tree, 6,109 of the 6,265 lights land in an open or liquid leaf whose
bounding box contains them. The other 156 sit inside solid geometry.

Besides the lightmaps, which were made from them, these lights are what lights the props
and creatures of the level. For that the game keeps position, radius and colour and does
not use the intensity: [model-drawing.md](../systems/model-drawing.md#the-light). The
radius times 20 is the light's range in world units, so times 1.25 in level units. The
radii go from 0 to 12,000; half the lights have 250 or less.

## Waypoints: `.nvs` and `.l2n`

`.nvs`:

| Offset | Type | Meaning |
|---|---|---|
| 0 | i32 | −666 |
| 4 | u32 | Skipped by the game. At least the number of waypoints, usually the highest id plus one |
| 8 | u32 | Number of waypoints |

Then 32 bytes per waypoint:

| Offset | Type | Meaning |
|---|---|---|
| 0 | 3 floats | Position, in level units |
| 12 | f32 | 0. Any other number would keep out creatures wider than it |
| 16 | 6 × i16 | Linked waypoints by index, −1 for an unused slot |
| 28 | u16 | Flags; bits `0x01`, `0x02`, `0x08`, `0x10`, `0x20` occur. [creature-behaviour.md](../systems/creature-behaviour.md#wandering) has what creatures do by them. An event that moves a [door](#doors) sets bit `0x01` of the waypoint it names when the door has shut and clears it when the door has opened (`0045ae10`) |
| 30 | u16 | Id, unique in the level and below 20,000. The game builds a table from id to waypoint, by which the events that move doors find theirs |

`.l2n` has one i32 per leaf of the `.bsp`: the index of that leaf's waypoint, or −1.

In memory the game numbers waypoints from 1 and keeps 0 for "none", so it adds 1 to every
link and every `.l2n` entry while loading.

## Objects: `.bol`

64-byte records. The first one only holds the total number of records as a u32, itself
included. The others each place one object:

| Offset | Type | Meaning |
|---|---|---|
| 0 | char | Kind: `P` prop, `M` monster, `I` item |
| 1 | char[3] | Number, three decimal digits: a `D6PROP.DAT` record, a `D6MONS.DAT` record, or an item |
| 4 | 3 floats | Position, in world units from the level's origin |
| 16 | 3 floats | Angles about X, Y and Z, 1024 to the turn; whole numbers in every file. How they rotate a prop is in [model-drawing.md](../systems/model-drawing.md#the-transform-of-a-prop) |
| 28 | u32 | 0 |
| 32 | 4 × u8 | Options, by kind, below |
| 36 | 28 bytes | 0 |

The game skips records of any other kind. 21 records of kind `B` exist, all numbered 000.

The game keeps a handle for each object under its record number, counted from 1 and offset
by the objects of the levels loaded before.

Options:

| Kind | Byte | Meaning |
|---|---|---|
| Prop | 0 | Non-zero hides the prop: the game makes it and does not draw it. 64 props |
| Prop | 1 | Non-zero sets object flag `0x20000`: the prop can only be [used](../systems/scene-logic.md#using-a-prop) from its front |
| Prop | 2 | Non-zero sets object flag `0x40000`: the prop [cannot be used](../systems/effects/carried-emitters.md#the-changes). 4 props |
| Prop | 3 | Bit `0x01` sets object flag `0x100000`: using the prop takes no clear line. Bit `0x02` keeps the prop from being set down on the ground, see below |
| Monster | 0 | [Spawn flags](../systems/monsters-and-items.md#a-monster): `0x01` has the monster wait, `0x08` keeps it where it is stored, `0x10` has it hide |
| Monster | 1 | Its instance number: 0 to 5, or 98 and 99 for [statues](../systems/creature-behaviour.md#who-does-anything) |
| Item | 0 | Bit `0x02` gives an item that has no emitter of its own [a column of smoke](../systems/effects/carried-emitters.md#an-item-that-lies-in-the-world). One item of each release has 2, the others 0 |

The props, monsters and items of all levels: 3,200, 254 and 33 in the Collector's Edition;
3,290, 256 and 40 in the Steam release, the difference being its two extra levels. Counted
over every `.bol` of an install, those without a `.bsp` of their name too, the props are
3,650 and 3,740.

### Props

The loader (`005100c0`) adds the level's origin to a record's position and makes a prop of
it (`0050e7e0`):

- The number picks a record of [`D6PROP.DAT`](tables/data-tables.md#d6propdat), and that record's
  model number a model of the [model table](tables/model-table.md). The prop gets an object of
  that model at the model's scale. A record without a model number makes a prop with nothing
  to draw; no placed prop is of such a record.
- A prop whose record has flag `0x20` is **set down on the ground** when it is placed in
  open space, unless bit `0x02` of its option byte 3 is set. Open space is that of the
  second hull of the level's first model, the one that does not move: the clip nodes are
  followed from that hull's first node, and a point on a plane goes behind it (`004173f0`,
  `00417440`). Its floor lies 2 level units above the floor that is drawn, under each of the
  1,351 props it was measured for. The game then sets the prop down with its code for moving
  objects through a level (`00445d80`, `00416170`), without raising it afterwards: see
  [monsters-and-items.md](../systems/monsters-and-items.md#setting-an-object-down). It does
  so before it makes the prop's [lights](tables/prop-lights.md), which are so where the prop comes
  to rest. The Steam release has the same rule (`00533980`).
- A prop with option byte 0 set is made and never drawn, and an emitter that its kind names
  is stopped. It is [in the world all the same](../systems/effects/carried-emitters.md#the-changes):
  it collides, plays its animations and can be worked.
- A prop whose record has flag `0x40000` **starts switched off**: the routine that draws a
  prop (`0048e030`) does not draw its model. For a kind without an emitter the game clears
  the byte of the prop that says it is shown. Something has to switch such a prop on, and a
  saved game keeps for each prop whether it is shown (`00512f80`). For a kind with an emitter
  it marks the emitter, and the [emitter](tables/prop-lights.md#the-emitter-of-a-kind) emits all
  the same: such a prop is an emitter without a model. 283 of the 3,650 props of the
  Collector's Edition are of nine such kinds, and 236 of them, of seven kinds, have an
  emitter: 213 gates of shadow, and fires and vapours. None of them has option byte 0 set.
  Most of these records name the model of a padlock, which so is not seen where they are
  placed.

Most props are stored on that ground already. 1,875 props in the levels of the Collector's
Edition are of such a kind, and the option byte keeps 15 of them in their places. 502 of the
other 1,860 are inside the hull's solid space and stay where they are. All of the other
1,358 have a floor under them: 1,082 are stored where they come to rest, to the last bit, 76
within a ten-thousandth of a world unit of it, and 130 more than one level unit above it.
Those are crates for the most part, with chests, beds, tables and a trap's blades, none of
them over another prop, and the farthest falls 32 level units. None moves sideways. The
models allow for the 2 level units: the lowest point of a chest, a table, a bed or a crate
is 2.7 to 5.6 level units below its origin.

In the Steam release 1,948 props are of such a kind, 15 are kept in place, 530 are in the
solid and 1,403 are set down: 1,100 stay where they are stored and 151 fall by more than a
level unit, the farthest by 120.

Every placed prop of the Collector's Edition has a model whose file the install holds. The
Steam release has a level `BSP_BLANK` with 11 props named `DLII MON TEST`, whose models it
has no files for.

`odl::level::placed_props` gives the props of an object file with their models and
transforms, each where the game puts it: `in_open_space` is the test above, and
`resting_position` where a prop that passes it comes to rest. The game sets a prop of the
one kind with flag `0x2000000` down wherever it is and then raises it to a height that it
computes (`0048f760`); no level places one, and the code here has no rule for it.

### Monsters and items

What the game makes of an `M` and of an `I` record, and where it puts it, is in
[monsters-and-items.md](../systems/monsters-and-items.md). A monster is drawn as the body type
of its `D6MONS.DAT` record, an item as the model that its record of the
[item table](tables/item-table.md) names in the [item-model table](tables/item-model-table.md).

The levels' monsters are of 74 body types. 138 of the Collector's Edition's 254 are rotated from
the heading 0, and 8 are made unseen. Its 33 items lie as 23 models; the 40 of the Steam
release as 30.

`odl::level::placed_creatures` and `placed_items` give the monsters and the items of an
object file, each with what it is drawn as and where.

## Files the game does not read

Neither executable contains the names of these extensions.

- `.lfs` and `.lss` are a second set of lightmaps: the layout of `.lf` and `.ls`, but one
  byte per sample, an intensity from 0 to 31. They hold the same lighting without its colour.
  On a face the values follow the brightest channel of the colour lightmap closely (median
  correlation 0.89 over the 7,943 larger axis-aligned faces of four levels).

  Their rectangles lie in the face's texture space instead of on coordinate axes. Positions
  are measured from the texture info's anchor point along the S and T axes taken at unit
  length. With `lo` and `hi` the extent of the face's vertices, the first sample is at
  `floor((lo − 1) / 64) × 64` and the last at `ceil(hi / 64) × 64`. This reproduces 506,068
  of the 507,002 rectangles of the Collector's Edition.

  Why the level compiler writes them is not known. Two readings fit. They may be a cheaper
  lighting option that never got its switch: over all levels the set has 42% of the samples
  of the colour one and a fifth of its size, 5.1 against 24.2 MiB. Or they may be the format
  the engine used before it had coloured lighting, since a single-channel lightmap in texture
  space is what Quake's tools produce. The Collector's Edition loader opens `.ls` and `.lf`
  whatever the settings; when either is missing it loads the level without lightmaps.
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
- `dltool levelobj <file.bsp> <out-dir>` writes the geometry as Wavefront OBJ with one
  material per texture, and the textures as TGA. Positions are written as stored, and
  every face is written, those the game does not draw as walls too.
- `dlview <game-dir> --level <name>` shows the walls of a level with their textures and
  their light, to fly through ([the viewer](../viewer/levels.md)).

## Open points

- Lump 8 of the `.bsp`: a u16 per surface edge, 0 to 30, the same for every use of a vertex.
  The game keeps the lump in memory; nothing that reads it has been found.
- The last four bytes of a leaf. The first is a small number that varies from leaf to leaf;
  the others are 255, or 0 in a few thousand leaves.
- What texture flag `0x2000` was for. The game takes a face that has it for a liquid of a
  second kind and makes no water surface of it; no shipped face has it.
- The third field of an `.int` record.
- What the game does with a door's `d6flags` and `d6string`.
- The `B` objects, and the option bytes of props beyond the bits listed.
