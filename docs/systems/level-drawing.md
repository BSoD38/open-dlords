# How the game draws a level

Read in the executable of the Collector's Edition (1.5C); addresses are its own. Of the
Steam release [the doors](#doors), [the water](#water), [the moving
lights](#moving-lights) and [the fog](#fog) were compared.

What a level's files hold is in [level.md](../formats/level.md). `odl::level` and
`odl::render::LevelRenderer` follow this page as far as [they go](#what-the-code-here-does);
[the viewer](../viewer.md#levels) shows the result.

## The frame

`00405a70` draws the world model of a level for a view:

1. It finds the BSP leaf the camera is in, marks the leaves visible from it and the faces of
   those leaves, and lists the nodes that hold them (`00405270`).
2. It sets the render states of [a wall](#how-a-face-reaches-direct3d) (`0040d850`).
3. For each listed node, from the last listed to the first, it draws the node's marked faces
   with `004054f0`.

The faces of doors are not drawn from the tree. Their polygons are split by the world's BSP
tree (`0040c0f0`) and drawn by a routine of their own (`0040ab30`), each where its door [is
at that moment](#doors).

## Which faces

`004054f0` draws one face.

- A face whose texture field is negative is not drawn: 3,217 faces of the 1.5C levels, most
  of them in the town.
- A face with texture flag `0x8000` or `0x2000` goes to [the water code](#water)
  (`0053ea20`), as its kind 1 or 2, and is not drawn as a wall. `0x8000` is on 7,530 faces;
  `0x2000` is on none.
- A face is back-face culled when the camera is behind it: more than 0.01 level units on the
  wrong side of its plane, by the face's side field.

The face's vertices are taken from the last to the first. Where its node is not wholly inside
the view frustum the polygon is clipped (`004c5bb0`). A face has 3 to 28 vertices in the
shipped levels; the game has room for 32.

## Texture coordinates

With `S` and `T` the two axes of the face's [texture info](../formats/level.md#texture-info),
`d` their fourth components and `anchor` its point:

```
u = (4 · (p − anchor) · S + d_s) / width
v = (4 · (p − anchor) · T + d_t) / height
```

`p` is a vertex as the file stores it, in level units. `v` is 0 at the texture's first row,
its top. The game computes `((p − anchor) · S + d_s / 4) / (width / 4)`, with 128, 64 or 32
for the textures of 512, 256 and 128.

The axes are 0.5 long as a rule, which maps two texels to a level unit: a texture of 256
covers 128 level units. `d` is an integer number of texels in every record.

### Stretched textures

With texture flag `0x20000` the game rescales each axis to a length of 0.5 before it projects
onto it, and then divides the result by the scale factor, `k = |S| / 0.5`:

```
u = (4 · (p − anchor) · S / k + d_s) / k / width
```

A texel then covers `|S|` level units, where without the flag it covers `1 / (4 |S|)`: the
longer the axis, the larger the texture, not the smaller. The game computes `k` as the sum of
the axis' three components over the sum of the rescaled axis' three components, which is the
same number unless a sum is zero. Every stretched axis of the shipped levels is parallel to
one axis of the level, so none has such a sum.

20 records have the flag, ten in each of two levels: those of a round window and of four
panels of stained glass, whose axes are 0.875 and 1 long, and those of a few slivers of a
wall texture.

### Checked on the files

- 334 faces of doors are as high as their texture is. By the rule above the texture starts
  at the edge of 285 of them. Measured from the level's origin instead of the anchor it
  does so on 46.
- Each of the ten windows shows its texture exactly once, from edge to edge. Without the
  rule the round window, 224 level units wide, would show its texture 3.06 times.

## Lightmaps

A face's samples are copied into a corner of a texture of 16 by 16 texels (`00414090`), so
sample `k` of a row is texel `k`. The textures are a cache (`00414200`): a face keeps the
one it was given until another face needs it. The texture is locked with `DISCARD` and only
the face's samples are written, so the texels beyond them hold whatever the driver left
there.

A lightmap wider or higher than 16 samples gets no texture, and **a face without a lightmap
texture is not drawn** (`0040d9a0`). No wall of the shipped levels is in that case: each has
samples, 16 by 16 at most.

The samples are the file's, brightened once when the level is loaded
([formats/level.md](../formats/level.md#lightmaps-lf-and-ls)). After that `0040a870` raises
every sample of a door's faces to at least red 2, green 4 and blue 3 (`0040a920`), which is
what the brightening has already made of a black sample: on a level just loaded it changes
nothing.

### Coordinates

With `LS` and `LT` the [lightmap axes](../formats/level.md#lightmaps-lf-and-ls) of the face,
which the face routine takes from the face's plane (`00404cd0`), `s0` and `t0` the position
of its first sample and 64 the spacing of the samples:

```
lu = (p · LS − s0) / 64 / 16
lv = (p · LT − t0) / 64 / 16
```

The position `s0 + 64 k` thus falls on the edge between texels `k − 1` and `k`, not on the
centre of texel `k`. With linear filtering, the game shows there the mean of two samples, and
sample `k` itself half a step further along both axes.

By what the samples themselves show, the level compiler took sample `k` [a quarter of a
step](../formats/level.md#where-the-samples-were-taken) past the position `s0 + 64 k`. The
game then shows a level's light a quarter of a step, 16 units, further along both lightmap
axes of each face than where it was computed.

A face lies at least one sample inside its rectangle on every side: between 1 and width − 2
steps from the first sample. Drawn as above, a point of it takes its light from samples 0 to
width − 2 only, never from the texels beyond the face's samples.

### Moving lights

A level has up to 31 lights that are not in its lightmaps. Each has a position, a radius, a
number that widens its range, and a colour. `0044e500` adds one. The frame routine removes
them all (`0044e580`) and whatever wants a light adds it anew, so a light lasts one frame.

At the start of a frame the game walks the world's BSP tree for each light and marks the
faces of every node whose plane is within the light's radius and widening (`0044e3e0`,
`0044e440`). The faces of a [door](#doors) are not in that tree: each is marked by its plane
at the door's current position (`0044ebb0`). Before it draws a marked face the game copies
the face's samples (`0044eb00`), raises the copy by the lights, and draws the face with the
copy. `0044e620` raises a wall, and [water](#water) as well; `0044ec50` raises a door's face,
with the plane and the lightmap axes transformed as the door is. Removing the lights gives
every face its own samples back. Nothing more is raised once 1,024 faces have copies.

With `N` and `p` the plane of a face, `L` the position of a light and `R` its
radius, at least 1:

```
d     = N · L − p
range = min(R, R − |d| + widening)
```

A range below 1 raises nothing. The light's foot on the plane, its projection, is `L − d N`.
For each sample of the face, with `a` and `b` the sample's distances from the foot along the
face's two lightmap axes, in whole level units:

```
distance = max(a, b) + min(a, b) / 2           the half rounded down
value    = (range − distance) × colour / R      where the distance is below the range
```

Each of the sample's red, green and blue becomes the value where the value is greater,
truncated to the bits a sample has. A light is so at its brightest at its foot, `range / R`
of its colour, and falls to zero on an octagon `range` away from it. There is no occlusion
test: a light shows on the far side of a thin wall, and on a face that faces away from it.

The routine takes sample `k` to be at `s0 + 64 k`, which the game draws half a step
further along both axes ([above](#coordinates)). A moving light so shows 32 units from
where it was computed.

The routine means to try only the lights that marked the face. As it is written, the test
passes every light on a face that has any mark, and every light but the first on a face
that has none. Walls and doors are handed to it only when marked, water always.

#### The light the party carries

Every frame, for each member of the party, `0043a030` adds a moving light to the level and
registers a [special light](model-drawing.md#the-lights-of-an-object) for the models.

The light of the walls starts 64 level units above the member's feet and is placed 80 units
ahead of there, along the member's heading. The line segment between is traced through the
level's solids (`004c4560`), every model at its current position, and a wall in the way stops
the light where the trace hits it. The radius is 384, and the widening a new number from 32
to 39 in every frame, so the light flickers. The colour is 255, 224, 180.

The light of the models starts 32 units above the feet and goes straight up to 110.375 units
above them, or to the ceiling. From there it goes 32 units horizontally, 22.5 degrees
clockwise, seen from above, of the direction from there to the camera, or as far as a wall
lets it. It has the same colour and a range of 384 level units. It is not tested for
occlusion from a model, as the lights of the level's files are.

The Steam release has the same routine with the same numbers (`00446970`), but for the
colour: 255, 224, 224. Where there is terrain both do otherwise, and differently from
each other ([terrain-drawing.md](terrain-drawing.md#the-light-the-party-carries)).

#### The lights of effects

Eight kinds of the game's effects, missiles and what they burst into, add a moving light
where they are in every frame they live (`0044f740`, Steam `00463610`): warm or violet, with
a radius of 160 to 191 and a widening of 16 to 31, all drawn anew for each frame, and dimmer
and smaller as a flare dies. [effect-lights.md](effect-lights.md) has the kinds, the
numbers and how long each lives. An effect also registers a special light for the models, as
a member of the party does.

#### The lights of what circles

An event can set an object circling round a point (opcode `0x5b` of `004575d0`, which lists
it by `00454270`; the list holds 128 objects that events move). Every frame `00453e30` takes
each one on along its circle, by the speed the event gave, and in two segments gives it a
moving light at its new position, with a radius of 360 and a widening of 32:

- in segment 40, every circling object, of the colour 224, 224, 255;
- in segment 45, a circling prop of kind 212 that has one flag of its object (`0x40000000`)
  and not another (`0x8000000`), of the colour 200, 128, 255.

It registers no special light, so the models are not lit by it.

One more routine adds moving lights (`00404e50`): for listed objects that have a record which
nothing in the Collector's Edition was found to make.

### The light that props paint

A prop of some kinds, a torch or a lamp post, paints its light into the lightmap samples
themselves when the game makes it
([prop-lights.md](../formats/prop-lights.md#painted-on-the-walls)). The game makes a level's
props after it has loaded the level, so the walls have that light from the first frame on.
The routine (`0044f560`, Steam `00463490`) is given a position, the range of the light,
`range` below, and a colour of three numbers up to 255. It finds the level the position is in
(`00417580`), converts the position to level units (`00409eb0`), and walks the level's BSP
tree from its first node (`0044f5d0`): at a node whose plane is further from the light than
the light's range it descends only the side the light is on, and at any other node it paints
each of the node's faces (`0044f110`) and descends both sides.

On a face, with `d` the distance of the light from the face's plane, in integer arithmetic as
the Collector's Edition does it:

```
range  = max(range, 1)
radius = range − |d|                  nothing is painted when this is less than 1
foot   = the light's position, projected onto the plane

for sample k, l of the face, at s0 + 64 k and t0 + 64 l on its lightmap axes:
    a, b   = how far the sample is from the foot along each axis
    distance = max(a, b) + min(a, b) / 2
    if distance < radius:
        sample = max(what it was, colour of the light × (radius − distance) / range)
```

So a wall takes the full colour only where the light touches it, and the spot shrinks and
dims linearly with the distance of the wall: at half the range it is half as wide and half as
bright at its centre. `distance` is never less than the true distance and up to 12% more, which
makes the spot an octagon. A sample is only ever raised, each of its three channels by
itself, and the result is truncated to the five, six and five bits of a sample.

What follows from the routine as it is:

- There is no occlusion test between the light and a face. A torch lights the back of the
  wall it hangs on, where another room has a face there, as it lights the front.
- A face takes the light from either side.
- Only the faces of the level's first model are painted, whose tree starts at the first
  node: a door keeps its own light.
- The samples are painted at the positions `s0 + 64 k`, and the game draws sample `k` half a
  step further along both axes ([above](#coordinates)). The spot is seen 32 units from the
  foot of the light, along both lightmap axes of each face.

The Steam release does the same with fractional numbers where the Collector's Edition
uses integers: its radius is not truncated to an integer, which makes a spot wider by
less than one unit.

## Textures and their mip levels

The game keeps wall textures in a cache of Direct3D textures (`004149c0`), in three pools by
size. A pool's size is one of two, set for each segment (`0040cdd0`): 18, 92 and 142 textures
of 512, 256 and 128, or 2, 32 and 66. A full pool evicts its entries in turn.

Each of the four mip levels of a `.twd` texture becomes a Direct3D texture of its own, of one
level, in R5G6B5. The game chooses **one mip level for a whole face** (`00538020`). From the
reciprocal of the depth of the face's nearest vertex, times a factor kept with the view:

| At least | Level |
|---|---|
| 1.0 | 0, the largest |
| 0.4 | 1 |
| 0.2 | 2 |
| less | 3 |

A detail setting moves the choice one mip level down, or only from level 0 to 1. Where the
level does not ask for the choice, mip level 0 is drawn everywhere.

## How a face reaches Direct3D

The game transforms and clips the vertices itself. It hands Direct3D 9 pre-transformed
screen-space vertices (`0040d9a0`): 40 bytes each, with a position and reciprocal depth, a
white diffuse colour, the fog factor in the alpha of the specular colour, and two sets of
texture coordinates. A face is triangulated as a fan (`0040d5d0`) and drawn with
`DrawPrimitiveUP`.

| State | Value |
|---|---|
| Stage 0 | The wall texture, first texture coordinates |
| Stage 1 | The lightmap, second texture coordinates; colour = texture × lightmap (`MODULATE`), clamped to 1 |
| Blending, alpha test | Off |
| Depth | Written and tested with `GREATEREQUAL`: the depth is the reciprocal of the distance, so nearer is greater |
| Filter of the wall texture | Anisotropic to the device's `MaxAnisotropy`, for magnification and minification, when the device's raster caps have `ANISOTROPY`; else linear |
| Filter of the lightmap | Linear |
| Mip filter | None: every texture has one level |

On a device without multitexturing the game draws a face in two passes: the lightmap
(`0040d3c0`), then the texture blended over it (`0040d720`).

## Doors

A door is a model of the level with an entity of its own, which
[level.md](../formats/level.md#doors) describes. The game keeps one number for where a door
is, its place: 0 when the door is shut, as the file has it, and the entity's `d6maxmove`
when it is open.

- A door that slides keeps its place in its model's origin, along the door's axis. Every
  vertex of the model is drawn translated that far along the axis from its stored position.
- A door that rotates keeps its place as an angle, 1024 to the full turn, and its origin at
  zero. A vertex `p` is drawn at `hinge + R · (p − hinge)`, where the hinge is the entity's
  `d6rotx`, `d6roty` and `d6rotz` and `R` rotates by the angle about the door's axis: about x
  from y towards z, about y from z towards x, about z from x towards y (`0040b220`, with the
  rotations of `0053e6a0`, `0053e6f0` and `0053e740`). The game takes the sine and cosine of
  the angle from lookup tables of 1,024 steps, so that a door is drawn at whole steps only.

One routine moves a door, returns its place or sets it (`00452400`). Asked to open a door by
an amount, it moves the place by that much towards `d6maxmove` and no farther, and reports
when the door has arrived; asked to shut it, likewise towards 0. A rotating door moves by
whole steps: the amount is rounded to the nearest, and a door asked to move by less than half
a step does not move at all, as a slow one is in every frame that is short enough. A rotating
door whose `d6maxmove` is 1024 or −1024 rotates on by the amount whichever way it is asked to
go, in the direction of the sign, and its place is wrapped into one turn. Before it moves a
door the routine looks who is near it, and pushes them, takes them along or waits:
[party-movement.md](party-movement.md#doors).

What moves doors is the game's events, by a few
[instructions](../formats/scene-tables.md#event-scripts-eventsdcl-and-eventscod) that are
carried out a little each frame (`0045ae10`). An event gives a door a speed, and each frame
the door is moved by the speed × the frame's milliseconds ÷ 35: the speed is what the door
moves in 35 ms. A frame's time is the mean of the last seven and at most 100 ms (`004608f0`).
Of the 392 triggers of the Collector's Edition that give a door a speed, 246 give it 4, which
opens a door of a 90-degree swing in 2.2 seconds; the others give between 1 and 16. The Steam
release has two more of them that give 24. What each instruction does with a door is in
[scene-logic.md](scene-logic.md#doors).

After the walls of the level, the game goes through the doors and draws those it takes to be
visible (`0040b8d0`). It rotates the planes of a rotating door's faces with the door for as
long as it draws it, and restores them. A face's texture and lightmap coordinates are
computed from the vertex's stored position: for a door that slides the texture's anchor is
moved along with the door, for one that rotates the vertex is rotated back first
(`0040ab30`). A door therefore carries its texture and its light with it, and its lightmap
stays the one that was baked with the door shut.

When it reads a level the game expands the bounding box of every rotating door so that the
door is inside it at any angle: perpendicular to the axis the box extends `floor(√2 · d + 1)`
from the hinge on either side, `d` being the farthest that the box extended from the hinge
along either of those two directions (`00408e70`).

A door occludes a light from an object by the door's position at that moment, see
[model-drawing.md](model-drawing.md#the-lights-of-an-object).

Both releases have the same code: the Steam release reads the entities at `0040ba50`, moves
a door at `004674e0` and carries out the events' instructions at `00474c20`, with the same
35 ms. Where it looks who is in a door's way it differs [in two
places](scene-logic.md#the-steam-release).

## Water

A face with texture flag `0x8000` is water or lava. The texture the face names is not
drawn. The face is drawn as a reflective surface: an environment map of the `waterart`
folder, sampled by the direction the face is seen from, perturbed by a bump map of waves
that scrolls and rotates with the clock, lit by the face's lightmap and alpha-blended over
what is behind it.

### Surfaces

When the levels of a segment are loaded, `0053e820` makes one water surface (`0053ee30`)
for each face of a level whose side field is 0, whose texture field is not negative and
whose texture flags have `0x8000`. Flag `0x2000` alone makes none. The water faces of the
shipped levels come in pairs, one of each side on the same vertices: the 7,530 faces of
either release, in 13 levels, make 3,765 surfaces. 3,744 of them are horizontal, 6 slope
and 15 are vertical. All have lightmaps of 16 by 16 samples or less. All are in the first
model of their level, which no door moves; a surface made of a door's face would stay at
its stored position.

A surface keeps its bounding box and centre, its neighbours across each edge, and the
dominant axis of its plane's normal. Its mesh (`0053f270`) is the face tessellated into quads
of 64 level units. A vertex has:

- a position in world units, 16 to the level unit, relative to the surface's centre;
- a first set of texture coordinates, for the bump map: the world's x and z divided by
  16,384, each relative to a multiple of 16,384. The bump map so tiles every 1,024 level
  units along x and z, whichever way the surface faces;
- a second set, for the lightmap: [those of a wall](#coordinates), with the height of every
  vertex taken to be that of the surface's highest vertex.

The traversal of the level hands each water face it would draw to `0053ea20`, which marks
the face's surface as visible. `0053ed90` draws the visible surfaces. The frame routine
(`00442b90`) calls it right after the routine that draws the level, its doors and its
props (`0052e6a0`).

### Two ways of drawing

At start-up `00402f80` queries the device. Where it has vertex and pixel shaders of version
1.1 and the game's four shader files load, water is drawn with shaders. Elsewhere the game
displaces the vertices of the mesh itself, in waves it computes each frame (`005401b0`). This
page has the shader path, which any GPU made since 2002 takes. The water of a level uses
`shaders\BumpWaveF.vso` and `shaders\BumpWaveP.pso`.

The same routine loads two textures:

- The environment map: the file of `waterart` that [the segment
  names](../formats/segment-table.md#settings-of-a-segment), or `skywrapE.bmp` until a
  segment names one, with a full mip chain down to one pixel. The four images are 32-bit BMP
  files whose fourth byte is an alpha channel the artists made: 0 to 31 in `poolwater00.bmp`,
  21 to 55 in `lavawater00.bmp`, 15 to 46 in `sewerceilingB01.bmp`, and the clouds of
  `skywrapE.bmp` up to 162.
- The bump map: `waterart\WaterbumpB01.bmp`, 512 by 512 pixels at 8 bits a pixel, read as a
  height map without its palette (`00402dc0`). The game makes of it a du/dv texture of two
  signed bytes a texel and one mip level: the height of the texel on the left minus that of
  the texel on the right, and the height of the texel above minus that of the texel below,
  wrapping at the image's edges, each truncated to a byte. The steepest slope of the shipped
  image is 89 of 127.

### States

`00403390` sets the render states for water, and `00403b50` gives the shaders the matrices of
a surface and the camera position.

| State | Value |
|---|---|
| Stage 0 | The bump map, at the first texture coordinates plus the scroll offset |
| Stage 1 | The environment map, at the coordinates the pixel shader computes |
| Stage 2 | The lightmap texture of the surface's face, at the second texture coordinates, linear filter |
| Blending | Alpha blending: source alpha, one minus source alpha |
| Alpha test, lighting, specular | Off |
| Culling | None: a surface is double-sided, seen from above and from below |
| Depth | Written, and tested with `GREATER` where a wall has `GREATEREQUAL` |
| Fog | On, by the distance from the camera between the fog's start and end |

### What a pixel shows

The clock is the game's count of seconds (`00b324e0`), which wraps to zero at 3,600.
`odl::level::WaterMotion` takes a clock that does not wrap.
With t its value:

- the bump-map coordinates scroll by the fractional parts of 0.024 t and 0.03 t;
- the waves rotate by an angle a of 7 t radians.

For a pixel, let U and V be the slopes the bump map has there, as numbers between −1 and 1,
and E the unit vector from the point of the surface to the camera, with y up. The vertex
shader computes E at each vertex and the device interpolates it between them.

1. The environment map is sampled at u = 0.5 − E.x + 0.04 (U cos a + V sin a) and
   v = 0.5 − E.z + 0.04 (V cos a − U sin a). Looked straight down on, water reflects the
   centre of its environment map. The lower the camera, the further from the centre it
   samples, along the horizontal direction of view: a whole image further with the camera
   at the height of the water.
2. The surface normal tilts by 0.02 (U cos a − V sin a) towards x and
   0.02 (U sin a + V cos a) towards z, neither less than 0. How much it faces the camera is
   f = E.y plus each tilt times the component of E along it, between 0 and 1.
3. Colour = environment map × (1 − f) + (0.5, 0.45, 0.35) × the map's alpha, clamped to 1,
   times the lightmap.
4. Alpha = 0.75 × (2 − f), clamped to 1: 0.75 looked straight down on, and 1 with the camera
   less than 42 degrees above horizontal water, or below it.

The water so shows its environment map at grazing angles, and a warm grey specular highlight
as strong as the map's alpha where it is looked down on, with a quarter of what is under it.

### The Steam release

The Steam release has the same images and the same shader files, byte for byte, in
`WaterArt` and `Shaders`. Its routine that sets the device up for water (`00404c80` loads
the textures) uses the same numbers.

## Fog

A segment gives its levels two ranges of fog and a rule for the fog's colour
([segment-table.md](../formats/segment-table.md#settings-of-a-segment)). `left` below
is how much of its own colour a point keeps; the rest is the colour of the fog.

The first range is for what the game transforms itself: walls and doors. It goes by the
view-space depth of a point, measured along the camera's view direction, and one of its
numbers is 10 world units, 0.625 level units. `0040d9a0` gives each vertex the reciprocal of
a tenth of its depth, and `00551c30` computes the fog factor of the vertex from that and from
the two numbers, each divided by 16:

```
factor = 1 − (depth − 0.625 start) / (0.625 end − 0.625 start)        between 0 and 1
```

Direct3D interpolates the fog of a face's vertices across the face. The Collector's Edition
shortens the end by the view distance before this
([segment-table.md](../formats/segment-table.md#settings-of-a-segment)); the Steam release
does not, and computes the same sum (`00585720`).

The second range is for what Direct3D transforms, in world units. The vertex shaders of
[models](model-drawing.md#the-sums) and of [water](#what-a-pixel-shows) compute the fog
factor of a vertex from it by the vertex's distance from the camera:

```
factor = 1 − max(distance − start, 0) / (end − start)                 between 0 and 1
```

By either sum, a range that ends before it starts leaves everything clear.

The fog has an opacity besides, from 0 to 255 (`00604b88`). The five routines that give a
vertex its factor multiply the factor by it and add what it is short of 255, so that a wall
takes that share of its fog:

```
left = 1 − (1 − factor) × opacity / 255
```

What Direct3D transforms does not take it. It is 255 everywhere but under water.

A closed level mostly has 4096 to 6552 and 40960 to 82178. Its walls fade from a depth of
2,560 level units to 3,744 in the Collector's Edition and to 4,095 in the Steam release;
its props and its water fade from a distance of 2,560 units to 5,136. Two halls have a
near fog of their own, with its fade end at some 2,000 units, and the levels under the sky
begin to fade at 960.

The colour comes from the rule and the time of day
([segment-table.md](../formats/segment-table.md#the-colour-of-the-fog)): black in a closed
level. The framebuffer is cleared to it, and over a level under the sky the game then draws
[the sky](sky-drawing.md#where-there-is-a-sky) before the level.

While [the camera is under water](sky-drawing.md#under-water) every level has [the same
fog](../formats/segment-table.md#changes-while-a-segment-runs) in place of its own: the
colour of rule 4, a dark green at every hour, 0 to 640 for the walls, −25600 to 25600
for what Direct3D transforms, and an opacity of 170. The walls fade from the camera to a
depth of 400 level units, in the Collector's Edition nearer by the view distance, and keep
a third of their colour beyond. Props and water have half their colour at the camera and
none past 1,600 units.

## What the code here does

`odl::level::LevelMesh` holds the walls of a level: the faces chosen as above, each
triangulated as a fan with the texture coordinates above, in batches by model and texture,
every model at its stored position. The vertices of a face wind counter-clockwise on the
screen in the game's left-handed world; the mesh reverses the winding of its triangles, which
is what the renderer takes as front-facing.

`odl::level::doors_of` gives the doors of a level. `Door::placement` gives the transform of a
door's model at a place, as a rotation and a translation, and `Door::nearer_open` and
`Door::nearer_shut` move a place the way the game does. The angle is not rounded to whole
steps: a door moves by any amount, however small, and is drawn at the angle it is at.
`odl::render::LevelRenderer::draw` takes a world transform for each model and draws the
model's batches with it, with the texture and lightmap coordinates of the mesh.

The mesh has one lightmap atlas for the whole level: the samples of every face drawn,
brightened as the game brightens them, packed side by side in one texture. A vertex's
lightmap coordinates are the game's, in samples, offset to where the face's samples lie in
the atlas. There is no padding between one face's samples and the next face's, since no face
of the shipped levels reaches the edge of its own; a level made otherwise would show its
neighbours' light there, where the game shows what the driver left. A face whose lightmap is
too large for the game is skipped, as the game skips it. A face without samples, or a level
without lightmap files, is drawn at full brightness; what the game draws of a level it loaded
without lightmaps has not been looked at.

`odl::level::paint` paints a light on that lightmap as the Collector's Edition paints it on
the samples, by the BSP tree of the level, and `odl::level::wall_lights` gives the lights
that a placed prop paints. The mesh records where each face's samples are
(`LevelMesh::patches`).

`LevelRenderer` draws them with Vulkan. It differs from the game where the result is the
same or better:

- The GPU transforms and clips. Back faces are culled by the winding of their triangles.
- A texture is one Vulkan texture with the four mip levels of the `.twd`, and the GPU selects
  between them per pixel, filtering between two levels (trilinear). The game's choice of one
  mip level for a face shows as a jump in sharpness from one face to the next. Within a mip
  level the filter is the game's: anisotropic to the device's limit.
- Colours are expanded from RGB565 to eight bits a channel, those of the lightmap too. The
  game converts its lightmaps to RGB555 on a display of that format.
- The lightmap is one texture, filtered linearly as the game's are.

`LevelRenderer::lightmap_offset` moves the light along both lightmap axes of every face.
At `odl::level::lightmap_correction`, a quarter of a sample, it puts the samples where the
level compiler took them; the faces stay inside their own samples then too. At zero the
light is where the game draws it.

The props of a level are drawn after its walls by `odl::render::ModelRenderer`, which takes
any number of models and a list of instances, each with its world transform
([model-drawing.md](model-drawing.md#the-transform-of-a-prop)). `odl::level::placed_props`
makes that list from the level's object file ([level.md](../formats/level.md#props)). The
alpha-blended groups of all props are deferred to one pass after everything else, as in the
game. What is not the game's:

- A prop is lit by every light of the level's files and of its props that reaches it, where
  the game keeps two ([model-drawing.md](model-drawing.md#what-the-code-here-does)). A kind
  of prop that has light factors of its own is lit like any other. Of the 2,995 props drawn
  in the 40 levels of the Collector's Edition, 1,504 have more than two lights, 30 at most,
  and 298 none: those are black here, as the game draws a model that no light reaches. 1,072
  take the light of a prop. 235 have lights that reach their bounding sphere and not its
  centre, so that only the surfaces facing those lights are lit.
- The walls take the light that props paint on them
  ([above](#the-light-that-props-paint)). In the 40 levels of the Collector's Edition 314
  props paint, in 33 of the levels, and raise 187,522 samples, 13 of them on water; 16 of
  the props raise none.
- Every prop starts in the animation that the game starts it in, off, and loops it: a
  trap's blades swing and a flag waves, all props of a model in one pose. A prop that is
  turned on or off plays what the game has it play
  ([prop-animation.md](prop-animation.md#what-the-code-here-does)), in a pose of its own,
  and one with a second model shows that one while it is on, with its bounding sphere for
  the lights.
- A prop that the game [sets down](../formats/level.md#props) is where it comes to rest,
  and its lights are where that puts them.
- The flame of a torch or a fire is the
  [emitter](../formats/prop-lights.md#the-emitter-of-a-kind) that the prop carries, which
  `odl::scene` makes and draws with the [effects](effect-drawing.md).
- Occlusion by walls: every prop of the level is drawn in every frame.

`LevelMesh` also holds the water: the faces that make surfaces in the game, after the walls,
with the bump-map coordinates above in place of a wall's texture coordinates and with their
samples in the level's lightmap. `odl::level::WaveBumpMap` makes the bump map from the height
map of the game's image, and `odl::level::WaterMotion` gives the scroll offset and the
rotation at a time. `LevelRenderer::draw_water` draws the water as above, after the walls and
the props. It differs from the game in this:

- The direction to the camera is computed per pixel. The game's is exact at the vertices of
  its mesh and a little short between them.
- A level is placed at the world's origin here, and its bump-map coordinates are laid out
  from there. In the game a level's position in the world shifts the pattern.
- `odl::level::paint` paints a light on the samples of water as on those of a wall, since
  the game paints every face of a node alike.

`odl::level::MovingLight::on` gives what a moving light gives a point of a face, and
`odl::level::PartyLight` the two lights of a member of the party, with the colour of either
release; `odl::level::trace` traces a line segment to the first solid in its way.
`odl::effects::Light::on_walls` is the moving light of an effect
([effect-lights.md](effect-lights.md#what-the-code-here-does)).
`LevelRenderer::lights` takes the moving lights of a frame. The shaders of the walls and of
the water evaluate the rule per pixel and output, channel by channel, whichever is greater:
the lightmap or the lights. For that every vertex of the mesh has the normal of its face's
plane and the face's two lightmap axes, which the renderer rotates with a door. It differs
from the game in this:

- The light is evaluated at each pixel's own position, with distances that are not rounded
  and colours that are not truncated to a sample's bits. The game evaluates it at the
  samples, 64 units apart, shows it half a step off, and lets the filter interpolate between
  them; a small light near a wall is a few blurred squares there and a round patch here.
- Every light is tried on every face. Nothing is marked, and there is no limit of 1,024
  faces.
- A trace stops exactly where it hits a wall.

`odl::level::fog_of` makes the fog of a level from its segment's settings and a colour, with
the end of the walls' range as either release has it, and `Fog::factor` is the sum above.
`fog_under_water` makes the fog of a camera under water, `Fog::wall_opacity` is the opacity
as a part of 1, and `Fog::on_wall` the sum with it. `LevelRenderer::fog` and the `fog` of a
`ModelRenderer` view take the fog. All of it is computed per pixel: the walls by their
view-space depth, the water and the models by their distance from the camera. A wall that
crosses the start of the fog is clear up to there; the game's fades from its vertices.

A `LevelScene` is told whether the camera is under water (`under_water`): by the game while
the top of the member it follows is below the surface, and by the viewer, whose camera
follows nobody, while its camera is.

It does not yet draw:

- The moving lights of the objects that an event sets circling: no event is run yet.
- Water as a device without shaders draws it.
- Only what is visible: every wall of the level is drawn in every frame.

## Open points

- How the game tells that a door is visible (`0040b960`).
- What a door does to the props in its way.
- A bit for each vertex of a face, kept with the level, which the face routine copies to the
  vertex before clipping.
- What makes a level ask for the choice of a mip level.
- What the game draws of a level whose lightmap files are missing.
- Whether a trace that hits a wall ends on the wall or a little before it (`004c47a0`), and
  so how near a wall the party's light can come.
- The second number that the party's light for models is registered with, 16 times the
  widening of the light for walls. What a special light does with it was not read.
- The circle of an object that an event sets circling: the unit of its angle and of its
  speed, and what the routine does besides for a prop of kind 285 in segment 45
  (`004a7ad0`).
- The fog while the game changes it step by step (`0049ca10`).
- The routine that paints a prop's light marks none of the faces it paints. How a face that
  already has its lightmap texture comes to show a light painted later, as the game's events
  can paint one (`004575d0`), was not read.
- What the game's grid of lights does to the look of a level: which props a wide light
  misses.
- How the game's moving code sets a prop down: what it does on a ledge or on another prop.
- The gamma of the display: the game gives the device a ramp made from its gamma setting
  (`00413190`). Until that is known, a level here may be darker or lighter than on the
  game's screen.
- Water without shaders: the waves the game computes itself, and the mesh it displaces.
- The filtering and the addressing of the bump map and of the environment map, which
  the water's set-up leaves as they were. Linear, with mipmaps, and wrapping is what
  the code here uses.
- Whether the loader keeps the fourth byte of a water image as its alpha. It asks
  Direct3D's helper library for a texture with alpha, and that library is known to keep
  the byte of a BMP that has it set in any pixel; the code here does the same.
- What the game shows of water whose face has no lightmap texture. No shipped face is without
  one; here such water is fully lit.
- What the frame draws after the water. Anything drawn later that lies under a surface is
  rejected by the depth the water wrote.
- Which water the second pair of shader files (`BumpWaveQ`) draws.
- The Steam release, but for the doors, the water, the moving lights and the fog.
