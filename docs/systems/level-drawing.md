# Drawing a level

This page describes how the game draws the walls, doors, water, lights and fog of a level. The files behind them are
described in [the level format](../formats/level.md).

`odl::level` and `odl::render::LevelRenderer` implement this page ([what is built](#what-this-engine-does)), and [the
viewer](../viewer/levels.md) shows the result.

**Source:** the code of the Collector's Edition (1.5C), which the addresses belong to. The parts compared with Steam are
[the doors](#doors), [the water](#water), [the moving lights](#moving-lights) and [the fog](#fog).

## The frame

The game draws the world model of a level for a view like this (`00405a70`):

1. It finds the BSP leaf that the camera is in, marks the leaves that are visible from it and the faces of those leaves,
   and lists the nodes that hold these faces (`00405270`).
2. It sets the render states of [a wall](#how-a-face-reaches-direct3d) (`0040d850`).
3. It goes through the listed nodes from the last to the first, and draws the marked faces of each node (`004054f0`).

The faces of doors are not drawn from the tree. Their polygons are split by the world's BSP tree (`0040c0f0`) and drawn
by a routine of their own (`0040ab30`), each at the place where its door [is at that moment](#doors).

## Which faces are drawn

One routine draws one face (`004054f0`).

- A face whose texture field is negative is not drawn. That is 3,217 faces of the 1.5C levels, most of them in the town.
- A face with texture flag `0x8000` or `0x2000` goes to [the water code](#water) (`0053ea20`), as water of kind 1 or 2,
  and is not drawn as a wall. `0x8000` is on 7,530 faces, and `0x2000` is on none.
- A face is back-face culled when the camera is behind it. "Behind" means more than 0.01 level units on the wrong side
  of the face's plane, as given by the face's side field.

The game takes the face's vertices from the last to the first. If the face's node is not wholly inside the view frustum,
the game clips the polygon (`004c5bb0`). A face has 3 to 28 vertices in the shipped levels, and the game has room for
32.

## Texture coordinates

Each face has a [texture info](../formats/level.md#texture-info). In the formulas, `S` and `T` are its two axes, `d` is
their fourth components and `anchor` is its point:

```
u = (4 · (p − anchor) · S + d_s) / width
v = (4 · (p − anchor) · T + d_t) / height
```

`p` is a vertex as the file stores it, in level units. `v` is 0 at the texture's first row, which is its top. The game
computes `((p − anchor) · S + d_s / 4) / (width / 4)`, with 128, 64 or 32 for textures of 512, 256 and 128.

As a rule, the axes are 0.5 long, which maps two texels to a level unit: a texture of 256 covers 128 level units. `d` is
an integer number of texels in every record.

### Stretched textures

With texture flag `0x20000`, the game rescales each axis to a length of 0.5 before it projects onto it. It then divides
the result by the scale factor, `k = |S| / 0.5`:

```
u = (4 · (p − anchor) · S / k + d_s) / k / width
```

With the flag, a texel covers `|S|` level units. Without the flag, it covers `1 / (4 |S|)`. So with the flag, a longer
axis makes the texture larger, not smaller.

The game computes `k` as the sum of the three components of the axis divided by the sum of the three components of the
rescaled axis. This gives the same number unless a sum is zero. Every stretched axis of the shipped levels is parallel
to one axis of the level, so none of them has a sum of zero.

20 records have the flag, ten in each of two levels. They are the records of a round window and of four panels of
stained glass, whose axes are 0.875 and 1 long, and those of a few slivers of a wall texture.

### Check against the game files

- 334 faces of doors are as high as their texture. With the rule above, the texture starts at the edge of 285 of them.
  Measured from the level's origin instead of from the anchor, it starts at the edge of 46.
- Each of the ten windows shows its texture exactly once, from edge to edge. Without the rule, the round window, which
  is 224 level units wide, would show its texture 3.06 times.

## Lightmaps

The samples of a face's lightmap are copied into a corner of a texture of 16 by 16 texels (`00414090`), so sample `k` of
a row is texel `k`. These textures are a cache (`00414200`): a face keeps the texture that it was given until another
face needs it. The game locks the texture with `DISCARD` and writes only the face's samples, so the texels beyond them
hold whatever the driver left there.

A lightmap that is more than 16 samples wide or high gets no texture, and **a face without a lightmap texture is not
drawn** (`0040d9a0`). No wall of the shipped levels is like that: each wall has samples, 16 by 16 at most.

The samples come from the file and are brightened once, when the level is loaded
([formats/level.md](../formats/level.md#lightmaps-lf-and-ls)). After that, the game raises every sample of a door's
faces to at least red 2, green 4 and blue 3 (`0040a870`, `0040a920`). The brightening has already turned a black sample
into this colour, so on a level that has just been loaded this changes nothing.

### Lightmap coordinates

The lightmap coordinates of a point use:

- `LS` and `LT`, the [lightmap axes](../formats/level.md#lightmaps-lf-and-ls) of the face, which the face routine takes
  from the face's plane (`00404cd0`),
- `s0` and `t0`, the position of the face's first sample,
- 64, the spacing of the samples.

```
lu = (p · LS − s0) / 64 / 16
lv = (p · LT − t0) / 64 / 16
```

So the position `s0 + 64 k` falls on the edge between texels `k − 1` and `k`, not on the centre of texel `k`. With
linear filtering, the game shows the mean of two samples at that position, and shows sample `k` itself half a step
further along both axes.

The samples themselves show that the level compiler took sample `k` [a quarter of a
step](../formats/level.md#where-the-samples-were-taken) past the position `s0 + 64 k`. So the game shows a level's light
a quarter of a step, 16 units, further along both lightmap axes of each face than where the light was computed.

A face lies at least one sample inside its lightmap rectangle on every side: between 1 and width − 2 steps from the
first sample. When it is drawn as above, a point of the face takes its light only from samples 0 to width − 2, never
from the texels beyond the face's samples.

### Moving lights

A level can have up to 31 moving lights, which are not in its lightmaps. Each has a position, a radius, a number that
widens its range, and a colour (added by `0044e500`). The frame routine removes all of them (`0044e580`), and whatever
wants a light adds it again. So a light lasts one frame.

The game handles moving lights like this:

1. At the start of a frame, it walks the world's BSP tree for each light and marks the faces of every node whose plane
   is within the light's radius plus widening (`0044e3e0`, `0044e440`). The faces of a [door](#doors) are not in that
   tree, so each of them is marked by its plane at the door's current position (`0044ebb0`).
2. Before it draws a marked face, it copies the face's samples (`0044eb00`), raises the copy by the lights, and draws
   the face with the copy. A wall is raised by one routine, and [water](#water) too (`0044e620`). A door's face is
   raised by another, with the plane and the lightmap axes transformed like the door (`0044ec50`).

Removing the lights gives every face its own samples back. Once 1,024 faces have copies, no more faces are raised.

For each light and face, `N` and `p` are the plane of the face, `L` is the position of the light and `R` is its radius,
at least 1:

```
d     = N · L − p
range = min(R, R − |d| + widening)
```

A range below 1 raises nothing. The foot of the light is its projection onto the plane, `L − d N`. For each sample of
the face, `a` and `b` are the sample's distances from the foot along the face's two lightmap axes, in whole level units:

```
distance = max(a, b) + min(a, b) / 2           the half rounded down
value    = (range − distance) × colour / R      where the distance is below the range
```

Each of the sample's red, green and blue takes the value if the value is greater than what is there, truncated to the
bits that a sample has. So a light is brightest at its foot, with `range / R` of its colour, and falls to zero on an
octagon that is `range` away from the foot. There is no occlusion test: a light shows on the far side of a thin wall,
and on a face that faces away from it.

The routine assumes that sample `k` is at `s0 + 64 k`, but the game draws it half a step further along both axes
([above](#lightmap-coordinates)). So a moving light shows 32 units from where it was computed.

The routine means to apply only the lights that marked the face. As the test is written, however, it passes every light
on a face that has any mark, and every light but the first on a face that has none. Walls and doors are given to the
routine only when they are marked, and water always.

#### The light the player carries

Every frame, for each player character, the game adds a moving light to the level and registers a [special
light](model-drawing.md#the-lights-of-an-object) for the models (`0043a030`). So there are two lights.

The light for the walls is placed like this:

- It starts 64 level units above the player's feet, and is placed 80 units ahead of that point, along the player's
  heading.
- The line segment between the two points is traced through the level's solids (`004c4560`), with every model at its
  current position. A wall in the way stops the light where the trace hits it.
- The radius is 384. The widening is a new number from 32 to 39 in every frame, so the light flickers.
- The colour is 255, 224, 180.

The light for the models is placed like this:

- It starts 32 units above the feet and goes straight up to 110.375 units above them, or to the ceiling.
- From there it goes 32 units horizontally, or as far as a wall lets it. The direction is 22.5 degrees clockwise, seen
  from above, from the direction towards the camera.
- It has the same colour and a range of 384 level units.
- It is not tested for occlusion from a model, as the lights of the level's files are.

Steam has the same routine with the same numbers (`00446970`), except for the colour, which is 255, 224, 224. Where
there is terrain, both versions do something else, and they differ from each other
([terrain-drawing.md](terrain-drawing.md#the-light-the-player-carries)).

#### The lights of effects

Eight kinds of the game's effects, which are missiles and what they burst into, add a moving light where they are, in
every frame that they live (`0044f740`, Steam `00463610`). The light is warm or violet, with a radius of 160 to 191 and
a widening of 16 to 31, all drawn anew for each frame. It gets dimmer and smaller as a flare dies. [Lights of
effects](effects/lights.md) lists the kinds, the numbers and how long each lives. An effect also registers a special
light for the models, as a player character does.

#### Lights on circling objects

An event can set an object [circling round a point](event-instructions.md#objects-that-move) (opcode 91 of `004575d0`,
which lists the object by `00454270`). Every frame, the game moves each of these objects on along its circle, by the
speed that the event gave (`00453e30`). In two segments it also gives the object a moving light at its new position,
with a radius of 360 and a widening of 32:

- in segment 40, every circling object, of the colour 224, 224, 255;
- in segment 45, a circling item of number 212, the Shadow Crystal, of the colour 200, 128,
  255.

It registers no special light, so this light does not light the models.

One more routine adds moving lights (`00404e50`). It does so for listed objects that have a record which nothing in the
Collector's Edition is known to make.

### The light that props paint

A prop of some kinds, such as a torch or a lamp post, paints its light into the lightmap samples themselves when the
game makes it ([prop-lights.md](../formats/tables/prop-lights.md#painted-on-the-walls)). The game makes a level's props
after it has loaded the level, so the walls have that light from the first frame on.

The painting routine is given a position, the range of the light (`range` below) and a colour of three numbers up to 255
(`0044f560`, Steam `00463490`). It finds the level that the position is in (`00417580`) and converts the position to
level units (`00409eb0`). Then it walks the level's BSP tree from its first node (`0044f5d0`):

- At a node whose plane is further from the light than the light's range, it goes down only the side that the light is
  on.
- At any other node, it paints each of the node's faces (`0044f110`) and goes down both sides.

This is what happens on a face. `d` is the distance of the light from the face's plane. The Collector's Edition does
this in integer arithmetic:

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

So a wall takes the full colour only where the light touches it. The spot shrinks and dims linearly with the distance of
the wall: at half the range, it is half as wide and half as bright at its centre. `distance` is never less than the true
distance and is up to 12% more, which makes the spot an octagon. A sample is only ever raised, each of its three
channels on its own, and the result is truncated to the five, six and five bits of a sample.

This follows from the routine as it is:

- There is no occlusion test between the light and a face. A torch lights the front of the wall it hangs on, and also
  the back, if another room has a face there.
- A face takes the light from either side.
- Only the faces of the level's first model, whose tree starts at the first node, are painted. A door keeps its own
  light.
- The samples are painted at the positions `s0 + 64 k`, but the game draws sample `k` half a step further along both
  axes ([above](#lightmap-coordinates)). So the spot is seen 32 units from the foot of the light, along both lightmap axes of
  each face.

Steam does the same with fractional numbers where the Collector's Edition uses integers. Its radius is not truncated to
an integer, which makes a spot wider by less than one unit.

## Textures and their mip levels

The game keeps wall textures in a cache of Direct3D textures (`004149c0`), in three pools by size. The size of a pool,
in number of textures, is one of two, set for each segment (`0040cdd0`): 18, 92 and 142 textures of 512, 256 and 128, or
2, 32 and 66. A full pool evicts its entries in turn.

Each of the four mip levels of a `.twd` texture becomes a Direct3D texture of its own, with one level, in R5G6B5. The
game chooses **one mip level for a whole face** (`00538020`). The choice depends on the reciprocal of the depth of the
face's nearest vertex, times a factor that is kept with the view:

| At least | Level |
|---|---|
| 1.0 | 0, the largest |
| 0.4 | 1 |
| 0.2 | 2 |
| less | 3 |

A detail setting moves the choice one mip level down, or moves it only from level 0 to 1. If the level does not ask for
this choice, mip level 0 is drawn everywhere.

## How a face reaches Direct3D

The game transforms and clips the vertices itself, and gives Direct3D 9 pre-transformed screen-space vertices
(`0040d9a0`). Each vertex is 40 bytes, with a position and reciprocal depth, a white diffuse colour, the fog factor in
the alpha of the specular colour, and two sets of texture coordinates. A face is triangulated as a fan (`0040d5d0`) and
drawn with `DrawPrimitiveUP`.

| State | Value |
|---|---|
| Stage 0 | The wall texture, first texture coordinates |
| Stage 1 | The lightmap, second texture coordinates; colour = texture × lightmap (`MODULATE`), clamped to 1 |
| Blending, alpha test | Off |
| Depth | Written and tested with `GREATEREQUAL`: the depth is the reciprocal of the distance, so nearer is greater |
| Filter of the wall texture | Anisotropic to the device's `MaxAnisotropy`, for magnification and minification, when the device's raster caps have `ANISOTROPY`; else linear |
| Filter of the lightmap | Linear |
| Mip filter | None: every texture has one level |

On a device without multitexturing, the game draws a face in two passes: first the lightmap (`0040d3c0`), then the
texture blended over it (`0040d720`).

## Doors

A door is a model of the level with an entity of its own, which [level.md](../formats/level.md#doors) describes. The
game keeps one number for where a door is, called its place here. The place is 0 when the door is shut, as the file has
it, and the entity's `d6maxmove` when the door is open.

- A door that slides keeps its place in its model's origin, along the door's axis. Every vertex of the model is drawn
  translated that far along the axis from its stored position.
- A door that rotates keeps its place as an angle, with 1024 units to a full turn, and keeps its origin at zero. A
  vertex `p` is drawn at `hinge + R · (p − hinge)`. The hinge is the entity's `d6rotx`, `d6roty` and `d6rotz`, and `R`
  rotates by the angle about the door's axis: about x from y towards z, about y from z towards x, about z from x towards
  y (`0040b220`, with the rotations of `0053e6a0`, `0053e6f0` and `0053e740`). The game takes the sine and cosine of the
  angle from lookup tables of 1,024 steps, so a door is drawn at whole steps only.

One routine moves a door, returns its place or sets it (`00452400`):

- When it is asked to open a door by an amount, it moves the place by that much towards `d6maxmove` and no farther, and
  reports when the door has arrived.
- When it is asked to shut a door, it does the same towards 0.
- A rotating door moves by whole steps. The amount is rounded to the nearest step, and a door that is asked to move by
  less than half a step does not move at all. This happens to a slow door in every frame that is short enough.
- A rotating door whose `d6maxmove` is 1024 or −1024 rotates on by the amount, whichever way it is asked to go, in the
  direction of the sign. Its place is wrapped into one turn.

Before the routine moves a door, it looks who is near the door, and pushes them, takes them along or waits:
[player-movement.md](player-movement.md#doors).

The game's events move doors, with a few
[instructions](../formats/tables/scene-tables.md#event-scripts-eventsdcl-and-eventscod) that are carried out a little in
each frame (`0045ae10`). An event gives a door a speed, and each frame the door moves by the speed × the frame's
milliseconds ÷ 35. So the speed is how far the door moves in 35 ms. A frame's time is the mean of the last seven frame
times, and at most 100 ms (`004608f0`).

The Collector's Edition has 392 triggers that give a door a speed. 246 of them give it 4, which opens a door with a
90-degree swing in 2.2 seconds. The others give between 1 and 16. Steam has two more of these triggers, which give 24.
[scene-logic.md](scene-logic.md#doors) describes what each instruction does with a door.

After the walls of the level, the game goes through the doors and draws those that it takes to be visible (`0040b8d0`).
While it draws a rotating door, it rotates the planes of the door's faces with the door, and restores them afterwards.

A face's texture and lightmap coordinates are computed from the vertex's stored position (`0040ab30`). For a door that
slides, the texture's anchor is moved along with the door. For a door that rotates, the vertex is rotated back first. So
a door carries its texture and its light with it, and its lightmap stays the one that was baked with the door shut.

When the game reads a level, it expands the bounding box of every rotating door so that the door is inside the box at
any angle. In the directions perpendicular to the axis, the box extends `floor(√2 · d + 1)` from the hinge on either
side. `d` is the farthest that the box extended from the hinge along either of those two directions (`00408e70`).

A door occludes a light from an object according to the door's position at that moment, see
[model-drawing.md](model-drawing.md#the-lights-of-an-object).

Both versions have the same code. Steam reads the entities at `0040ba50`, moves a door at `004674e0` and carries out the
events' instructions at `00474c20`, with the same 35 ms. It differs [in two places](scene-logic.md#the-steam-version)
where it looks who is in a door's way.

## Water

A face with texture flag `0x8000` is water or lava. The texture that the face names is not drawn. Instead, the face is
drawn as a reflective surface:

- an environment map from the `waterart` folder, sampled according to the direction that the face is seen from,
- perturbed by a bump map of waves that scrolls and rotates with the clock,
- lit by the face's lightmap,
- alpha-blended over what is behind it.

### Surfaces

When the levels of a segment are loaded, the game makes one water surface for each face of a level whose side field is
0, whose texture field is not negative and whose texture flags have `0x8000` (`0053e820`, `0053ee30`). Flag `0x2000`
alone makes no surface.

The water faces of the shipped levels come in pairs, one for each side on the same vertices. The 7,530 faces of either
version, in 13 levels, make 3,765 surfaces: 3,744 are horizontal, 6 slope and 15 are vertical. All of them have
lightmaps of 16 by 16 samples or less. All are in the first model of their level, which no door moves. A surface made
from a door's face would stay at its stored position.

A surface keeps its bounding box and centre, its neighbour across each edge, and the dominant axis of its plane's
normal. Its mesh is the face tessellated into quads of 64 level units (`0053f270`). A vertex has:

- a position in world units, 16 to the level unit, relative to the surface's centre;
- a first set of texture coordinates, for the bump map: the world's x and z divided by 16,384, each relative to a
  multiple of 16,384. So the bump map tiles every 1,024 level units along x and z, whichever way the surface faces;
- a second set, for the lightmap: [those of a wall](#lightmap-coordinates), but the height of every vertex is taken to be that of
  the surface's highest vertex.

When the traversal of the level comes to a water face that it would draw, it passes the face on, and the face's surface
is marked as visible (`0053ea20`). The visible surfaces are drawn by a routine that the frame routine calls right after
the one that draws the level, its doors and its props (`0053ed90`, `00442b90`, `0052e6a0`).

### Two ways of drawing

At start-up the game queries the device (`00402f80`). If the device has vertex and pixel shaders of version 1.1, and the
game's four shader files load, water is drawn with shaders. Otherwise the game displaces the vertices of the mesh
itself, in waves that it computes each frame (`005401b0`). This page describes the shader path, which any GPU made since
2002 takes. The water of a level uses `shaders\BumpWaveF.vso` and `shaders\BumpWaveP.pso`.

The same routine loads two textures:

- The environment map: the file of `waterart` that [the segment
  names](../formats/tables/segment-table.md#settings-of-a-segment), or `skywrapE.bmp` until a segment names one, with a
  full mip chain down to one pixel. The four images are 32-bit BMP files whose fourth byte is an alpha channel that the
  artists made:
  - 0 to 31 in `poolwater00.bmp`,
  - 21 to 55 in `lavawater00.bmp`,
  - 15 to 46 in `sewerceilingB01.bmp`,
  - up to 162 in the clouds of `skywrapE.bmp`.
- The bump map: `waterart\WaterbumpB01.bmp`, 512 by 512 pixels at 8 bits a pixel, read as a height map without its
  palette (`00402dc0`). The game makes a du/dv texture from it, with two signed bytes a texel and one mip level. The
  first byte is the height of the texel on the left minus the height of the texel on the right. The second is the height
  of the texel above minus the height of the texel below. Both wrap at the image's edges, and each is truncated to a
  byte. The steepest slope of the shipped image is 89 of 127.

### Render states

One routine sets the render states for water (`00403390`), and another gives the shaders the matrices of a surface and
the camera position (`00403b50`).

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

### How water is shaded

The clock is the game's count of seconds (`00b324e0`), which wraps to zero at 3,600. `odl::level::WaterMotion` takes a
clock that does not wrap. With t as the value of the clock:

- the bump-map coordinates scroll by the fractional parts of 0.024 t and 0.03 t;
- the waves rotate by an angle a of 7 t radians.

For a pixel, U and V are the slopes that the bump map has there, as numbers between −1 and 1. E is the unit vector from
the point of the surface to the camera, with y up. The vertex shader computes E at each vertex, and the device
interpolates it between the vertices.

1. The environment map is sampled at u = 0.5 − E.x + 0.04 (U cos a + V sin a) and v = 0.5 − E.z + 0.04 (V cos a − U sin
   a). So water that is looked straight down on reflects the centre of its environment map. The lower the camera, the
   further from the centre the map is sampled, along the horizontal direction of view. With the camera at the height of
   the water, it is a whole image further.
2. The surface normal tilts by 0.02 (U cos a − V sin a) towards x and by 0.02 (U sin a + V cos a) towards z, neither
   less than 0. f says how much the surface faces the camera: it is E.y plus each tilt times the component of E along
   it, between 0 and 1.
3. Colour = environment map × (1 − f) + (0.5, 0.45, 0.35) × the map's alpha, clamped to 1, times the lightmap.
4. Alpha = 0.75 × (2 − f), clamped to 1. It is 0.75 for water that is looked straight down on. It is 1 when the camera
   is less than 42 degrees above horizontal water, or below it.

So water shows its environment map at grazing angles. Where it is looked down on, it shows a warm grey specular
highlight, as strong as the map's alpha, with a quarter of what is under the water.

### The Steam version

Steam has the same images and the same shader files, byte for byte, in `WaterArt` and `Shaders`. Its routine that sets
the device up for water uses the same numbers (`00404c80` loads the textures).

## Fog

A segment gives its levels two ranges of fog and a rule for the colour of the fog
([segment-table.md](../formats/tables/segment-table.md#settings-of-a-segment)). In the formulas below, `left` is how
much of its own colour a point keeps. The rest is the colour of the fog.

The first range is for what the game transforms itself, which is walls and doors. It goes by the view-space depth of a
point, measured along the camera's view direction. One of its numbers is 10 world units, which is 0.625 level units. The
game gives each vertex the reciprocal of a tenth of its depth (`0040d9a0`), and computes the fog factor of the vertex
from that and from the two numbers of the range, each divided by 16 (`00551c30`):

```
factor = 1 − (depth − 0.625 start) / (0.625 end − 0.625 start)        between 0 and 1
```

Direct3D interpolates the fog of a face's vertices across the face. Before this, the Collector's Edition shortens the
end of the range by the view distance ([segment-table.md](../formats/tables/segment-table.md#settings-of-a-segment)).
Steam does not, and computes the same sum (`00585720`).

The second range is for what Direct3D transforms, and it is in world units. The vertex shaders of
[models](model-drawing.md#lighting-formulas) and of [water](#how-water-is-shaded) compute the fog factor of a vertex from this
range and the vertex's distance from the camera:

```
factor = 1 − max(distance − start, 0) / (end − start)                 between 0 and 1
```

With either formula, a range that ends before it starts leaves everything clear.

The fog also has an opacity, from 0 to 255 (`00604b88`). The five routines that give a vertex its fog factor multiply
the factor by the opacity and add the amount by which the opacity falls short of 255. So a wall takes that share of its
fog:

```
left = 1 − (1 − factor) × opacity / 255
```

The opacity does not apply to what Direct3D transforms. It is 255 everywhere except under water.

A closed level mostly has the ranges 4096 to 6552 and 40960 to 82178:

- Its walls fade from a depth of 2,560 level units to 3,744 in the Collector's Edition, and to 4,095 in Steam.
- Its props and its water fade from a distance of 2,560 units to 5,136.

Two halls have a near fog of their own, whose fade ends at some 2,000 units. In the levels under the sky, the fade
begins at 960.

The colour of the fog comes from the rule and the time of day
([segment-table.md](../formats/tables/segment-table.md#the-colour-of-the-fog)). In a closed level it is black. The
framebuffer is cleared to this colour. Over a level under the sky, the game then draws [the
sky](sky-drawing.md#where-there-is-a-sky) before the level.

While [the camera is under water](sky-drawing.md#under-water), every level has [the same
fog](../formats/tables/segment-table.md#settings-that-change-during-play) in place of its own:

- The colour is that of rule 4, a dark green at every hour.
- The range is 0 to 640 for the walls, and −25600 to 25600 for what Direct3D transforms.
- The opacity is 170.

So the walls fade from the camera to a depth of 400 level units, nearer by the view distance in the Collector's Edition,
and keep a third of their colour beyond that. Props and water have half their colour at the camera and none past 1,600
units.

## What this engine does

`odl::level::LevelMesh` holds the walls of a level. The faces are chosen as above, and each is triangulated as a fan
with the texture coordinates above. The triangles are in batches by model and texture, with every model at its stored
position. In the game's left-handed world, the vertices of a face wind counter-clockwise on the screen. The mesh
reverses the winding of its triangles, because that is what the renderer takes as front-facing.

`odl::level::doors_of` gives the doors of a level. `Door::placement` gives the transform of a door's model at a place,
as a rotation and a translation. `Door::nearer_open` and `Door::nearer_shut` move a place as the game does. The angle is
not rounded to whole steps: a door moves by any amount, however small, and is drawn at its exact angle.
`odl::render::LevelRenderer::draw` takes a world transform for each model and draws the model's batches with it, with
the texture and lightmap coordinates of the mesh.

The mesh has one lightmap atlas for the whole level. The samples of every drawn face are brightened as the game
brightens them and packed side by side in one texture. A vertex's lightmap coordinates are those of the game, in
samples, offset to the place of the face's samples in the atlas.

- There is no padding between the samples of one face and those of the next, because no face of the shipped levels
  reaches the edge of its own samples. A level made otherwise would show the light of neighbouring faces there, where
  the game shows what the driver left.
- A face whose lightmap is too large for the game is skipped, as the game skips it.
- A face without samples, or a level without lightmap files, is drawn at full brightness. What the game draws of a level
  that it loaded without lightmaps has not been looked at.

`odl::level::paint` paints a light on that lightmap as the Collector's Edition paints it on
the samples, by the BSP tree of the level, and `odl::level::wall_lights` gives the lights
that a placed prop paints. The mesh records where each face's samples are
(`LevelMesh::patches`).

`LevelRenderer` draws the level with Vulkan. It differs from the game where the result is the same or better:

- The GPU transforms and clips. Back faces are culled by the winding of their triangles.
- A texture is one Vulkan texture with the four mip levels of the `.twd`. The GPU selects between them per pixel and
  filters between two levels (trilinear). The game's choice of one mip level for a whole face shows as a jump in
  sharpness from one face to the next. Within a mip level the filter is the same as the game's: anisotropic to the
  device's limit.
- Colours are expanded from RGB565 to eight bits a channel, those of the lightmap too. The
  game converts its lightmaps to RGB555 on a display of that format.
- The lightmap is one texture, filtered linearly as the game's are.

`LevelRenderer::lightmap_offset` moves the light along both lightmap axes of every face. At
`odl::level::lightmap_correction`, a quarter of a sample, it puts the samples where the level compiler took them, and
the faces still stay inside their own samples. At zero, the light is where the game draws it.

The props of a level are drawn after its walls by `odl::render::ModelRenderer`, which takes any number of models and a
list of instances, each with its world transform ([model-drawing.md](model-drawing.md#the-transform-of-a-prop)).
`odl::level::placed_props` makes that list from the level's object file ([level.md](../formats/level.md#props)). The
alpha-blended groups of all props are deferred to one pass after everything else, as in the game. These things are not
as in the game:

- A prop is lit by every light of the level's files and of its props that reaches it, where the game keeps two
  ([model-drawing.md](model-drawing.md#what-this-engine-does)). A kind of prop that has light factors of its own is
  lit like any other. For the 2,995 props drawn in the 40 levels of the Collector's Edition:
  - 1,504 have more than two lights, 30 at most,
  - 298 have none; those are black here, as the game draws a model that no light reaches,
  - 1,072 take the light of a prop,
  - 235 have lights that reach their bounding sphere but not its centre, so that only the surfaces that face those
    lights are lit.
- The walls take the light that props paint on them
  ([above](#the-light-that-props-paint)). In the 40 levels of the Collector's Edition 314
  props paint, in 33 of the levels, and raise 187,522 samples, 13 of them on water; 16 of
  the props raise none.
- Every prop starts in the animation that the game starts it in, off, and loops it: a trap's blades swing and a flag
  waves, and all props of a model are in one pose. A prop that is turned on or off plays what the game has it play
  ([prop-animation.md](prop-animation.md#what-this-engine-does)), in a pose of its own. A prop with a second model
  shows that model while it is on, with its bounding sphere for the lights.
- A prop that the game [sets down](../formats/level.md#props) is where it comes to rest,
  and its lights are where that puts them.
- The flame of a torch or a fire is the
  [emitter](../formats/tables/prop-lights.md#particle-emitters-of-props) that the prop carries, which
  `odl::scene` makes and draws with the [effects](effects/README.md).
- Occlusion by walls: every prop of the level is drawn in every frame.

`LevelMesh` also holds the water. The faces that make surfaces in the game come after the walls, with the bump-map
coordinates above in place of a wall's texture coordinates, and with their samples in the level's lightmap.
`odl::level::WaveBumpMap` makes the bump map from the height map of the game's image, and `odl::level::WaterMotion`
gives the scroll offset and the rotation at a time. `LevelRenderer::draw_water` draws the water as above, after the
walls and the props. It differs from the game in these ways:

- The direction to the camera is computed per pixel. The game's is exact at the vertices of
  its mesh and a little short between them.
- A level is placed at the world's origin here, and its bump-map coordinates are laid out
  from there. In the game a level's position in the world shifts the pattern.
- `odl::level::paint` paints a light on the samples of water as on those of a wall, since
  the game paints every face of a node alike.

Moving lights are handled by these:

- `odl::level::MovingLight::on` gives what a moving light gives a point of a face.
- `odl::level::PlayerLight` gives the two lights of a player character, with the colour of either version.
- `odl::level::trace` traces a line segment to the first solid in its way.
- `odl::effects::Light::on_walls` is the moving light of an effect
  ([lights of effects](effects/lights.md#what-this-engine-does)).
- `LevelRenderer::lights` takes the moving lights of a frame, including those that [an event has given a
  prop](event-instructions.md#effects-sounds-and-lights).

The shaders of the walls and of the water evaluate the rule per pixel and output, channel by channel, whichever is
greater: the lightmap or the lights. For that, every vertex of the mesh has the normal of its face's plane and the
face's two lightmap axes, which the renderer rotates with a door. The shaders differ from the game in these ways:

- The light is evaluated at each pixel's own position, with distances that are not rounded and colours that are not
  truncated to the bits of a sample. The game evaluates it at the samples, 64 units apart, shows it half a step off, and
  lets the filter interpolate between them. So a small light near a wall is a few blurred squares in the game and a
  round patch here.
- Every light is tried on every face. Nothing is marked, and there is no limit of 1,024
  faces.
- A trace stops exactly where it hits a wall.

`odl::level::fog_of` makes the fog of a level from its segment's settings and a colour, with the end of the walls' range
as either version has it. `Fog::factor` is the formula above. `fog_under_water` makes the fog of a camera under water.
`Fog::wall_opacity` is the opacity as a fraction of 1, and `Fog::on_wall` is the formula with the opacity.
`LevelRenderer::fog` and the `fog` of a `ModelRenderer` view take the fog.

All of the fog is computed per pixel: the walls by their view-space depth, the water and the models by their distance
from the camera. A wall that crosses the start of the fog is clear up to that point, where the game's wall fades from
its vertices.

A `LevelScene` is told whether the camera is under water (`under_water`). The game says so while the top of the player
that it follows is below the surface. The viewer, whose camera follows nobody, says so while its camera is below the
surface.

The code does not yet draw these:

- Water as a device without shaders draws it.
- Only what is visible: every wall of the level is drawn in every frame.

## Open points

- How the game tells that a door is visible (`0040b960`).
- What a door does to the props in its way.
- What a bit is that each vertex of a face has. It is kept with the level, and the face routine copies it to the vertex
  before clipping.
- What makes a level ask for the choice of a mip level.
- What the game draws of a level whose lightmap files are missing.
- Whether a trace that hits a wall ends on the wall or a little before it (`004c47a0`), and
  so how near a wall the player's light can come.
- What a special light does with the second number that the player's light for models is registered with, which is 16
  times the widening of the light for walls.
- The fog while the game changes it step by step (`0049ca10`).
- How a face that already has its lightmap texture comes to show a light that is painted later, as the game's events can
  paint one (`004575d0`). The routine that paints a prop's light marks none of the faces it paints.
- What the game's grid of lights does to the look of a level: which props a wide light
  misses.
- How the game's moving code sets a prop down: what it does on a ledge or on another prop.
- The gamma of the display: the game gives the device a ramp made from its gamma setting (`00413190`). Until that is
  known, a level here may be darker or lighter than on the game's screen.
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
- Steam, but for the doors, the water, the moving lights and the fog.
