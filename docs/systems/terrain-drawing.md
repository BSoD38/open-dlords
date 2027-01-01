# Drawing the overworld

This page describes how the game draws the ground, the water, the plants and the buildings of the overworld. The files
behind them are described in [the terrain format](../formats/terrain.md).

`odl::terrain` and `odl::render::TerrainRenderer` implement this page ([what is built](#what-this-engine-does)), and [the
viewer](../viewer/overworld.md) shows the result.

Lengths are in world units. A cell of the terrain's grid is 1,024 units wide, a tile 2 cells and a block 128 cells.

**Source:** the code of the Collector's Edition (1.5C), which the addresses belong to. The parts compared with Steam are
the colour of the ground, the daylight, the water, the fog and the light on props, and [only a few numbers
differ](#the-two-versions).

## The frame

The game draws the terrain for a view like this (`00536c80`):

1. It keeps the four by four blocks around the camera in memory (`00532b00`).
2. It traverses the quadtree of each block and decides which nodes to draw whole and which to draw as their children
   (`00534470`, by the rule in [terrain.md](../formats/terrain.md#level-of-detail)). A second traversal visits the four
   edges of every node that is drawn whole (`00534370`, `005342f0`).
3. It sets the fog (`0040e6a0`) and draws [the sky](sky-drawing.md) (`0051b080`).
4. It sets the render states for the ground (`00410420`) and draws the chosen nodes (`00534af0`), a tile with
   `00535300`.
5. It draws the scenery (`00534820`, `00534910`).

A tile with water does not draw its water at this point. It queues a water quad, and the game's frame routine draws the
queued quads later (`00442b90`, `00537020`), see [water](#water).

## A tile

A tile is nine points of the grid: its corners, the midpoints of its edges and its centre. The game takes the points in
this order, in cells from the corner of the tile that has the lowest x and z:

```
(0,0) (1,0) (2,0) (2,1) (2,2) (1,2) (0,2) (0,1) (1,1)
```

It draws them as a triangle fan of eight triangles about the last point. A bigger node is drawn the same way from nine
of its own points.

### Texture coordinates

Before the tile's rotation, a point that is `dx` and `dz` cells from the tile's corner has these coordinates (table at
`0068275c`):

```
u = dx / 2        v = 1 − dz / 2
```

`v` is 0 at the texture's top. So an unrotated texture has its left at the tile's lower x and its top at the higher z.
The game then rotates and mirrors the coordinates according to the tile's [orientation
word](../formats/terrain.md#orientation-of-a-tiles-texture) (`00410c20`):

- not mirrored: for each 90-degree rotation, `(u, v)` becomes `(v, 1 − u)`;
- mirrored: `u` becomes `1 − u` first, and then each 90-degree rotation takes `(u, v)` to `(1 − v, u)`.

This orients the texture so that each of its corners shows the ground number that the tile has there. It is the rule of
the format page read the other way round.

A coordinate is not left at the texture's edge:

- The Collector's Edition insets a coordinate that is exactly 0 or 1 by 1/512 (`00600a20`), which is half a texel of the
  128-pixel mip level of a texture.
- Steam clamps every coordinate between 1/32 and 31/32 (`00752310`), which crops eight pixels off each side of the
  texture.

For a node bigger than a tile, the coordinates are multiplied by the node's size in tiles (`00682758`).

### The textures

One routine gives the texture of a number (`0052efb0`). The game keeps 224 of these textures at a time, each with both
of [its mip levels](../formats/terrain.md#textures-terrdatatex), and evicts the least recently used. A node whose centre
is more than 12,288 units from the camera is drawn with the mip level of 128 pixels, and a nearer node with that of 256
(`00535cb3`).

### Render states

The render states for the ground are these (`00410420`): no blending and no alpha test, depth tested and written,
counter-clockwise triangles culled, linear filtering, anisotropic filtering where the GPU supports it, and mipmapping as
a setting of the game says.

## The colour of the ground

The game makes a vertex of each point (`00536760`; Steam `00566cb0`, with the same numbers). The colour uses:

- `S`, the point's shade,
- `x` and `z`, the point's cells,
- `P`, the image `terrmap/RGBBUMPMAP.BMP`: 64 by 64 pixels at 8 bits a pixel, read as raw values without its palette,
  `W` wide and `H` high, top row first.

```
red   = S + P[(z mod H) · W + x mod W] × 0.140625 − 18
green = S + P[(x mod H) · W + z mod W] × 0.140625 − 18
blue  = S + P[(H − z mod H + 1) · W − x mod W] × 0.140625 − 18
```

Each channel is clamped between 0 and 255. So the three channels read the same image in three ways: as it is, with x and
z swapped, and from the far corner backwards. A value of the image adds between −18 and almost 18 to the shade. The
result is a faint colour noise on the ground that repeats every 64 cells.

The formula for blue reads one row past the end of the image where `z mod H` is 0. It reads one pixel past the end where
`z mod H` is 1 and `x mod W` is 0. Both versions do this, and show there whatever lies in memory after the image.

The game counts the cells from the corner of the blocks that it holds. That corner is a whole number of blocks from the
terrain's corner. So for an image whose dimensions divide 128, this gives the same result as counting from a block's own
corner.

The colour is then multiplied by [the light of the day](#the-light-of-the-day), with each channel divided by 255 and
truncated to an integer. The texture is multiplied by this colour.

### Lights

The second byte of a grid point, which the file leaves 0, holds the light of light sources while the game runs. A light
has a position, a colour and a radius. One routine applies a light to the grid, and at most 16 lights are applied in a
frame (`0052f350`). It goes through the points of a square around the light, which reaches one cell more than the radius
each way and 15 cells at the most. The distance to a point is measured in all three dimensions. For every point within
the radius, with `f` = 1 − distance / radius and `M` the largest channel of the light's colour:

```
shade = the larger of the shade and M × f, at most 255
light = the larger of the light and 255 × f
```

Each product is truncated to an integer. A frame applies its lights before it draws anything (`00442b90`), and the game
puts the shades back and clears the lights before it applies the lights of the next frame (`0052f260`). The routine of
Steam sets the light only and leaves the shade as it is (`005612a0`).

Two routines give it lights:

- the routine for [the light the player carries](#the-light-the-player-carries),
- the routine for the [effects that are lit](effects/lights.md#what-it-lights) (`0044f740`, Steam `00463610`): a
  missile, or the flare that it ends in, lights the ground within 2,560 to 3,056 units of it, 16 for each unit of its
  radius in a level, in its own colour.

The [lights that props carry](model-drawing.md#the-lights-that-props-carry) are not among them. So a lantern of a town
lights the props beside it, but not the ground that it stands on.

Where the light byte `L` of a point is above 0, the Collector's Edition blends two colours: the colour above, with the
raised shade in it, and the same colour before the light of the day is applied. The result is
`(L × own + (255 − L) × in daylight) / 255`, truncated. So a lit point shows its own colour at night.

Steam does not blend towards the point's own colour but towards a fixed pale blue of (81, 91.8, 191.25), and the higher
the sun is, the less it blends. Here `w` goes linearly from 0 at midnight to 0.5 at noon and back (`00574350`), and the
colour in daylight is not yet truncated:

```
L' = L × (1 − w)
colour = (L' × pale blue + (255 − L') × in daylight) / 255
```

A raised shade also changes other things, which are described where the shade is read: the [water](#water), the [light
on a prop](#the-light-on-a-prop) and the [ground cover](#a-sprite).

### The light the player carries

Where there is terrain, each player character gets two lights too. The same routine as for [a light in a
level](level-drawing.md#the-light-the-player-carries) makes them (`0043a030`, Steam `00446970`), with other numbers and
without the flicker. Nothing is traced against walls.

- **On the ground.** A light 1,024 units above the player's feet and 1,280 ahead along the player's heading, with the
  colour 255, 224, 180 and a radius of 10,432 units. In Steam the radius is 12,288.
- **On the models.** A [special light](model-drawing.md#the-lights-of-an-object). It starts 512 units above the feet,
  goes up to 1,766 above them, and from there 512 horizontally, 22.5 degrees clockwise, seen from above, from the
  direction to the camera. It has the same colour and a range of 10,432 units.

Steam takes the colour according to the hour. It goes from the pale blue at midnight halfway to 255, 224, 224 at noon:
`w × (255, 224, 224) + (1 − w) × pale blue`. Its light on the models has half of that colour, with each channel
truncated to an integer (`004a2870`), and a range of 9,216 units.

## The light of the day

The game multiplies the ground by one colour for the time of day (`0051ac40`, Steam `0053e960`). With `d` the
[daylight](../formats/tables/segment-table.md#the-colour-of-the-fog) from 0 to 1 and `n` = 1 − d:

```
light = 160 d + 96, between 32 and 255
red = green = light − 32 n        blue = light
```

At noon the colour is white. At midnight it is (64, 64, 96): a quarter of the red and green of noon, and more of its
blue. Steam has `112 d + 144`, which makes its midnight (112, 112, 144).

A second colour, which lights [the water](#water), is this colour lifted towards white: `C + 32 (1 − C / 255)` for each
channel.

### The red sky

In one part of the terrain the game has another sky and lights the ground red. This happens while the game is in segment
0 and the position that its frame routine goes by (`0311d360`) lies in the south-west of the terrain, at x below 393,216
and z below 786,432, which is three blocks by six. There red is 96, and green and blue are `96 − 32 n`, whatever the
hour. Steam has 128 in place of 96. The fog changes there too, see [fog](#fog).

## Roads

A tile with a road is drawn a second time, over its ground (`00534ec0`). The texture is frame `piece` of
`roadway/roadway.al8`. It is oriented by the road's own rotation and mirroring, as the ground texture is by the tile's.
It has the same colours and is alpha-blended by the frame's alpha. A piece of 14 or more is not drawn, and the file has
14 frames.

## Water

A tile with the water flag gets a water quad of two triangles over its four corners (`0051b6a0`). Each corner is at the
water height of its grid point. The heights differ from corner to corner, so the water follows the slopes of the ground
and does not lie horizontal. In the Collector's Edition none of the 97,423 quads has four equal heights, and half of
them span more than 200 units.

The corners are taken as (x, z + 2), (x + 2, z + 2), (x, z), (x + 2, z) and drawn as a triangle strip (table at
`00660ff0`). So the two triangles share the diagonal between the corner with the lowest x and z and the corner with the
highest.

The vertex colour of a corner is `(108, 162, 135) × S / 255` in integers, where `S` is the shade of its grid point. This
is then multiplied by the lifted [light of the day](#the-light-of-the-day), divided by 255 and truncated. The alpha is
255. The shade is the one that a [light source](#lights) has raised, so in the Collector's Edition the water is brighter
near the player. The light byte blends nothing in.

The quads are drawn like [the water of a level](level-drawing.md#water) (`00537020`), with the same two textures, clock
and states, and with these differences:

- The shaders are `shaders\BumpWaveFQ.vso` and `shaders\BumpWavePQ.pso`. They do what the pair for levels does, with the
  vertex colour, clamped to 1, in place of the lightmap.
- The bump-map coordinates are the world's x and z divided by 16,384, each relative to a
  multiple of 16,384.
- The environment map is `skywrapE.bmp` in all four segments of the terrain.

## The scenery

The game makes a block's [scenery](../formats/terrain.md#scenery-terrdataobj) when it reads the block (`00531aa0`):

- an object with a model for each prop,
- the sprites in groups, one group for each square of 4,096 units.

This section is about the props. The leaves of a tree are part of its model and are drawn [with
it](model-drawing.md#leaves). The sprites are [the ground cover](#the-ground-cover).

### A prop

The number in the file is a record of `D6PROP.DAT`, which names the model. Both versions place the same 36 kinds: trees,
bushes, ferns, mushrooms, boulders, rocks and spires of rock. The model table gives none of their models an animation,
and the animation in the file of a tree or a bush holds it still. So a prop of the scenery is static. The only part of a
tree that moves is its leaves.

- **Scale.** The scale of [the model](../formats/tables/model-table.md) times the scale in the file. Steam has one
  exception: at one place, from 836,608 to 844,800 along X and from 1,548,288 to 1,559,552 along Z, it takes 0.5 for the
  scale in the file (`00563820`). A fern and a tree of its files stand there, and the tree has a scale of 2.02.
- **Rotation.** About the up axis alone, as for [a level's
  prop](model-drawing.md#the-transform-of-a-prop).
- **Height.** A height of exactly 0 stands for the height of the ground: the routine that makes an object puts it on the
  ground under it (`0050e7e0`). Any other height is kept.
  - A kind is of one sort or the other throughout.
  - Bushes, ferns, mushrooms and one conifer are left to the ground.
  - Trees, boulders and rocks have a height of their own, which lies under the ground at their position: by 128 units at
    the least, about 1,000 as a rule and tens of thousands for the spires. So such a model is sunk into the ground, and
    its foot is not seen above a slope.
- **Bounding sphere.** The sphere of the model at its position, computed once
  ([model-drawing.md](model-drawing.md#the-lights-of-an-object)). The large bush, kind 17, afterwards has its radius set
  to twice the larger of its kind's radius and height, which is 8,192 units, and keeps the computed centre (`00531aa0`).
  Steam does the same for kind 11, a large bush in snow, which the scenery of neither version has.
- **Width.** To [what walks into it](creature-behaviour.md#collisions), a prop is as wide as its kind's radius. Steam
  widens thirteen kinds of tree by their scale (`00563820`). The kinds 16, 18, 21 to 23, 60, 65 to 68, 70, 73 and 74 get
  0.9 times the scale in the file times their radius, where that is more than the radius. The trees of Steam are larger
  than those of the Collector's Edition, with scales up to 2.48, and 5,766 of its 5,820 trees of those kinds are widened
  in this way, by up to 2.23 times.

The height of the ground at a point is the height of the triangle under the point (`00533c80`). A cell of the grid is
split in two by the diagonal that goes to the centre point of its tile. This gives the eight triangles that a tile is
[drawn with](#a-tile).

### Which props a frame draws

The game keeps the objects of the terrain by squares of 4,096 units. For a frame, it does this:

1. It marks the squares under the ground that it draws and two squares around them (`005346b0`), and the squares within
   16,384 units of the camera (`00534820`).
2. It takes the props of the marked squares that lie within the view distance, 4,096 objects at most (`00534910`).

Some hundreds of props are in a view.

A prop whose bounding sphere lies outside one of the six planes of the view frustum is culled
(`0048d990`). The far plane is at the [view distance](#fog) `V`.

A prop fades out before the view distance `V` (`0048df40`, Steam `004a5080`). The distance from the camera is measured
to the prop's position:

- Up to `V − 8,192` units, the prop is drawn opaque.
- From there its opacity falls linearly, to zero at `V − 2,048`, where the game stops drawing it.

A fading prop is alpha-blended over what is behind it by that opacity (`00471930`). The [fog](#fog) also hides it. In
the Collector's Edition the fog has left a twentieth of a prop at the start of the fade, and hides it completely before
the end of the fade. In Steam the fog has left a tenth at the start and a fortieth at the end.

### The light on a prop

A prop is lit like [any object](model-drawing.md#the-sun) outdoors: by a light that the game makes for it alone, from
the colour of [the day](#the-light-of-the-day), the size of its bounding sphere and the shade of the ground under the
sphere's centre.

The shade is taken from the grid point at the corner of the centre's cell and the eight points around it (`00532dd0`).
The corner point counts eight times and each of the other points once, and the sum is divided by 16. A point outside the
blocks that the game holds counts as the centre one.

The game reads the shade anew in every frame, after the [light sources](#lights) of the frame have raised it. So in the
Collector's Edition a prop near the player has a brighter sun by night. In Steam, where a light source leaves the shade
as it is, it does not.

Besides the sun, a prop takes the [lights around it](model-drawing.md#the-sun) as any object does: those that props
carry, and the special lights of the player and of the [effects](effects/lights.md#what-it-lights).

## Placed objects

The towns, the bridges and the camps are not scenery. Their props are on [a list for the whole
overworld](../formats/terrain.md#placed-objects-terrdatalst), together with the items and the monsters that are placed
by hand. When the game has loaded a block, it goes through the list and makes what lies in the block (`00530c70`).

### A placed prop

A placed prop is made by the same routine that makes a prop of the scenery (`0050e7e0`). What is said of [such a
prop](#a-prop) also holds for a placed prop, with these exceptions:

- **Scale.** The scale of the model alone: the list has no scale.
- **Rotation.** By all three of its angles, as for [a level's
  prop](model-drawing.md#the-transform-of-a-prop). Five of the 809 are tilted.
- **Height.** No prop is left to the ground: each has a height of its own. Houses, walls and towers stand with their
  feet in the ground, by some hundreds of units as a rule. What is in and on them, such as chests, tables, levers, signs
  and lanterns, stands on their floors, up to 19,000 units above the ground under it.
- **Switched off.** Five props are of kinds that [start switched off](../formats/level.md#props) and are not drawn. Each
  of them has an emitter, which emits all the same.
- **Bounding sphere.** The routine that makes the placed objects gives a large bush, kind 17, the doubled radius of the
  scenery's once more (`00530c70`): two of these are placed. The Steam routine does so for kind 11 too (`005628d0`), of
  which neither version places one. Both versions give kind 504 object flag `0x100000`, four props.

The Steam routines for the list and its objects do the same as those of the Collector's Edition, except for that kind 11
(`005624b0`, `005628d0`, and `00535800`, `005357b0`, `005323f0` for a prop, an item and a monster). Unlike [the Steam
routine for the scenery](#a-prop), they have no place where props are halved and they widen no tree.

209 kinds are placed.

- Eight of them are trees and bushes with [leaves](model-drawing.md#leaves).
- The models of 15 have animations, a chest's lid and a flag's cloth among them. Such a prop [starts in its first
  animation](prop-animation.md#how-a-prop-starts) and loops it. Ten of the placed models move in this way.
- Nineteen kinds have an [emitter](../formats/tables/prop-lights.md#particle-emitters-of-props), for the fire of a camp or
  the flame of a torch, a lantern or a fire pot. Most of those carry a [light](../formats/tables/prop-lights.md). 112
  props are of these kinds.

A prop whose bounding sphere has a radius of 4,096 units or more is also put on a list of 256 props at the most
(`00530290`). [A frame](#which-props-a-frame-draws) takes from this list the props whose bounding sphere overlaps a
marked square (`0052e2c0`). So a tower is drawn even when the square that it is in is not marked. 378 of the placed
props are that large. Otherwise a placed prop is drawn and fades like a prop of the scenery.

### The light on a placed prop

[The sun](model-drawing.md#the-sun) lights a placed prop as it lights the scenery. How much of it the prop takes depends
on the [light factors](../formats/tables/prop-lights.md#the-light-factors-of-a-kind) that the game sets where there is
terrain. These are the usual factors, except for nine kinds, which are the pieces of Fargrove's wall and its gates. They
take the factors of their models, 1.33, 0 and 0.5. 38 placed props are of the nine kinds.

In the Collector's Edition every prop under a sun has those factors, which give no specular highlight. In Steam the
usual third factor is 0.65, so Fargrove's wall takes less of the ambient light than what is beside it.

For one of the nine kinds, a gate, the game dims the sun further by the player's distance from the gate, while the
player is at a lower z than the gate (`0048d480`).

## The ground cover

The sprites of the scenery are the grass, the scrub and the flowers. The overworld of the Collector's Edition has
1,010,990 of them, and that of Steam 1,147,148, of thirteen [kinds](../formats/tables/sprite-kinds.md#ground-cover). A
sprite is a vertical billboard at the position where it was put.

| | Collector's Edition | Steam |
|---|---|---|
| Makes a sprite | `005112f0` | `00532f80` |
| Draws the sprites of a group | `0052ac20` | `0054f8e0` |
| Makes the quad of a sprite | `0052a9a0` | |
| Gives the opacity of a fading sprite | `0052a900` | `0054f5e0` |
| Advances the wind | `0052afa0` | `0054fcd0` |

### A sprite

The game draws the groups of the squares that it has [marked](#which-props-a-frame-draws) for the frame. A group has a
bounding sphere about the centre of its square, and the group is culled if this sphere lies outside a plane of the view
frustum. Each sprite is also culled by a bounding sphere of its own (`0052b1d0`).

A sprite is a quad centred on the sprite's position, as wide and as high as [its kind and its
record](../formats/tables/sprite-kinds.md#ground-cover) make it. It is vertical and rotated about the up axis to lie
perpendicular to the camera's view direction. With `d` the camera's view direction projected onto the horizontal plane
and normalised, the width runs along `(−d.z, 0, d.x)`, which is to the left of the texture. A camera that looks up or
down does not tilt the quad.

The texture coordinates of the corners are those of the first and the last texel of the texture, not of its edges: 0 and
`(w − 1) / w` across a texture `w` texels wide, and the same down it (`0048cfc0`). The left edge has 0, and on every
second sprite of its group the right edge has it.

The texture is filtered and wraps at its edges, because no routine of the Collector's Edition sets another address mode
than the device's default. So the first half texel of a sprite's top row is blended with the texture's bottom row, and
that of its left column with the right column.

The whole sprite has one vertex colour, which its texture is multiplied by. The colour is the [light of the
day](#the-light-of-the-day) on the ground, times the shade of the ground under the sprite, over 255, with each channel
converted to an integer. The shade is taken as [for a prop](#the-light-on-a-prop) (`00532dd0`), from the nine points as
a [light source](#lights) has raised them.

The routine also gives the light byte `L` of the point at the cell's corner. Where `L` is above 0, the colour is blended
as the ground's is: in the Collector's Edition with the shade alone, which is a grey, and in Steam with the pale blue,
by `L × (1 − w)`. Each vertex has the ground's [fog](#fog), by its view-space depth.

A sprite is alpha-tested: a pixel is drawn where the alpha of its texture is 40 of 255 or more (`00410e20`). The sprite
is not blended, the quad is double-sided, and it writes its depth.

### The wind

After the vertices are transformed to view space, the two vertices at the top are displaced: by `Sx` to the camera's
right and by `Sz` along its view direction. So the sway is in view space and not in world space.

```
a  = (z + x) / 12, truncated to an integer, of the sprite's position
Sx =       sway × A × sin(a + p)
Sz = 1.5 × sway × A × sin(a + p + 768)
```

Angles are in 1/1,024 of a turn, `sway` belongs to the sprite's kind, and `A` and `p` belong to the wind. The game
advances the wind once a frame by the frame time `t` in seconds:

```
gust += (r + 128) × t / 2          r: any integer from 0 to 127
s     = sin(gust)
A     = amplitude × (1 + s / 8)    amplitude: 256, in the Steam version 128
p    += 256 × t / (1.25 − 0.35 s)
```

A top sways with a period of 3.6 to 6.4 seconds, which is shorter while the gust is up. A gust swells and dies away in
some eleven seconds. A sprite that sways fully has an amplitude of 288 units sideways at the most, 144 in Steam, and
half as much again in depth.

### Fading

A sprite fades out before the view distance (`0052a900`), by the distance from the camera to its centre. Up to 0.66 of
the [view distance](#fog) it is opaque. From there its transparency rises linearly, in steps of 1/255, and at 0.85 of
the view distance the game stops drawing it. That is from 47,309 to 60,928 units in the Collector's Edition and from
70,287 to 90,522 in Steam.

Only a fading sprite is alpha-blended over what is behind it, by the alpha of its texture times its opacity. It is this
product that has to be 40 of 255 or more, so a sprite with an opacity below 40/255 has no pixel drawn. Fading sprites
are blended in the order of their groups, not sorted by depth, and write their depth as the others do.

## Fog

The segments of the terrain have their own [ranges of
fog](../formats/tables/segment-table.md#the-settings-in-each-version), and the [two formulas](level-drawing.md#fog) are
those of a level. In world units:

| | Ground, by view-space depth | Water and models, by distance | View distance |
|---|---|---|---|
| Collector's Edition | 25,600 to 65,400 | 25,600 to 65,400 | 71,680 |
| Steam | 30,720 to 104,000 | 30,720 to 106,496 | 106,496 |

The ground is clear up to 25 cells from the camera and fully fogged at 64. In Steam these are 30 and 102. The end of the
first range is used as the segment gives it: on the terrain, the Collector's Edition does not shorten it by the view
distance.

The colour follows [rule 0](../formats/tables/segment-table.md#the-colour-of-the-fog) and the hour. When the view comes
under [the red sky](#the-red-sky), the game's frame routine sets rule 5 and the ranges of the Collector's Edition, in
both versions. When the view leaves it, the routine sets the rule and the ranges of the segment again (`00442b90`).

While [the camera is under water](sky-drawing.md#under-water), the same routine sets rule 4, a dark green at every hour,
and a fog that starts at the camera:

| | Ground, by view-space depth | Water and models, by distance |
|---|---|---|
| Collector's Edition | 0 to 6,400 | −7,072 to 7,072 |
| Steam | 0 to 17,280 | 0 to 53,248, half the end of the segment |

So in the Collector's Edition water and models have half their colour at the camera and none past 7,072 units, which is
seven cells. The view distance stays the same.

## The two versions

| | Collector's Edition | Steam |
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

The noise, the formulas of the colours, the roads, the colour of the water and the order of a tile's points are the same
in both versions.

## What this engine does

The code keeps what a frame is made of, but not in the way that the game holds it. A block has each point of its grid
once, as a shared vertex, where the game makes nine vertices of its own for each tile as it draws the tile.

`odl::terrain::build_ground` makes the `GroundMesh` of a block from its grid, its quadtree and the noise image. The mesh
has the 129 by 129 vertices of the grid, each with its height, its shade and the three values of its noise, in 12 bytes.
A vertex's horizontal position follows from its index. The vertex at the centre of a tile also carries what covers the
tile: which texture, which piece of road and the orientation of each.

`odl::terrain::Rules` holds the numbers in which the versions differ. `noise_at`, `colour_of`, `water_colour`,
`tile_texture_coordinates`, `day_colours` and `in_daylight` each compute one of the formulas above.

The triangles are the same as the game's, a fan of eight about the centre of each tile, because the vertex colours are
interpolated over the ground by these triangles. Every block has the same indices, and each triangle has the centre of
its tile first: that is the provoking vertex, from which a triangle takes its tile's texture and road. The texture
coordinates are computed per pixel, from the pixel's position within the tile and the texture's orientation. The result
is the same as with the game's coordinates at the nine points.

Every tile is built, at every distance. The game's choice between a node and its children saved triangles that a GPU of
today draws without effort: a block is 32,768 of them. This choice also made the ground change shape as the camera came
nearer. So the quadtree's roughness and the fixed-detail flag are not used here.

`odl::terrain::BlockLoader` reads and builds blocks on a worker thread, so that the render thread never waits for the
disk.

- It is given the blocks that are wanted, in priority order. Each new list replaces the previous one, so that a block
  that the camera has turned away from is not read for nothing.
- With a block comes each texture of its tiles that no earlier block has brought, with its mip levels
  (`odl::terrain::ground_mip_levels`).
- The caller that draws takes the blocks that are ready, as many in a frame as it chooses, and gives them to the
  renderer.
- The loader idles while eight blocks wait to be taken.

`odl::render::TerrainRenderer` draws the blocks it is given:

- The ground's textures are one texture array in the file's 16-bit format, filled one layer at a time as blocks need the
  textures. Each layer has mip levels down to one pixel, generated here from the mip level of 256. These filter the far
  ground, where the game switches to its mip level of 128. The array has a layer for every texture of the file, some 118
  MB of GPU memory, where the game keeps 224 textures at a time. Vulkan requires the 16-bit format of every device. A
  device that lacks it all the same, as an older Mac may through MoltenVK, has no fallback here yet.
- The vertex colour is computed in the vertex shader from the shade and the noise, with the
  game's numbers and its truncation to an integer, so the light of the day can change without
  the blocks being rebuilt.
- A tile's piece of road is alpha-blended over its texture in the same pass. Both are multiplied by the same colour, so
  the result is the same as that of the game's second pass.
- Textures do not wrap: the sampler clamps to the edge.
- A block is drawn camera-relative, with the offset computed in double precision. So the far corner of the terrain, two
  million units from its origin, is drawn as precisely as the near one.
- A block's vertices are in device-local memory, 200 kB of them for a block and 51 MB for the whole land. From
  host-visible memory, a discrete GPU reads them across the bus in every frame, which can take longer than drawing them.
- To upload a texture or a block, the renderer copies it to a host-visible staging buffer and records the commands that
  copy it from there. The commands are submitted with the next frame, ahead of it, and nothing waits for them. A block
  that is dropped or replaced is freed once the GPU has finished the frames that drew it.
- How far a tile's texture coordinates are inset from the texture's edges is a parameter of the renderer, as the light
  of the day and the fog are. So a block is built the same for both versions.
- A block whose bounding box, from its lowest to its highest ground, lies wholly outside one plane of the view frustum
  is culled. Its water is culled by the bounding box of its water quads (`odl::render::outside_frustum`).
- The fog is computed per pixel: the ground by its view-space depth, the water by its
  distance from the camera.
- The water is shaded as [a level's water](level-drawing.md#how-water-is-shaded), with its
  vertex colours in place of a lightmap, and bump-map coordinates from the world's x and z.

Where the game reads the blue of the noise past the image's end, the code wraps to
the image's start.

`odl::terrain::scenery_of` makes the props of a block as [above](#a-prop). For each prop it gives the world transform,
with `height_at` for the ground under it, the bounding sphere, and the shade under the sphere, by `shade_under`. The
block loader makes the props on its thread, with the ground. A model of the scenery comes with the first block that has
a prop of it, as a texture does. The shade at a block's edge is read from the grid of the block beside it, so a prop is
the same whichever blocks are held.

What Steam does to the scale at one place and to the width of its trees is in `odl::terrain::Rules`. A prop has its
width as `SceneryProp::widening`, which `simulation::solid_prop` takes.

`odl::terrain::placed_scenery_of` makes the [placed props](#a-placed-prop) of a block by the same steps: the props of
the list that lie in the block, by their three angles and at the scale of their models.

- A prop of a kind that starts switched off is counted and not made.
- A prop of a kind that the game lights by its model where there is terrain carries the model's light factors. The kinds
  come from [the import](../formats/tables/prop-lights.md#getting-the-table).

The block loader makes the placed props together with the scenery, and a model comes once for both.

The light of the day is one sun for the whole overworld, not a light that is kept for each prop. `odl::terrain::sun_of`
computes what is the same for every object: the colour of the day, with the hour and the version's numbers in it, and
where the light is relative to a bounding sphere. A prop adds the two values that are its own, its bounding sphere and
its shade, and the shader computes the game's light for the prop from them. `odl::terrain::sunlight` is the same formula
for one object, for whatever is not drawn that way.

`odl::render::SceneryRenderer` draws the props of the blocks it is given in that sun,
through the renderer of models:

- A prop is drawn camera-relative, as the ground is.
- A block's props are culled together when the bounding box of their bounding spheres is
  outside the view frustum, and a prop by its bounding sphere as a level's prop is.
- The placed props of a block are a list beside its scenery's, drawn the same way and
  shown or hidden on their own.
- All props within the view distance are drawn: the squares, the limit of 4,096 objects and
  the list of large props are not kept.
- A prop is culled from `V − 2,048` units, where the game has let it fade to zero (`odl::terrain::prop_draw_distance`).
  The fade before that point is not drawn: the prop is opaque up to there. With the game's fog, the difference is less
  than a hundredth of the prop's colour in the Collector's Edition and a twenty-fifth in Steam. With the fog off, a prop
  is seen to pop in and out.
- The props of a model are [instanced](model-drawing.md#drawing-opaque-groups), each with its bounding sphere and its shade in
  its per-instance record. A part of a model is one draw call for all its instances in a slice of the view's depth,
  however many they are. A new hour changes one record for all of them.
- A prop with light factors of its own is not in that sun, whose factors are the usual ones.
  Its light is computed for it alone, by `odl::terrain::sunlight`, and it is drawn with a
  lighting of its own. 38 props of the overworld are.
- Where two props far beyond the game's view distance have the same depth at a pixel, the prop that is drawn later
  shows. Which prop that is depends on the order of the draw calls, and the order is not the game's.
- A prop that a light reaches besides the sun takes it with the sun
  ([model-drawing.md](model-drawing.md#the-sun)). The lights are those that the props of
  the blocks carry, while those props are shown, and the lights of the frame, such as the
  player's. Such a prop is a draw call of its own.
- In the Collector's Edition the shade of a prop is raised by the frame's lights on the
  ground, by `odl::terrain::lit_under`.

`odl::terrain::cover_of` makes the sprites of a block as [above](#the-ground-cover): the size of each sprite, its
centre, the shade under it and whether its texture is mirrored, by the squares and the limit of the version. The block
loader makes them together with the props, and the texture of a kind comes with the first block that has a sprite of it.
`cover_draw_distance` and `cover_opacity` compute the fading, and `cover_sway_at` the wind at a time.

`odl::render::CoverRenderer`, which the scenery renderer has, draws them after the props:

- A block's sprites are in GPU memory once, with 32 bytes each: the position, the phase lead over the wind, half the
  width and height, the shade and whether the sprite is mirrored. The vertex shader expands each sprite into its quad:
  it places the four vertices perpendicular to the camera's horizontal view direction, displaces the top two by the
  frame's wind, and computes the light, the fog and the opacity of the sprite as the game does. The sprites of a kind in
  a block are one instanced draw call.
- A sprite is drawn camera-relative, as the ground is.
- The wind is a function of the time, as [the wind of the leaves](model-drawing.md#leaves) is. The gust advances by the
  mean of its steps, 95.75 of a turn's 1,024 a second, in place of a random one. So a given moment always gives the same
  frame.
- An opaque sprite and a fading one are drawn in the same way. An opaque sprite gives an alpha of 1, which leaves
  nothing of what is behind it.
- A block is culled when its bounding box, expanded by how far the wind may move a top, is outside the view frustum, or
  when all of the block is beyond the fade end of a sprite. The squares and their bounding spheres are not kept: the GPU
  clips a sprite that is off the screen, and a sprite beyond its fade end is given no size.
- A texture has mip levels, and each is made to cover as large a share as the base level does
  (`formats::alpha_tested_mip_levels`). The game has one level, which shimmers far away.
- A texture keeps the dimensions of its image. The game instead makes a texture whose dimensions are the powers of two
  at or below those of the image (`00414750`), which halves the rows of the image of kind 26.
- A sprite takes the [light sources](#lights) of the frame in the vertex shader, at the
  point at the corner of its cell and the eight round it.

A light source on the ground is an `odl::terrain::GroundLight`, and the lights of a frame are given to the renderers
with the frame (`odl::render::GroundLights`). The grid is not written to: `odl::terrain::lit` gives the shade and the
light of a point under the frame's lights, and `ground_colour` and `cover_colour` give the colour that results from
them, by the rule of the version. `odl::terrain::PlayerLight` makes the two lights of a player character, and
`odl::effects::Light` those of an effect ([lights of effects](effects/lights.md#what-this-engine-does)).

- The ground computes the shade and the light in the vertex shader, for each of its points. The result is the same as
  what the game writes into its grid.
- A vertex of the water has the height and the shade of the ground under it, and its colour is computed in the vertex
  shader from the shade as the lights raise it.
- A sprite of the ground cover and a prop have no grid to read. Their nine points are taken at the height of the ground
  under them, for a sprite at its foot. The shade under them is raised as a whole, to the weighted mean of what the
  lights give the nine points (`odl::terrain::lit_under`). The game raises each point and then takes the mean, which
  gives the same result where the ground is level and of one shade.
- A frame shows the first 16 lights on the ground that it is given. The square of 15 cells
  is not kept: a light reaches as far as its radius.
- A light that a placed prop carries is made with the prop, at the bone of its model, by
  `odl::level::carried_lights` as in a level. Those of a block are kept with it.

`odl::terrain::under_red_sky` says where the red sky lies and what it makes of a segment's settings, `under_water` says
what a camera under water makes of them, and `fog_of` gives the fog of the terrain in world units. An `OverworldScene`
is told whether the camera is under water, as [a level's scene](level-drawing.md#what-this-engine-does) is. The water
then wins over the red sky, whereas in the game [the one that came last
does](../formats/tables/segment-table.md#settings-that-change-during-play).

`stretched` gives the fog of a view with a longer view distance than the game's. Its start and end are scaled by the
same factor, so that the same share of the view is clear. The fog under water is not stretched. Nothing in the files
limits the view to the game's distance. The game's limit comes from its fog, its far plane and the four by four blocks
that it keeps.

It does not yet draw:

- What a placed prop emits, such as the fire of a camp, and the second model of a kind that has one. A placed prop loops
  the animation that it starts in, all props of a model are in one pose, and nothing turns a prop on.
- The dimming of one gate's sun by the player's position.

## Open points

- What the second traversal of the quadtree does at the edges of a node (`005342f0`): it is
  where neighbours of different levels of detail would be stitched together.
- Which texture a node bigger than a tile is drawn with, and how the device is told to wrap it.
- How the texture and the vertex's colour are combined: `00410420` does not set it, and
  the code here multiplies them.
- How far the bump map of the terrain's water scrolls. The vertex shader of the terrain scrolls it by a constant that
  the routine for a model's shaders sets (`00482d40`). That constant was not read, and the code here scrolls the bump
  map as a level's.
- How the terrain is shared out among its four segments. The code here draws the one terrain as segment 0, and so has
  neither segment 1's rule 7 in Steam nor [its mist](../formats/tables/segment-table.md#the-colour-of-the-fog).
- Why Steam blends the ground towards a fixed pale blue under a light source. The formulas were read from the code and
  have not been compared with the running game. By them, the ground under the player is tinted at every hour, half as
  much at noon as at midnight.
- Whether anything stops the player's lights where there is terrain. The code here takes
  nothing to.
- What a device without shaders draws of the terrain's water.
- Whether the position a leaf faces (`0311d360`) is the camera's in every view. The code
  here takes it to be.
- Whether the day's colour that lights a prop in Steam is the one that lights its ground. The formulas of [the
  sun](model-drawing.md#the-sun) were read there, and the colour that they start from was taken to be the ground's
  colour.
- Whether Steam has the textures of the ground cover wrap at their edges as the Collector's Edition does: its sampler
  states are set through one routine, whose callers were not traced.
- The ground cover was read from the code and has not been compared with the running game.
