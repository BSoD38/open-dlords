# How the game draws a level

Read in the executable of the Collector's Edition (1.5C); addresses are its own. Of the
Steam release [the doors](#doors), [the water](#water), [the moving
lights](#moving-lights) and [the fog](#fog) were compared.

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
tree (`0040c0f0`) and drawn by a routine of their own (`0040ab30`), each where its door
[stands at that moment](#doors).

## Which faces

`004054f0` draws one face.

- A face whose texture field is negative is not drawn: 3,217 faces of the 1.5C levels, most
  of them in the town.
- A face with texture flag `0x8000` or `0x2000` goes to [the water code](#water)
  (`0053ea20`), as its kind 1 or 2, and is not drawn as a wall. `0x8000` is on 7,530 faces;
  `0x2000` is on none.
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
which the face routine takes from the face's plane (`00404cd0`), `s0` and `t0` the place of
its first sample and 64 the distance between samples:

```
lu = (p · LS − s0) / 64 / 16
lv = (p · LT − t0) / 64 / 16
```

The place `s0 + 64 k` thus falls on the edge between texels `k − 1` and `k`, not on the
middle of texel `k`. Filtered, the game shows there the mean of two samples, and sample
`k` itself half a step further along both axes.

By what the samples themselves show, the level compiler took sample `k`
[a quarter of a step](../formats/level.md#where-the-samples-were-taken) past the place
`s0 + 64 k`. The game then shows a level's light a quarter of a step, 16 units, further
along both lightmap axes of each face than where it was worked out.

A face lies at least one sample inside its rectangle on every side: between 1 and width − 2
steps from the first sample. Drawn as above, a point of it takes its light from samples 0 to
width − 2 only, never from the texels beyond the face's samples.

### Moving lights

A level has up to 31 lights that are not in its lightmaps. Each has a place, a radius, a
number that widens its reach, and a colour. `0044e500` adds one. The frame routine removes
them all (`0044e580`) and whatever wants a light adds it anew, so a light lasts one frame.

At the start of a frame the game goes down the world's tree for each light and marks the
faces of every node whose plane is within the light's radius and widening (`0044e3e0`,
`0044e440`). The faces of a [door](#doors) do not hang from that tree: each is marked by
its plane where the door stands (`0044ebb0`). Before it draws a marked face the game
copies the face's samples (`0044eb00`), raises the copy by the lights, and draws the face
with the copy. `0044e620` raises a wall, and [water](#water) as well; `0044ec50` raises a
door's face, with the plane and the lightmap axes turned as the door is. Removing the
lights gives every face its own samples back. Nothing more is raised once 1,024 faces have
copies.

With `N` and `p` the plane of a face, `L` the place of a light and `R` its radius, at
least 1:

```
d     = N · L − p
reach = min(R, R − |d| + widening)
```

A reach below 1 raises nothing. The light's foot on the plane is `L − d N`. For each
sample of the face, with `a` and `b` how far the sample is from the foot along the face's
two lightmap axes, in whole level units:

```
away  = max(a, b) + min(a, b) / 2        the half rounded down
value = (reach − away) × colour / R      where away is below the reach
```

Each of the sample's red, green and blue becomes the value where the value is more, cut
to the bits a sample has. A light is so at its brightest at its foot, `reach / R` of its
colour, and gone on an octagon `reach` away from it. Nothing asks whether a wall stands
between: a light shows on the far side of a thin wall, and on a face that looks away from
it.

The routine takes sample `k` to be at `s0 + 64 k`, which the game draws half a step
further along both axes ([above](#coordinates)). A moving light so shows 32 units from
where it was worked out.

The routine means to try only the lights that marked the face. As it is written, the test
passes every light on a face that has any mark, and every light but the first on a face
that has none. Walls and doors are handed to it only when marked, water always.

#### The light the party carries

Every frame, for each member of the party, `0043a030` adds a moving light to the level and
registers a [special light](model-drawing.md#the-lights-of-an-object) for the models.

The light of the walls starts 64 level units over the member's feet and stands 80 units
ahead of there, the way the member faces. The stretch between is followed through the
level's solids (`004c4560`), every model where it stands, and a wall in the way stops the
light where the stretch meets it. The radius is 384, and the widening a new number from 32
to 39 in every frame, so the light flickers. The colour is 255, 224, 180.

The light of the models starts 32 units over the feet and goes straight up to 110.375
units over them, or to the ceiling. From there it goes 32 units level, 22.5 degrees
clockwise, seen from above, of the way from there to the camera, or as far as a wall lets
it. It has the same colour and a range of 384 level units. It is not asked whether it sees
a model, as the lights of the level's files are.

The Steam release has the same routine with the same numbers (`00446970`), but for the
colour: 255, 224, 224. Where there is terrain both do otherwise, and differently from
each other; that was left for the overworld.

Three more routines add moving lights: one for what flies and flares (`0044f740`), one for
things that move in segments 40 and 45 (`00453e30`), and one for listed objects that have
a record which nothing in the Collector's Edition was found to make (`00404e50`). They
were not read through.

### The light that props paint

A prop of some kinds, a torch or a lamp post, paints its light into the samples themselves
when the game makes it ([prop-lights.md](../formats/prop-lights.md#painted-on-the-walls)).
The game makes a level's props after it has loaded the level, so the walls have that light
from the first frame on. The routine (`0044f560`, Steam `00463490`) is given a place, how
far the light reaches, and a colour of three numbers up to 255. It finds the level the place
is in (`00417580`), takes the place into level units (`00409eb0`), and goes down the level's
tree from its first node (`0044f5d0`): past a node whose plane is further from the light
than the light reaches it takes only the side the light is on, and at any other node it
paints each of the node's faces (`0044f110`) and takes both sides.

On a face, with `d` the distance of the light from the face's plane, counted in whole
numbers as the Collector's Edition does:

```
reach  = max(reach, 1)
radius = reach − |d|                  nothing is painted when this is less than 1
foot   = the light's place, moved onto the plane

for sample k, l of the face, at s0 + 64 k and t0 + 64 l on its lightmap axes:
    a, b   = how far the sample is from the foot along each axis
    away   = max(a, b) + min(a, b) / 2
    if away < radius:
        sample = max(what it was, colour of the light × (radius − away) / reach)
```

So a wall takes the full colour only where the light touches it, and the spot shrinks and
dims evenly with the distance of the wall: at half the reach it is half as wide and half as
bright at its middle. `away` is never less than the true distance and up to 12% more, which
makes the spot an octagon. A sample is only ever raised, each of its three colours by
itself, and the result is cut to the five, six and five bits of a sample.

What follows from the routine as it is:

- Nothing asks whether a wall stands between the light and a face. A torch lights the back
  of the wall it hangs on, where another room has a face there, as it lights the front.
- A face takes the light from either side.
- Only the faces of the level's first model are painted, whose tree starts at the first
  node: a door keeps its own light.
- The samples are painted at the places `s0 + 64 k`, and the game draws sample `k` half a
  step further along both axes ([above](#coordinates)). The spot is seen 32 units from the
  foot of the light, along both lightmap axes of each face.

The Steam release does the same with fractions where the Collector's Edition counts in
whole numbers: its radius is not cut to a whole number, which makes a spot wider by less
than one unit.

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

## Doors

A door is a model of the level with an entity of its own, which
[level.md](../formats/level.md#doors) describes. The game keeps one number for where a door
is, its place: 0 when the door is shut, as the file has it, and the entity's `d6maxmove`
when it is open.

- A door that slides keeps its place in its model's origin, along the door's axis. Every
  corner of the model is drawn that far along the axis from where the file has it.
- A door that turns keeps its place as an angle, 1024 to the full turn, and its origin at
  zero. A corner `p` is drawn at `hinge + R · (p − hinge)`, where the hinge is the entity's
  `d6rotx`, `d6roty` and `d6rotz` and `R` turns by the angle about the door's axis: about x
  from y towards z, about y from z towards x, about z from x towards y (`0040b220`, with the
  turns of `0053e6a0`, `0053e6f0` and `0053e740`). The game takes the sine and cosine of the
  angle from tables of 1,024 steps, so that a door is drawn at whole steps only.

One routine moves a door, tells its place or sets it (`00452400`). Asked to open a door by an
amount, it moves the place by that much towards `d6maxmove` and no farther, and says when the
door has arrived; asked to shut it, likewise towards 0. A turning door moves by whole steps:
the amount is rounded to the nearest, and a door asked to move by less than half a step does
not move at all, as a slow one is in every frame that is short enough. A turning door whose
`d6maxmove` is 1024 or −1024 turns on by the amount whichever way it is asked to go, in the
direction of the sign, and its place is kept within one turn. Before it moves a door the
routine looks at the creatures and props near it: a door pushes some of them along and stops
for others. That part was read in outline only.

What moves doors is the game's events, by a few
[instructions](../formats/scene-tables.md#event-scripts-eventsdcl-and-eventscod) that are carried
out a little each frame (`0045ae10`). An event gives a door a speed, and each frame the door
is moved by the speed × the frame's milliseconds ÷ 35: the speed is what the door moves in
35 ms. A frame's time is the mean of the last seven and at most 100 ms (`004608f0`). Of the
392 triggers of the Collector's Edition that give a door a speed, 246 give it 4, which opens
a door of a quarter turn in 2.2 seconds; the others give between 1 and 16. The Steam release
has two more of them that give 24.

After the walls of the level, the game goes through the doors and draws those it takes to
be in view (`0040b8d0`). It turns the planes of a turning door's faces with the door for as
long as it draws it, and puts them back. A face's place in its texture and on its lightmap
is worked out from where the corner is in the file: for a door that slides the texture's
anchor is moved along with the door, for one that turns the corner is turned back first
(`0040ab30`). A door therefore carries its texture and its light with it, and its lightmap
stays the one that was made with the door shut.

When it reads a level the game widens the box of every turning door so that the door is
inside it at any angle: across the axis the box reaches `floor(√2 · d + 1)` from the hinge
on either side, `d` being the farthest that the box reached from the hinge along either of
those two directions (`00408e70`).

A door hides a light from a thing by where the door is at that moment, see
[model-drawing.md](model-drawing.md#the-lights-of-an-object).

Both releases have the same code: the Steam release reads the entities at `0040ba50`, moves
a door at `004674e0` and carries out the events' instructions at `00474c20`, with the same
35 ms.

## Water

A face with texture flag `0x8000` is water or lava. The texture the face names is not
drawn. The face is drawn as a mirror: a picture of the `waterart` folder, looked up by the
direction the face is seen from, bent by a texture of waves that slides and turns with the
clock, lit by the face's lightmap and blended over what is behind it.

### Surfaces

When the levels of a segment are loaded, `0053e820` makes one water surface (`0053ee30`)
for each face of a level whose side field is 0, whose texture field is not negative and
whose texture flags have `0x8000`. Flag `0x2000` alone makes none. The water faces of the
shipped levels come in pairs, one of each side on the same corners: the 7,530 faces of
either release, in 13 levels, make 3,765 surfaces. 3,744 of them lie flat, 6 slope and 15
stand upright. All have lightmaps of 16 samples a side or less. All are in the first model
of their level, which no door moves; a surface made of a door's face would stay where the
file has it.

A surface keeps its box and centre, its neighbours across each edge, and which axis its
plane faces most. Its mesh (`0053f270`) is the face cut into squares of 64 level units.
A vertex has:

- a position in the world's units, 16 to the level unit, counted from the surface's centre;
- first coordinates, for the waves: the world's x and z divided by 16,384, each counted
  from a multiple of 16,384. The wave texture so comes round every 1,024 level units along
  x and z, whichever way the surface faces;
- second coordinates, for the lightmap: [those of a wall](#coordinates), with the height of
  every vertex taken to be that of the surface's highest corner.

The walk of the level hands each water face it would draw to `0053ea20`, which marks the
face's surface as seen. `0053ed90` draws the seen surfaces. The frame routine (`00442b90`)
calls it right after the routine that draws the level, its doors and its props
(`0052e6a0`).

### Two ways of drawing

At start-up `00402f80` looks at the device. Where it has vertex and pixel shaders of
version 1.1 and the game's four shader files load, water is drawn with shaders. Elsewhere
the game moves the vertices of the mesh itself, in waves it works out each frame
(`005401b0`). This page has the shaders' way, which any card made since 2002 takes. The
water of a level uses `shaders\BumpWaveF.vso` and `shaders\BumpWaveP.pso`.

The same routine loads two textures:

- The picture to mirror: the file of `waterart` that
  [the segment names](../formats/segment-table.md#settings-of-a-segment), or `skywrapE.bmp`
  until a segment names one, with every level of detail down to one pixel. The four
  pictures are BMP files of 32 bits a pixel whose fourth byte is an alpha the artists made:
  0 to 31 in `poolwater00.bmp`, 21 to 55 in `lavawater00.bmp`, 15 to 46 in
  `sewerceilingB01.bmp`, and the clouds of `skywrapE.bmp` up to 162.
- The waves: `waterart\WaterbumpB01.bmp`, 512 pixels a side and 8 bits a pixel, read as
  heights without its palette (`00402dc0`). The game makes of them a texture of two signed
  bytes a pixel and one level of detail: the height of the pixel on the left less that of
  the pixel on the right, and the height of the pixel above less that of the pixel below,
  going round at the picture's edges, each cut to a byte. The steepest slope of the shipped
  picture is 89 of 127.

### States

`00403390` sets the device for water, and `00403b50` gives the shaders the matrices of a
surface and the place of the eye.

| State | Value |
|---|---|
| Stage 0 | The wave texture, at the first coordinates moved by the slide |
| Stage 1 | The picture to mirror, where the pixel shader looks it up |
| Stage 2 | The lightmap texture of the surface's face, at the second coordinates, linear filter |
| Blending | Source alpha over one less source alpha |
| Alpha test, lighting, specular | Off |
| Culling | None: a surface is seen from above and from below |
| Depth | Written, and tested with `GREATER` where a wall has `GREATEREQUAL` |
| Fog | On, by the distance from the eye between the fog's start and end |

### What a pixel shows

The clock is the game's count of seconds (`00b324e0`), which goes back to zero at 3,600.
With t its value:

- the wave coordinates slide by the fractional parts of 0.024 t and 0.03 t;
- the waves turn by an angle a of 7 t radians.

For a pixel, let U and V be the slopes the wave texture has there, as numbers between −1
and 1, and E the direction from the point of the surface to the eye, of length 1, with y
upwards. The vertex shader works E out at each vertex and the device spreads it between
them.

1. The picture is read at u = 0.5 − E.x + 0.04 (U cos a + V sin a) and
   v = 0.5 − E.z + 0.04 (V cos a − U sin a). Looked straight down on, water mirrors the
   middle of its picture. The lower the eye, the further from the middle it reads, the way
   the eye looks across the ground: a whole picture further with the eye at the height of
   the water.
2. The water leans by 0.02 (U cos a − V sin a) towards x and 0.02 (U sin a + V cos a)
   towards z, neither less than 0. How much it faces the eye is f = E.y plus each lean
   times the part of E along it, between 0 and 1.
3. Colour = picture × (1 − f) + (0.5, 0.45, 0.35) × the picture's alpha, with nothing above
   1, times the lightmap.
4. Alpha = 0.75 × (2 − f), with nothing above 1: 0.75 looked straight down on, and 1 with
   the eye less than 42 degrees above level water, or below it.

The water so shows its picture where it is looked at from low down, and a glint of warm
grey as strong as the picture's alpha where it is looked down on, with a quarter of what
is under it.

### The Steam release

The Steam release has the same pictures and the same shader files, byte for byte, in
`WaterArt` and `Shaders`. Its routine that sets the device up for water (`00404c80` loads
the textures) uses the same numbers.

## Fog

A segment gives its levels two ranges of fog and a rule for the fog's colour
([segment-table.md](../formats/segment-table.md#settings-of-a-segment)). `left` below
is how much of its own colour a point keeps; the rest is the colour of the fog.

The first range is for what the game transforms itself: walls and doors. It goes by how
deep into the view a point lies, measured along the way the eye looks, and one of its
numbers is 10 world units, 0.625 level units. `0040d9a0` gives each vertex the reciprocal
of a tenth of its depth, and `00551c30` makes the fog of the vertex from that and from the
two numbers, each divided by 16:

```
left = 1 − (depth − 0.625 start) / (0.625 end − 0.625 start)        between 0 and 1
```

Direct3D spreads the fog of a face's corners over the face. The Collector's Edition
shortens the end by the view distance before this
([segment-table.md](../formats/segment-table.md#settings-of-a-segment)); the Steam
release does not, and works out the same sum (`00585720`).

The second range is for what Direct3D transforms, in world units. The vertex shaders of
[models](model-drawing.md#the-sums) and of [water](#what-a-pixel-shows) make the fog of a
vertex from it by the vertex's distance from the eye:

```
left = 1 − max(distance − start, 0) / (end − start)                 between 0 and 1
```

By either sum, a range that ends before it starts leaves everything clear.

A closed level mostly has 4096 to 6552 and 40960 to 82178. Its walls fade from 2,560
level units into the view to 3,744 in the Collector's Edition and to 4,095 in the Steam
release; its props and its water fade from 2,560 units away to 5,136. Two halls have a
near fog of their own, gone at some 2,000 units, and the levels under the sky begin to
fade at 960.

The colour comes from the rule and the time of day
([segment-table.md](../formats/segment-table.md#the-colour-of-the-fog)): black in a
closed level. The screen is cleared to it, and over a level under the sky the game then
draws [the sky](sky-drawing.md#where-there-is-a-sky) before the level.

## What the code here does

`odl::level::LevelMesh` holds the walls of a level: the faces chosen as above, each a fan
of triangles with the texture coordinates above, in batches by model and texture, every
model where the file has it. The corners of a face turn counter-clockwise on the
screen in the game's left-handed world; the mesh turns its triangles the other way, which
is what the renderer takes for the front.

`odl::level::doors_of` gives the doors of a level. `Door::placement` gives where a door's
model stands at a place, as a turn and a shift, and `Door::nearer_open` and
`Door::nearer_shut` move a place the way the game does. The angle is not rounded to whole
steps: a door moves by any amount, however small, and is drawn at the angle it is at.
`odl::render::LevelRenderer::draw` takes a place for each model and draws the model's
batches there, with the texture and lightmap coordinates of the mesh.

The mesh has one lightmap for the whole level: the samples of every face drawn, brightened
as the game brightens them, side by side in one picture. A corner's lightmap coordinates
are the game's, counted in samples and moved to where the face's samples lie in the
picture. Nothing separates one face's samples from the next face's, since no face of the
shipped levels reaches the edge of its own; a level made otherwise would show its
neighbours' light there, where the game shows what the driver left. A face whose lightmap
is too large for the game is left out, as the game leaves it out. A face without samples,
or a level without lightmap files, is drawn at full brightness; what the game draws of a
level it loaded without lightmaps has not been looked at.

`odl::level::paint` paints a light on that lightmap as the Collector's Edition paints it on
the samples, by the tree of the level, and `odl::level::wall_lights` gives the lights that a
placed prop paints. The mesh says where each face's samples are (`LevelMesh::patches`).

`LevelRenderer` draws them with Vulkan. It differs from the game where the result is the
same or better:

- The graphics device transforms and clips. Faces seen from behind are left out by the way
  their triangles turn.
- A texture is one Vulkan texture with the four levels of the `.twd`, and the device
  chooses between them for each pixel, filtering between two levels. The game's choice of
  one level for a face shows as a jump in sharpness from one face to the next. Within a
  level the filter is the game's: anisotropic to the device's limit.
- Colours are widened from RGB565 to eight bits a channel, those of the lightmap too. The
  game turns its lightmaps into RGB555 on a display of that kind.
- The lightmap is one texture, filtered linearly as the game's are.

`LevelRenderer::lightmap_shift` moves the light along both lightmap axes of every face.
At `odl::level::lightmap_correction`, a quarter of a sample, it puts the samples where the
level compiler took them; the faces stay inside their own samples then too. At zero the
light is where the game draws it.

The props of a level are drawn after its walls by `odl::render::ModelRenderer`, which
takes any number of models and a list of where each stands
([model-drawing.md](model-drawing.md#where-a-prop-stands)). `odl::level::placed_props`
makes that list from the level's object file ([level.md](../formats/level.md#props)). The
blended groups of all props wait for one pass after everything else, as in the game. What
is not the game's:

- A prop is lit by the lights of the level's files and by the lights that props carry,
  chosen and summed as the game does ([model-drawing.md](model-drawing.md#the-light)). A
  kind of prop that has light factors of its own is lit like any other. Of the 2,995 props
  drawn in the 40 levels of the Collector's Edition, 2,118 have two lights, 586 one, and
  291 none: those are black here, as the game draws a model that no light reaches. 858
  take the light of a prop. 234 have lights that reach their ball and not its centre, so
  that only the faces turned to those lights are lit.
- The walls take the light that props paint on them
  ([above](#the-light-that-props-paint)). In the 40 levels of the Collector's Edition 314
  props paint, in 33 of the levels, and raise 187,480 samples, 13 of them on water; 16 of
  the props raise none.
- Every prop holds the start of its model's own animation. Nothing moves, and a door or a
  chest is not in the state the game starts it in.
- No prop is set down on the ground. Most are stored where the game leaves them; 130 of
  the Collector's Edition are stored higher.
- The second model of a prop, the sprites of flames, and what is hidden by walls: every
  prop of the level is drawn in every frame.

`LevelMesh` also holds the water: the faces that make surfaces in the game, after the
walls, with the wave coordinates above in place of a wall's texture coordinates and with
their samples in the level's lightmap. `odl::level::WavePicture` makes the wave texture
from the heights of the game's picture, and `odl::level::WaterMotion` gives the slide and
the turn at a time. `LevelRenderer::draw_water` draws the water as above, after the walls
and the props. It differs from the game in this:

- The direction to the eye is worked out for each pixel. The game's is exact at the
  vertices of its mesh and a little short between them.
- A level stands at the world's origin here, and its waves are laid from there. In the game
  a level's place in the world moves the pattern.
- `odl::level::paint` paints a light on the samples of water as on those of a wall, since
  the game paints every face of a node alike.

`odl::level::MovingLight::on` gives what a moving light gives a point of a face, and
`odl::level::PartyLight` the two lights of a member of the party, with the colour of either
release; `odl::level::reached` follows a stretch to the first solid thing in its way.
`LevelRenderer::lights` takes the moving lights of a frame. The shaders of the walls and
of the water work the rule out for each pixel and show, colour by colour, whichever is
more: the lightmap or the lights. For that every corner of the mesh has the normal of its
face's plane and the face's two lightmap axes, which the renderer turns with a door. It
differs from the game in this:

- The light is worked out at each pixel's own place, with distances that are not rounded
  and colours that are not cut to a sample's bits. The game works it out at the samples,
  64 units apart, shows it half a step off, and lets the filter fill in between; a small
  light near a wall is a few blurred squares there and a round patch here.
- Every light is tried on every face. Nothing is marked, and there is no limit of 1,024
  faces.
- A stretch stops exactly where it meets a wall.

`odl::level::fog_of` makes the fog of a level from its segment's settings and a colour,
with the end of the walls' range as either release has it, and `Fog::left` is the sum
above. `LevelRenderer::fog` and the `fog` of a `ModelRenderer` view take it. All of it is
worked out for each pixel: the walls by their depth into the view, the water and the
models by their distance from the eye. A wall that crosses the start of the fog is clear
up to there; the game's fades from its corners.

It does not yet draw:

- The moving lights of what flies, flares and moves, and the lights of the `.lgt`.
- Water as a device without shaders draws it.
- Doors pushing what stands in their way, or stopping for it.
- Only what can be seen: every wall of the level is drawn in every frame.
- The monsters and items placed in a level.

## Open points

- How the game tells that a door is in view (`0040b960`).
- What a door does to the creatures and props in its way, and which of them stop it.
- A bit for each corner of a face, kept with the level, which the face routine copies to the
  corner before clipping.
- What makes a level ask for the choice of a level of detail.
- What the game draws of a level whose lightmap files are missing.
- Whether a stretch that meets a wall ends on the wall or a little before it
  (`004c47a0`), and so how near a wall the party's light can come.
- The second number that the party's light for models is registered with, 16 times the
  widening of the light for walls. What a special light does with it was not read.
- What the game does with more than one special light on a model: each member of the
  party registers one.
- The moving lights that the party does not carry, and all of them where there is
  terrain.
- The fog while the game changes it step by step (`0049ca10`), and what a camera under
  water sees.
- The routine that paints a prop's light marks none of the faces it paints. How a face that
  already has its lightmap texture comes to show a light painted later, as the game's events
  can paint one (`004575d0`), was not read.
- What the game's grid of lights does to the look of a level: which props a wide light
  misses.
- How the game's moving code sets a prop down: what it does on a ledge or on another prop.
- Which animation a prop is left in once the game has made it, for doors, chests and
  switches.
- The gamma of the display: the game gives the device a ramp made from its gamma setting
  (`00413190`). Until that is known, a level here may be darker or lighter than on the
  game's screen.
- Water without shaders: the waves the game works out itself, and the mesh it moves.
- The filters and the wrapping of the wave texture and of the mirrored picture, which the
  water's set-up leaves as they were. Linear, with levels of detail, and repeating is what
  the code here takes.
- Whether the loader keeps the fourth byte of a water picture as its alpha. It asks
  Direct3D's helper library for a texture with alpha, and that library is known to keep
  the byte of a BMP that has it set in any pixel; the code here does the same.
- What the game shows of water whose face has no lightmap texture. No shipped face is
  without one; here such water is in full light.
- What the frame draws after the water. Anything drawn later and standing under a surface
  is hidden by the depth the water wrote.
- Which water the second pair of shader files (`BumpWaveQ`) draws.
- The Steam release, but for the doors, the water, the moving lights and the fog.
