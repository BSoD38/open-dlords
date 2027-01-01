# Drawing the overworld

How the game draws the ground, the water, the plants and the buildings of the overworld. The files behind it are described in
[the terrain format](../formats/terrain.md).

`odl::terrain` and `odl::render::TerrainRenderer` implement this page ([what is built](#what-the-code-here-does)), and [the
viewer](../viewer/overworld.md) shows the result.

Lengths are in world units. A cell of the terrain's grid is 1,024 units wide, a tile 2 cells and a block 128 cells.

**Source:** the code of the Collector's Edition (1.5C), which the addresses belong to. From Steam the colour of the ground, the
daylight, the water, the fog and the light on props were compared, and [only a few numbers
differ](#the-two-releases).

## The frame

`00536c80` draws the terrain for a view:

1. It keeps the four by four blocks around the camera in memory (`00532b00`).
2. It traverses the quadtree of each block and decides which nodes to draw whole and which to
   draw as their children (`00534470`, by the rule in
   [terrain.md](../formats/terrain.md#level-of-detail)). A second traversal (`00534370`)
   visits the four edges of every node that is drawn whole (`005342f0`).
3. It sets the fog (`0040e6a0`) and draws [the sky](sky-drawing.md) (`0051b080`).
4. It sets the render states for the ground (`00410420`) and draws the chosen nodes
   (`00534af0`), a tile with `00535300`.
5. It draws the scenery (`00534820`, `00534910`).

A tile with water does not draw its water there. It queues a water quad, and the game's frame
routine (`00442b90`) draws the queued quads later with `00537020`, see [water](#water).

## A tile

A tile is nine points of the grid: its corners, the midpoints of its edges and its centre.
The game takes them in this order, in cells from the tile's corner of lowest x and z:

```
(0,0) (1,0) (2,0) (2,1) (2,2) (1,2) (0,2) (0,1) (1,1)
```

and draws a triangle fan of eight triangles about the last. A bigger node is drawn the same
way from nine of its own points.

### Texture coordinates

A point `dx` and `dz` cells from the tile's corner has, before the tile's rotation
(table at `0068275c`):

```
u = dx / 2        v = 1 − dz / 2
```

`v` is 0 at the texture's top, so an unrotated texture has its left at the tile's lower x and
its top at the higher z. `00410c20` then rotates and mirrors the coordinates by the tile's
[orientation word](../formats/terrain.md#orientation-of-a-tiles-texture):

- not mirrored, for each 90-degree rotation: `(u, v)` becomes `(v, 1 − u)`;
- mirrored: `u` becomes `1 − u` first, and each 90-degree rotation takes `(u, v)`
  to `(1 − v, u)`.

This orients the texture so that each of its corners shows the ground number the tile has
there, which is the rule of the format page read the other way.

A coordinate is not left at the texture's edge. The Collector's Edition insets one that is
exactly 0 or 1 by 1/512 (`00600a20`), half a texel of the 128-pixel mip level of a texture.
The Steam release clamps every coordinate between 1/32 and 31/32 (`00752310`), which crops
eight pixels off each side of the texture.

For a node bigger than a tile the coordinates are multiplied by the node's size in tiles
(`00682758`).

### The textures

`0052efb0` gives the texture of a number. The game keeps 224 of them at a time, each with
both of [its mip levels](../formats/terrain.md#textures-terrdatatex), and evicts the least
recently used. A node whose centre is more than 12,288 units from the camera is drawn with
the mip level of 128 pixels, a nearer one with that of 256 (`00535cb3`).

### States

`00410420` sets the render states for the ground: no blending and no alpha test, depth tested
and written, counter-clockwise triangles culled, linear filtering, anisotropic where the GPU
supports it, and mipmapping as a setting of the game says.

## The colour of the ground

`00536760` makes a vertex of each point (Steam `00566cb0`, with the same numbers). With
`S` the point's shade, `x` and `z` its cells, and `P` the image `terrmap/RGBBUMPMAP.BMP`,
64 by 64 pixels at 8 bits a pixel, read as raw values without its palette, `W` wide and
`H` high, top row first:

```
red   = S + P[(z mod H) · W + x mod W] × 0.140625 − 18
green = S + P[(x mod H) · W + z mod W] × 0.140625 − 18
blue  = S + P[(H − z mod H + 1) · W − x mod W] × 0.140625 − 18
```

each clamped between 0 and 255. The three channels so read the same image three ways: as it
is, with x and z swapped, and from the far corner backwards. A value of the image adds
between −18 and almost 18 to the shade, and the ground gets a faint colour noise that
repeats every 64 cells.

The sum for blue reads one row past the image's end where `z mod H` is 0, and one pixel
past it where `z mod H` is 1 and `x mod W` is 0. Both releases do, and show there whatever
lies in memory after the image.

The game counts the cells from the corner of the blocks it holds, which is a whole number of
blocks from the terrain's corner: for an image whose dimensions divide 128, the same as
counting from a block's own corner.

The colour is then multiplied by [the light of the day](#the-light-of-the-day), each channel
divided by 255 and truncated to an integer. The texture is multiplied by it.

### Lights

The second byte of a grid point, which the file leaves 0, is the light of light sources in
memory. `0052f350` applies a light of a position, a colour and a radius to the grid, at most
16 of them in a frame. It goes through the points of a square about the light, of one cell
more than the radius each way and 15 cells at the most. For every point within the radius of
the light, by its distance in all three dimensions, with `f` = 1 − distance / radius and `M`
the largest channel of the light's colour:

```
shade = the larger of the shade and M × f, at most 255
light = the larger of the light and 255 × f
```

each product truncated to an integer. A frame applies its lights before it draws anything
(`00442b90`), and `0052f260` puts the shades back and clears the lights before the next
frame's are applied. The Steam release's routine (`005612a0`) sets the light alone and
leaves the shade as it is.

Two routines hand it lights: the one for [the light the player
carries](#the-light-the-player-carries) and the one for the [effects that are
lit](effects/lights.md#what-it-lights) (`0044f740`, Steam `00463610`): a missile, or the flare
it ends in, lights the ground within 2,560 to 3,056 units of it, 16 for each unit of its
radius in a level, in its own colour. The [lights that props
carry](model-drawing.md#the-lights-that-props-carry) are not among them: a lantern of a town
lights the props beside it and not the ground it stands on.

Where the light byte `L` of a point is above 0, the Collector's Edition blends the colour
above, with the raised shade in it, with the colour before the light of the day:
`(L × own + (255 − L) × in daylight) / 255`, truncated. A lit point so shows its own colour
at night.

The Steam release blends towards a fixed pale blue of (81, 91.8, 191.25) in place of the
point's own colour, and by less the higher the sun is. With `w` going linearly from 0 at
midnight to 0.5 at noon and back (`00574350`), and the colour in daylight not yet truncated:

```
L' = L × (1 − w)
colour = (L' × pale blue + (255 − L') × in daylight) / 255
```

What else a raised shade changes is said where it is read: the [water](#water), the
[light on a prop](#the-light-on-a-prop) and the [ground cover](#a-sprite).

### The light the player carries

Where there is terrain the routine that gives each player character [a light in a
level](level-drawing.md#the-light-the-player-carries) (`0043a030`, Steam `00446970`) makes two
lights as well, with other numbers and without the flicker. Nothing is traced against walls.

- **On the ground.** A light 1,024 units above the player's feet and 1,280 ahead along the
  player's heading, of the colour 255, 224, 180 and a radius of 10,432 units. In the Steam
  release the radius is 12,288.
- **On the models.** A [special light](model-drawing.md#the-lights-of-an-object) that starts
  512 units above the feet, goes up to 1,766 above them, and from there 512 horizontally,
  22.5 degrees clockwise, seen from above, of the direction to the camera. It has the same
  colour and a range of 10,432 units.

The Steam release takes the colour by the hour, from the pale blue at midnight halfway to
255, 224, 224 at noon: `w × (255, 224, 224) + (1 − w) × pale blue`. Its light on the models
has half of that, each channel truncated to an integer (`004a2870`), and a range of 9,216
units.

## The light of the day

`0051ac40` makes the colour the ground is multiplied by (Steam `0053e960`). With `d` the
[daylight](../formats/tables/segment-table.md#the-colour-of-the-fog) from 0 to 1 and `n` = 1 − d:

```
light = 160 d + 96, between 32 and 255
red = green = light − 32 n        blue = light
```

Noon is white and midnight (64, 64, 96): a quarter of noon's red and green, and more of its
blue. The Steam release has `112 d + 144`, which makes its midnight (112, 112, 144).

A second colour is lifted towards white, `C + 32 (1 − C / 255)` for each channel, and lights
[the water](#water).

### The red sky

While the game is in segment 0 and the position its frame routine goes by (`0311d360`) lies
in the south-west of the terrain, at x below 393,216 and z below 786,432, three blocks by
six, the game has another sky and lights the ground red: red is 96 and green and blue are
`96 − 32 n`, whatever the hour. The Steam release has 128 for 96. The fog changes there too,
see [fog](#fog).

## Roads

`00534ec0` draws a tile with a road a second time, over its ground: with frame `piece` of
`roadway/roadway.al8`, oriented by the road's own rotation and mirroring as the texture is by
the tile's, in the same colours, alpha-blended by the frame's alpha. A piece of 14 or more is
not drawn; the file has 14 frames.

## Water

A tile with the water flag gets a water quad of two triangles over its four corners
(`0051b6a0`), each at the water height of its grid point. The heights differ from corner to
corner: the water follows the ground's slopes rather than lying horizontal. In the
Collector's Edition no quad of the 97,423 has four equal heights, and half of them span
more than 200 units.

The corners are taken as (x, z + 2), (x + 2, z + 2), (x, z), (x + 2, z) and drawn as a
triangle strip (table at `00660ff0`), so the two triangles share the diagonal between the
corner of lowest x and z and the one of highest.

A corner's vertex colour is `(108, 162, 135) × S / 255` in integers, with `S` the shade of
its grid point, times the lifted [light of the day](#the-light-of-the-day), divided by 255
and truncated. Its alpha is 255. The shade is the one a [light source](#lights) has raised,
so in the Collector's Edition the water is brighter near the player. Nothing is blended in
by the light byte.

`00537020` draws the quads as [the water of a level](level-drawing.md#water) is drawn, with
the same two textures, clock and states, and with these differences:

- The shaders are `shaders\BumpWaveFQ.vso` and `shaders\BumpWavePQ.pso`. They do what the
  level's pair does with the vertex colour in place of the lightmap, clamped to 1.
- The bump-map coordinates are the world's x and z divided by 16,384, each relative to a
  multiple of 16,384.
- The environment map is `skywrapE.bmp` in all four segments of the terrain.

## The scenery

The game makes a block's [scenery](../formats/terrain.md#scenery-terrdataobj) as it reads
the block (`00531aa0`): an object with a model for each prop, and the sprites in groups, a
group to each square of 4,096 units. This is about the props. The leaves of a tree are
part of its model and are drawn [with it](model-drawing.md#leaves). The sprites are
[the ground cover](#the-ground-cover).

### A prop

The number in the file is a record of `D6PROP.DAT`, which names the model. Both releases
place the same 36 kinds: trees, bushes, ferns, mushrooms, boulders, rocks and spires of
rock. The model table gives none of their models an animation, and the animation in the
file of a tree or a bush holds it still, so a prop of the scenery is static. What moves of
a tree is its leaves.

- **Scale.** The scale of [the model](../formats/tables/model-table.md) times the scale in the file.
  The Steam release takes 0.5 for the scale in the file at one place, from 836,608 to
  844,800 along X and from 1,548,288 to 1,559,552 along Z (`00563820`). A fern and a tree of
  its files stand there, the tree with a scale of 2.02.
- **Rotation.** About the up axis alone, as for [a level's
  prop](model-drawing.md#the-transform-of-a-prop).
- **Height.** A height of exactly 0 stands for the ground's: the routine that makes an
  object puts it on the ground under it (`0050e7e0`). Any other height is kept. A kind is
  of one sort or the other throughout. Bushes, ferns, mushrooms and one conifer are left to
  the ground. Trees, boulders and rocks have a height of their own, which lies under the
  ground at their position: by 128 units at the least, about 1,000 as a rule and tens of
  thousands for the spires. Such a model is sunk into the ground, so that its foot is not
  seen above a slope.
- **Bounding sphere.** That of the model at its position, computed once
  ([model-drawing.md](model-drawing.md#the-lights-of-an-object)). The large bush, kind 17,
  has its radius set to twice the larger of its kind's radius and height afterwards, 8,192
  units, and keeps the computed centre (`00531aa0`). The Steam release does the same for
  kind 11, a large bush in snow, which the scenery of neither release has.
- **Width.** A prop is as wide as its kind's radius to [what walks into
  it](creature-behaviour.md#collisions). The Steam release widens thirteen kinds of tree by
  their scale (`00563820`): the kinds 16, 18, 21 to 23, 60, 65 to 68, 70, 73 and 74 get
  0.9 times the scale in the file times their radius, where that is more than the radius.
  Its trees are larger than those of the Collector's Edition, with scales up to 2.48, and
  5,766 of its 5,820 trees of those kinds are widened so, by up to 2.23 times.

The height of the ground at a point (`00533c80`) is that of the triangle under it. A cell of
the grid is split in two by the diagonal that goes to the centre point of its tile, which
gives the eight triangles a tile is [drawn with](#a-tile).

### Which props a frame draws

The game keeps the objects of the terrain by squares of 4,096 units. For a frame it marks the
squares under the ground it draws and two squares around them (`005346b0`), and those within
16,384 units of the camera (`00534820`), and takes the props of the marked squares that lie
within the view distance, 4,096 objects at most (`00534910`). Some hundreds are in a view.

A prop whose bounding sphere lies outside one of the six planes of the view frustum is culled
(`0048d990`). The far plane is at the [view distance](#fog) `V`.

A prop fades out before the view distance (`0048df40`, Steam `004a5080`). Up to
`V − 8,192` units from the camera, measured to the prop's position, it is drawn opaque.
From there its opacity falls linearly, to zero at `V − 2,048`, where the game stops
drawing it. A fading prop is alpha-blended over what is behind it by that opacity
(`00471930`). The [fog](#fog) has left a twentieth of a prop at the fade start in the
Collector's Edition, and hides it before the fade end; in the Steam release it has left a
tenth at the start and a fortieth at the end.

### The light on a prop

A prop is lit as [any object](model-drawing.md#the-sun) outdoors: by a light the game makes
for it alone, from the colour of [the day](#the-light-of-the-day), the size of its bounding
sphere and the shade of the ground under the sphere's centre.

The shade is taken from the grid's point at the corner of the centre's cell and the
eight points around it (`00532dd0`): the point's own shade eight times, each of the
others once, and a sixteenth of the sum. A point outside the blocks the game holds
counts as the centre one.

The game reads the shade anew in every frame, after the [light sources](#lights) of the
frame have raised it. In the Collector's Edition a prop near the player so has a brighter
sun by night; in the Steam release, where a light source leaves the shade, it has not.

Besides the sun a prop takes the [lights around it](model-drawing.md#the-sun) as any object
does: those that props carry, and the special lights of the player and of the
[effects](effects/lights.md#what-it-lights).

## What is placed by hand

The towns, the bridges and the camps are not scenery. Their props are on [a list for the
whole overworld](../formats/terrain.md#placed-objects-terrdatalst), with the items and the
monsters that are placed by hand. When the game has loaded a block it goes through the list
and makes what lies in the block (`00530c70`).

### A placed prop

A placed prop is made by the routine that makes a prop of the scenery (`0050e7e0`), and
what is said of [such a prop](#a-prop) holds for it but for this:

- **Scale.** The scale of the model alone: the list has no scale.
- **Rotation.** By all three of its angles, as for [a level's
  prop](model-drawing.md#the-transform-of-a-prop). Five of the 809 are tilted.
- **Height.** None is left to the ground: each has a height of its own. Houses, walls and
  towers stand with their feet in the ground, by some hundreds of units as a rule. What
  is in and on them, such as chests, tables, levers, signs and lanterns, stands on their
  floors, up to 19,000 units above the ground under it.
- **Switched off.** Five are of kinds that [start switched off](../formats/level.md#props)
  and are not drawn. Each has an emitter, which emits all the same.
- **Bounding sphere.** The routine that makes the placed objects gives a large bush, kind
  17, the doubled radius of the scenery's once more (`00530c70`): two are placed. The Steam
  routine does so for kind 11 too (`005628d0`), of which neither release places one. Both
  give kind 504 object flag `0x100000`, four props.

The Steam routines for the list and its objects do the same as the Collector's Edition's but
for that kind 11 (`005624b0`, `005628d0`, and `00535800`, `005357b0`, `005323f0` for a prop,
an item and a monster): they have no place where props are halved and widen no tree, as
[its routine for the scenery](#a-prop) does.

209 kinds are placed. Eight are trees and bushes with [leaves](model-drawing.md#leaves).
The models of 15 have animations, a chest's lid and a flag's cloth among them, and such a
prop [starts in its first one](prop-animation.md#a-new-prop) and loops it. Ten of the
placed models move so. Nineteen kinds have an
[emitter](../formats/tables/prop-lights.md#the-emitter-of-a-kind), for the fire of a camp or the
flame of a torch, a lantern or a fire pot, and most of those carry a
[light](../formats/tables/prop-lights.md). 112 props are of them.

A prop whose bounding sphere has a radius of 4,096 units or more is also put on a list of 256
at the most (`00530290`). [A frame](#which-props-a-frame-draws) takes from it the props whose
bounding sphere overlaps a marked square (`0052e2c0`), so that a tower is drawn though the
square it is in is not marked. 378 of the placed props are that large. Otherwise a placed
prop is drawn and fades as one of the scenery.

### The light on a placed prop

[The sun](model-drawing.md#the-sun) lights a placed prop as it lights the scenery. What the
prop takes of it is by the [light
factors](../formats/tables/prop-lights.md#the-light-factors-of-a-kind) that the game sets where
there is terrain: the usual ones, but for nine kinds, the pieces of Fargrove's wall and its
gates, which take those of their models, 1.33, 0 and 0.5. 38 placed props are of the nine. In
the Collector's Edition those are what every prop has under a sun, which gives no specular
highlight. In the Steam release the usual third factor is 0.65, so Fargrove's wall takes less
of the ambient light than what is beside it.

For one of the nine, a gate, the game dims the sun further by the player's distance from the
gate, while the player is at a lower z than it (`0048d480`).

## The ground cover

The sprites of the scenery are the grass, the scrub and the flowers: 1,010,990 of them in the
overworld of the Collector's Edition and 1,147,148 in that of the Steam release, of thirteen
[kinds](../formats/tables/sprite-kinds.md#ground-cover). A sprite is a vertical billboard at the
position where it was put.

| | Collector's Edition | Steam Edition |
|---|---|---|
| Makes a sprite | `005112f0` | `00532f80` |
| Draws the sprites of a group | `0052ac20` | `0054f8e0` |
| Makes the quad of a sprite | `0052a9a0` | |
| Gives the opacity of a fading sprite | `0052a900` | `0054f5e0` |
| Advances the wind | `0052afa0` | `0054fcd0` |

### A sprite

The game draws the groups of the squares it has [marked](#which-props-a-frame-draws) for the
frame. A group whose bounding sphere, about the centre of its square, lies outside a plane of
the view frustum is culled, and so is a sprite by a bounding sphere of its own (`0052b1d0`).

A sprite is a quad centred on the sprite's position, as wide and as high as [its kind and
its record](../formats/tables/sprite-kinds.md#ground-cover) make it. It is vertical and rotated
about the up axis to lie perpendicular to the camera's view direction: with `d` the
camera's view direction projected onto the horizontal plane and normalised, the width runs
along `(−d.z, 0, d.x)`, which is to the left of the texture. A camera that looks up or down
does not tilt it.

The texture coordinates of the corners are those of the first and the last texel of the
texture, not of its edges: 0 and `(w − 1) / w` across a texture `w` texels wide, and the
same down it (`0048cfc0`). The left edge has 0, and on every second sprite of its group the
right edge has it. The texture is filtered and wraps at its edges: no routine of the
Collector's Edition sets another address mode than the device's default. So the first half
texel of a sprite's top row is blended with the texture's bottom row, and of its left column
with the right one.

The whole sprite has one vertex colour, which its texture is multiplied by: the [light of the
day](#the-light-of-the-day) on the ground, times the shade of the ground under it, taken as
[for a prop](#the-light-on-a-prop) (`00532dd0`), over 255, each channel converted to an
integer. The shade is of the nine points as a [light source](#lights) has raised them. The
routine also gives the light byte `L` of the point at the cell's corner, and where that is
above 0 the colour is blended as the ground's is: in the Collector's Edition with the shade
alone, a grey, and in the Steam release with the pale blue, by `L × (1 − w)`. Each vertex
has the ground's [fog](#fog), by its view-space depth.

A sprite is alpha-tested: a pixel is drawn where the alpha of its texture is 40 of 255 or
more (`00410e20`). It is not blended, the quad is double-sided, and it writes its depth.

### The wind

After the vertices are transformed to view space, the two at the top are displaced: by `Sx`
to the camera's right and by `Sz` along its view direction. The sway is in view space and
not in world space.

```
a  = (z + x) / 12, truncated to an integer, of the sprite's position
Sx =       sway × A × sin(a + p)
Sz = 1.5 × sway × A × sin(a + p + 768)
```

Angles are in 1/1,024 of a turn, `sway` is the kind's, and `A` and `p` are the wind's. The
game advances the wind once a frame by the frame time `t` in seconds:

```
gust += (r + 128) × t / 2          r: any integer from 0 to 127
s     = sin(gust)
A     = amplitude × (1 + s / 8)    amplitude: 256, in the Steam release 128
p    += 256 × t / (1.25 − 0.35 s)
```

A top sways with a period of 3.6 to 6.4 seconds, shorter while the gust is up, and a gust
swells and dies away in some eleven seconds. A sprite that sways fully has an amplitude of
288 units sideways at the most, 144 in the Steam release, and half as much again in depth.

### Fading

A sprite fades out before the view distance (`0052a900`), by the distance from the camera to
its centre. Up to 0.66 of the [view distance](#fog) it is opaque. From there its
transparency rises linearly, in steps of 1/255, and at 0.85 of the view distance the game
stops drawing it: from 47,309 to 60,928 units in the Collector's Edition and from 70,287 to
90,522 in the Steam release.

Only a fading sprite is alpha-blended over what is behind it, by the alpha of its texture
times its opacity, and it is that product which has to be 40 of 255 or more: a sprite with an
opacity below 40/255 has no pixel drawn. Fading sprites are blended in the order of their
groups, not sorted by depth, and write their depth as the others do.

## Fog

The terrain's segments have their own
[ranges of fog](../formats/tables/segment-table.md#the-settings-in-each-release), and the
[two sums](level-drawing.md#fog) are those of a level. In world units:

| | Ground, by view-space depth | Water and models, by distance | View distance |
|---|---|---|---|
| Collector's Edition | 25,600 to 65,400 | 25,600 to 65,400 | 71,680 |
| Steam Edition | 30,720 to 104,000 | 30,720 to 106,496 | 106,496 |

The ground is clear up to 25 cells from the camera and fully fogged at 64, in the Steam
release at 30 and at 102. The end of the first range is used as the segment gives it: on the
terrain the Collector's Edition does not shorten it by the view distance.

The colour follows [rule 0](../formats/tables/segment-table.md#the-colour-of-the-fog) and the
hour. On coming under [the red sky](#the-red-sky) the game's frame routine (`00442b90`)
sets rule 5 and the ranges of the Collector's Edition, in both releases, and on leaving it
the rule and the ranges of the segment again.

While [the camera is under water](sky-drawing.md#under-water) the same routine sets rule 4,
a dark green at every hour, and a fog that starts at the camera:

| | Ground, by view-space depth | Water and models, by distance |
|---|---|---|
| Collector's Edition | 0 to 6,400 | −7,072 to 7,072 |
| Steam Edition | 0 to 17,280 | 0 to 53,248, half the end of the segment |

In the Collector's Edition water and models so have half their colour at the camera and
none past 7,072 units, seven cells. The view distance stays.

## The two releases

| | Collector's Edition | Steam Edition |
|---|---|---|
| A texture coordinate at the texture's edge | Inset by 1/512 | Clamped between 1/32 and 31/32 |
| Light of the day | 160 d + 96 | 112 d + 144 |
| Red under the red sky | 96 | 128 |
| A light source raises the shade of the ground | Yes | No |
| What a light source blends into the ground | The point's own colour | A fixed pale blue, less by day |
| The player's light on the ground | 10,432 units, one colour | 12,288 units |
| The player's light on the models | 10,432 units, one colour | 9,216 units, by the hour, at half intensity |
| Fog and view distance | See [fog](#fog) | Farther |
| Water quads with four equal heights | None | 615 |
| The light on a prop | The colour of the day | Blended with a blue of the sky by the hour, see [the sun](model-drawing.md#the-sun) |
| Sprites a square of the ground cover holds | 49 | 100 |
| Amplitude of the wind in the ground cover, `amplitude` | 256 | 128 |

The noise, the sums of the colours, the roads, the water's colour and the order of a
tile's points are the same.

## What the code here does

The code keeps what the frame is made of and not how the game holds it: a block has each
point of its grid once, as a shared vertex, where the game makes nine vertices of its own for
each tile as it draws it.

`odl::terrain::build_ground` makes the `GroundMesh` of a block from its grid, its quadtree
and the noise image: the 129 by 129 vertices of the grid, each with its height, its shade and
the three values of its noise, in 12 bytes. A vertex's horizontal position follows from its
index. The vertex at the centre of a tile also carries what covers the tile: which texture,
which piece of road and the orientation of each. `odl::terrain::Rules` holds the numbers in
which the releases differ. `noise_at`, `colour_of`, `water_colour`,
`tile_texture_coordinates`, `day_colours` and `in_daylight` are the sums above, one each.

The triangles are the game's, a fan of eight about the centre of each tile, because the
vertex colours are interpolated over the ground by them. Every block has the same indices,
and each triangle has its tile's centre first: that is the provoking vertex, from which a
triangle takes its tile's texture and road. The texture coordinates of a pixel are computed
per pixel, from its position within the tile and the texture's orientation, which comes to
what the game's coordinates at the nine points come to.

Every tile is built, at every distance. The game's choice between a node and its children
saved triangles that a GPU of today draws without effort: a block is 32,768 of them. It also
made the ground change shape as the camera came nearer. The quadtree's roughness and the
fixed-detail flag are so not used here.

`odl::terrain::BlockLoader` reads and builds blocks on a worker thread, so that the render
thread never waits for the disk. It is given the blocks that are wanted, in priority order,
and each new list replaces the one before, so that a block the camera has turned away from is
not read for nothing. With a block comes each texture of its tiles that no block before it
has brought, with its mip levels (`odl::terrain::ground_mip_levels`). The caller that draws
takes the blocks that are ready, as many in a frame as it chooses, and gives them to the
renderer. The loader idles while eight blocks wait to be taken.

`odl::render::TerrainRenderer` draws the blocks it is given:

- The ground's textures are one texture array in the file's 16-bit format, filled a layer at
  a time as blocks come to need them. Each layer has mip levels down to one pixel, generated
  here from the mip level of 256: the far ground is filtered by them where the game switches
  to its mip level of 128. The array has a layer for every texture of the file, some 118 MB
  of GPU memory, where the game keeps 224 textures at a time. Vulkan requires the 16-bit
  format of every device; a device that lacks it all the same, as an older Mac may through
  MoltenVK, has no fallback here yet.
- The vertex colour is computed in the vertex shader from the shade and the noise, with the
  game's numbers and its truncation to an integer, so the light of the day can change without
  the blocks being rebuilt.
- A tile's piece of road is alpha-blended over its texture in the same pass. Both are
  multiplied by the same colour, which comes to what the game's second pass leaves.
- Textures do not wrap: the sampler clamps to the edge.
- A block is drawn camera-relative, the offset computed in double precision, so the
  far corner of the terrain, two million units from its origin, is drawn as precisely
  as the near one.
- A block's vertices are in device-local memory, 200 kB of them, and 51 MB for the whole
  land. From host-visible memory, a discrete GPU reads them across the bus in every frame,
  which can take longer than drawing them.
- Uploading a texture or a block copies it to a host-visible staging buffer and records the
  commands that copy it from there. They are submitted with the next frame, ahead of it, and
  nothing waits for them. A block that is dropped or replaced is freed once the GPU has
  finished the frames that drew it.
- How far a tile's texture coordinates are inset from the texture's edges is a
  parameter of the renderer, with the light of the day and the fog: a block is built
  the same for both releases.
- A block whose bounding box, from its lowest to its highest ground, lies wholly outside one
  plane of the view frustum is culled, and its water by the bounding box of its water quads
  (`odl::render::outside_frustum`).
- The fog is computed per pixel: the ground by its view-space depth, the water by its
  distance from the camera.
- The water is shaded as [a level's water](level-drawing.md#what-a-pixel-shows), with its
  vertex colours in place of a lightmap, and bump-map coordinates from the world's x and z.

Where the game reads the blue of the noise past the image's end, the code wraps to
the image's start.

`odl::terrain::scenery_of` makes the props of a block as [above](#a-prop): the world
transform of each, with `height_at` for the ground under it, its bounding sphere, and the
shade under the sphere, by `shade_under`. The block loader makes them on its thread, with the
ground. A model of the scenery comes with the first block that has a prop of it, as a texture
does, and the shade at a block's edge is read from the grid of the block beside it, so a prop
is the same whichever blocks are held. What the Steam release does to the scale at one place
and to the width of its trees is in `odl::terrain::Rules`; a prop has its width as
`SceneryProp::widening`, which `simulation::solid_prop` takes.

`odl::terrain::placed_scenery_of` makes the [placed props](#a-placed-prop) of a block by the
same steps: those of the list that lie in the block, by their three angles and at the scale
of their models. A prop of a kind that starts switched off is counted and not made. A prop of
a kind that the game lights by its model where there is terrain has the model's light factors
with it; the kinds come from [the import](../formats/tables/prop-lights.md#getting-the-table). The
block loader makes the placed props with the scenery, and a model comes once for both.

The light of the day is one sun for the whole overworld, not a light kept for each prop.
`odl::terrain::sun_of` computes what is the same for every object: the colour of the day with
the hour and the release's numbers in it, and where the light is relative to a bounding
sphere. A prop adds the two values that are its own, its bounding sphere and its shade, and
the shader computes the game's light for it from them. `odl::terrain::sunlight` is the same
sum for one object, for whatever is not drawn that way.

`odl::render::SceneryRenderer` draws the props of the blocks it is given in that sun,
through the renderer of models:

- A prop is drawn camera-relative, as the ground is.
- A block's props are culled together when the bounding box of their bounding spheres is
  outside the view frustum, and a prop by its bounding sphere as a level's prop is.
- The placed props of a block are a list beside its scenery's, drawn the same way and
  shown or hidden on their own.
- All props within the view distance are drawn: the squares, the limit of 4,096 objects and
  the list of large props are not kept.
- A prop is culled from `V − 2,048` units, where the game has let it fade to zero
  (`odl::terrain::prop_draw_distance`). The fade before that is not drawn: the prop is opaque
  up to there. In the game's fog that is off by less than a hundredth of the prop's colour in
  the Collector's Edition and a twenty-fifth in the Steam release; with the fog off a prop is
  seen to pop in and out.
- The props of a model are [instanced](model-drawing.md#the-first-pass), each with its
  bounding sphere and its shade in its per-instance record: a part of a model is one draw
  call for all its instances in a slice of the view's depth, however many they are. A new
  hour changes one record for them all.
- A prop with light factors of its own is not in that sun, whose factors are the usual ones.
  Its light is computed for it alone, by `odl::terrain::sunlight`, and it is drawn with a
  lighting of its own. 38 props of the overworld are.
- Where two props far beyond the game's view distance have the same depth at a pixel, the one
  drawn later shows. Which that is follows the order of the draw calls and not the game's.
- A prop that a light reaches besides the sun takes it with the sun
  ([model-drawing.md](model-drawing.md#the-sun)). The lights are those that the props of
  the blocks carry, while those props are shown, and the lights of the frame, such as the
  player's. Such a prop is a draw call of its own.
- In the Collector's Edition the shade of a prop is raised by the frame's lights on the
  ground, by `odl::terrain::lit_under`.

`odl::terrain::cover_of` makes the sprites of a block as [above](#the-ground-cover): the size
of each, its centre, the shade under it and whether its texture is mirrored, by the squares
and the limit of the release. The block loader makes them with the props, and the texture of
a kind comes with the first block that has a sprite of it. `cover_draw_distance` and
`cover_opacity` are the fading, and `cover_sway_at` the wind at a time.

`odl::render::CoverRenderer`, which the scenery renderer has, draws them after the props:

- A block's sprites are in GPU memory once, 32 bytes each: its position, its phase lead over
  the wind, half its width and height, its shade and whether it is mirrored. The GPU expands
  each into its quad: the vertex shader places the four vertices perpendicular to the
  camera's horizontal view direction, displaces the top two by the frame's wind, and computes
  the light, the fog and the opacity of the sprite as the game does. The sprites of a kind in
  a block are one instanced draw call.
- A sprite is drawn camera-relative, as the ground is.
- The wind is a function of the time, as [the leaves'](model-drawing.md#leaves) is: the gust
  advances by the mean of its steps, 95.75 of a turn's 1,024 a second, in place of a random
  one, so that a moment has one frame.
- An opaque sprite and a fading one are drawn alike: the first gives an alpha of 1, which
  leaves nothing of what is behind it.
- A block is culled when its bounding box, expanded by how far the wind may take a top, is
  outside the view frustum, or all of it is beyond the fade end of a sprite. The squares and
  their bounding spheres are not kept: the GPU clips a sprite that is off the screen, and one
  beyond its fade end is given no size.
- A texture has mip levels, each made to cover as large a share as the base level does
  (`formats::alpha_tested_mip_levels`), where the game has one level, which shimmers far
  away.
- A texture keeps the dimensions of its image. The game makes a texture whose dimensions
  are the powers of two at or below the image's (`00414750`), which halves the rows of
  kind 26's image.
- A sprite takes the [light sources](#lights) of the frame in the vertex shader, at the
  point at the corner of its cell and the eight round it.

A light source on the ground is an `odl::terrain::GroundLight`, and the lights of a frame are given
to the renderers with the frame (`odl::render::GroundLights`). The grid is not written to:
`odl::terrain::lit` gives the shade and the light of a point under the frame's lights, and
`ground_colour` and `cover_colour` the colour that comes of them, by the release's rule.
`odl::terrain::PlayerLight` makes the two lights of a player character, and `odl::effects::Light`
those of an effect ([lights of effects](effects/lights.md#what-the-code-here-does)).

- The ground computes both in the vertex shader, for each of its points, which comes to what
  the game writes into its grid.
- A vertex of the water has the height and the shade of the ground under it, and its colour
  is computed in the vertex shader from the shade as the lights raise it.
- A sprite of the ground cover and a prop have no grid to read. Their nine points are taken
  at the height of the ground under them, a sprite's at its foot, and the shade under them
  is raised as a whole, to the weighted mean of what the lights give the nine points
  (`odl::terrain::lit_under`). The game raises each point and then takes the mean, which is
  the same where the ground is level and of one shade.
- A frame shows the first 16 lights on the ground that it is given. The square of 15 cells
  is not kept: a light reaches as far as its radius.
- A light that a placed prop carries is made with the prop, at the bone of its model, by
  `odl::level::carried_lights` as in a level. Those of a block are kept with it.

`odl::terrain::under_red_sky` says where the red sky lies and what it makes of a segment's
settings, `under_water` what a camera under water makes of them, and `fog_of` gives the fog
of the terrain in world units. An `OverworldScene` is told whether the camera is under water
as [a level's scene](level-drawing.md#what-the-code-here-does) is, and the water then wins
over the red sky; in the game [the one that came last
does](../formats/tables/segment-table.md#changes-while-a-segment-runs). `stretched` gives the fog
of a view with a longer view distance than the game's: its start and end are scaled by the
same factor, so that the same share of the view is clear. The fog under water is not
stretched. Nothing in the files limits the view to the game's distance, which comes from its
fog, its far plane and the four by four blocks it keeps.

It does not yet draw:

- What a placed prop emits, such as the fire of a camp, and the second model of a kind that
  has one. A placed prop loops the animation it starts in, all props of a model in one
  pose, and nothing turns one on.
- The dimming of one gate's sun by the player's position.

## Open points

- What the second traversal of the quadtree does at the edges of a node (`005342f0`): it is
  where neighbours of different levels of detail would be stitched together.
- Which texture a node bigger than a tile is drawn with, and how the device is
  told to wrap it.
- How the texture and the vertex's colour are combined: `00410420` does not set it, and
  the code here multiplies them.
- How far the bump map of the terrain's water scrolls. The vertex shader of the terrain
  scrolls it by a constant that the routine for a model's shaders (`00482d40`) sets and that
  was not read; the code here scrolls it as a level's.
- How the four segments of the terrain share it out. The code here draws the one terrain as
  segment 0, and so has neither segment 1's rule 7 in the Steam release nor [its
  mist](../formats/tables/segment-table.md#the-colour-of-the-fog).
- Why the Steam release blends the ground towards a fixed pale blue under a light source.
  The sums were read from the code and have not been compared with the running game: they
  tint the ground under the player at every hour, half as much at noon as at midnight.
- Whether anything stops the player's lights where there is terrain. The code here takes
  nothing to.
- What a device without shaders draws of the terrain's water.
- Whether the position a leaf faces (`0311d360`) is the camera's in every view. The code
  here takes it to be.
- Whether the day's colour that lights a prop in the Steam release is the one that lights
  its ground. The sums of [the sun](model-drawing.md#the-sun) were read there, and the
  colour they start from was taken to be it.
- Whether the Steam release has the textures of the ground cover wrap at their edges as the
  Collector's Edition does: its sampler states are set through one routine, whose callers
  were not traced.
- The ground cover was read from the code and has not been compared with the running game.
