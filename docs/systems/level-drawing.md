# How the game draws a level

Read in the executable of the Collector's Edition (1.5C); addresses are its own. The Steam
release was not read.

What a level's files hold is in [level.md](../formats/level.md). `odl::level` and
`odl::render::LevelRenderer` follow this page as far as [they go](#what-the-code-here-does);
[the viewer](../viewer.md#levels) shows the result.

## The frame

`00405a70` draws the world model of a level for a view:

1. It finds the leaf the eye is in, marks the leaves that can be seen from it and the faces
   of those leaves, and lists the nodes they hang from (`00405270`).
2. It sets the states of [a wall](#how-a-face-reaches-direct3d) (`0040d850`).
3. For each listed node, from the last listed to the first, it draws the node's marked faces
   with `004054f0`.

The faces of doors are not drawn from the tree. Their polygons are cut along the world's
tree (`0040c0f0`) and drawn by a routine of their own (`0040ab30`). It gives them texture
coordinates by the same rule, with the anchor moved to where the level stands in the world,
and has a branch of its own for doors that turn.

## Which faces

`004054f0` draws one face.

- A face whose texture field is negative is not drawn: 3,217 faces of the 1.5C levels, most
  of them in the town.
- A face with texture flag `0x8000` or `0x2000` goes to the water code (`0053ea20`), as its
  kind 1 or 2, and is not drawn as a wall. `0x8000` is on 7,530 faces; `0x2000` is on none.
- A face is left out when the eye is behind it: more than 0.01 level units on the wrong
  side of its plane, by the face's side field.

The face's corners are taken from the last to the first. Where its node is not wholly in
view the polygon is clipped (`004c5bb0`). A face has 3 to 28 corners in the shipped levels;
the game has room for 32.

## Texture coordinates

With `S` and `T` the two axes of the face's [texture info](../formats/level.md#texture-info),
`d` their fourth numbers and `anchor` its point:

```
u = (4 · (p − anchor) · S + d_s) / width
v = (4 · (p − anchor) · T + d_t) / height
```

`p` is a corner as the file has it, in level units. `v` is 0 at the texture's first row,
its top. The game computes `((p − anchor) · S + d_s / 4) / (width / 4)`, with 128, 64 or 32
for the textures of 512, 256 and 128.

The axes are 0.5 long as a rule, which lays two texels on a level unit: a texture of 256
covers 128 level units. `d` is a whole number of texels in every record.

### Stretched textures

With texture flag `0x20000` the game cuts each axis to a length of 0.5 before it measures
along it, and then divides the result by what it cut by, `k = |S| / 0.5`:

```
u = (4 · (p − anchor) · S / k + d_s) / k / width
```

A texel then covers `|S|` level units, where without the flag it covers `1 / (4 |S|)`: the
longer the axis, the larger the texture, not the smaller. The game works `k` out as the sum
of the axis' three parts over the sum of the cut axis' three parts, which is the same number
unless a sum is zero. Every stretched axis of the shipped levels runs along one axis of the
level, so none has such a sum.

20 records have the flag, ten in each of two levels: those of a round window and of four
panels of stained glass, whose axes are 0.875 and 1 long, and those of a few slivers of a
wall texture.

### Checked on the files

- 334 faces of doors are as high as their texture is. By the rule above the texture starts
  at the edge of 285 of them. Measured from the level's origin instead of the anchor it
  does so on 46.
- Each of the ten windows shows its texture exactly once, from edge to edge. Without the
  rule the round window, 224 level units wide, would show its texture 3.06 times.

## Lightmap coordinates

A face's samples are copied into a corner of a texture of 16 by 16 texels (`00414090`), so
sample `k` of a row is texel `k`. Only a lightmap of at most 16 by 16 samples gets one
(`00414200`). With `LS` and `LT` the [lightmap axes](../formats/level.md#lightmaps-lf-and-ls)
of the face (`0044e620`), `s0` and `t0` the place of its first sample and 64 the distance
between samples:

```
lu = (p · LS − s0) / 64 / 16
lv = (p · LT − t0) / 64 / 16
```

The place `s0 + 64 k` thus falls on the edge between texels `k − 1` and `k`, not on the
middle of texel `k`. Filtered, the game shows there the mean of two samples, and sample
`k` itself half a step further along both axes.

When a level is loaded, `0040a870` raises every sample of a door's faces to a least
brightness (`0040a920`).

## Textures and their levels of detail

The game keeps wall textures in a cache of Direct3D textures (`004149c0`), in three pools
by size. A pool's size is one of two, set for each segment (`0040cdd0`): 18, 92 and 142
textures of 512, 256 and 128, or 2, 32 and 66. A full pool gives up its entries in turn.

Each of the four levels of detail of a `.twd` texture becomes a Direct3D texture of its
own, of one level, in R5G6B5. The game chooses **one level for a whole face** (`00538020`).
From the reciprocal of the depth of the face's nearest corner, times a factor kept with the
view:

| At least | Level |
|---|---|
| 1.0 | 0, the largest |
| 0.4 | 1 |
| 0.2 | 2 |
| less | 3 |

A detail setting moves the choice one level down, or only from level 0 to 1. Where the
level does not ask for the choice, level 0 is drawn everywhere.

## How a face reaches Direct3D

The game transforms and clips the corners itself. It hands Direct3D 9 finished screen
positions (`0040d9a0`): vertices of 40 bytes with a position and reciprocal depth, a white
diffuse colour, the fog in the alpha of the specular colour, and two pairs of texture
coordinates. A face is cut into a fan of triangles (`0040d5d0`) and drawn with
`DrawPrimitiveUP`.

| State | Value |
|---|---|
| Stage 0 | The wall texture, first coordinates |
| Stage 1 | The lightmap, second coordinates; colour = texture × lightmap (`MODULATE`), with nothing above 1 |
| Blending, alpha test | Off |
| Depth | Written and tested with `GREATEREQUAL`: the depth is the reciprocal of the distance, so nearer is greater |
| Filter of the wall texture | Anisotropic to the device's `MaxAnisotropy`, larger and smaller, when the device's raster caps have `ANISOTROPY`; else linear |
| Filter of the lightmap | Linear |
| Between levels of detail | Nothing: every texture has one level |

On a device that cannot draw two textures at once the game draws a face twice: the lightmap
(`0040d3c0`), then the texture blended over it (`0040d720`).

## What the code here does

`odl::level::LevelMesh` holds the walls of a level: the faces chosen as above, each a fan
of triangles with the texture coordinates above, in batches by model and texture. Doors
stand as the file has them, closed. The corners of a face turn counter-clockwise on the
screen in the game's left-handed world; the mesh turns its triangles the other way, which
is what the renderer takes for the front.

`LevelRenderer` draws them with Vulkan. It differs from the game where the result is the
same or better:

- The graphics device transforms and clips. Faces seen from behind are left out by the way
  their triangles turn.
- A texture is one Vulkan texture with the four levels of the `.twd`, and the device
  chooses between them for each pixel, filtering between two levels. The game's choice of
  one level for a face shows as a jump in sharpness from one face to the next. Within a
  level the filter is the game's: anisotropic to the device's limit.
- Colours are widened from RGB565 to eight bits a channel.

It does not yet draw:

- Light: the lightmaps, the lights, the fog. Walls show their textures at full brightness.
- The faces of water and lava.
- Doors anywhere but closed.
- Only what can be seen: every wall of the level is drawn in every frame.
- The props, monsters and items placed in a level.

## Open points

- `0040b8d0`, called after the world's faces, and how a door's place moves its polygons.
- A bit for each corner of a face, kept with the level, which the face routine copies to the
  corner before clipping.
- What makes a level ask for the choice of a level of detail.
- The fog.
- The water code.
- The Steam release.
