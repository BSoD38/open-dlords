# How the game draws the overworld

Read in the executable of the Collector's Edition (1.5C); addresses are its own. Of the
Steam release the colour of the ground, the light of the day, the water, the fog and the
light on a prop were compared: [the differences](#the-two-releases) are a handful of
numbers.

What the terrain's files hold is in [terrain.md](../formats/terrain.md). `odl::terrain` and
`odl::render::TerrainRenderer` follow this page as far as [they go](#what-the-code-here-does);
[the viewer](../viewer.md#the-overworld) shows the result.

World units are used throughout: a cell of the terrain's grid is 1,024 of them, a tile two
cells, a block 128 cells.

## The frame

`00536c80` draws the terrain for a view:

1. It keeps the four by four blocks around the eye in memory (`00532b00`).
2. It walks the quadtree of each block and decides which nodes to draw whole and which to
   draw as their children (`00534470`, by the rule in
   [terrain.md](../formats/terrain.md#level-of-detail)). A second walk (`00534370`) goes to
   the four sides of every node that is drawn whole (`005342f0`).
3. It sets the fog (`0040e6a0`) and draws [the sky](sky-drawing.md) (`0051b080`).
4. It sets the device for the ground (`00410420`) and draws the chosen nodes (`00534af0`),
   a tile with `00535300`.
5. It draws the scenery (`00534820`, `00534910`).

A tile with water does not draw its water there. It queues a sheet, and the game's frame
routine (`00442b90`) draws the queued sheets later with `00537020`, see [water](#water).

## A tile

A tile is nine points of the grid: its corners, the middles of its sides and its middle.
The game takes them in this order, in cells from the tile's corner of lowest x and z:

```
(0,0) (1,0) (2,0) (2,1) (2,2) (1,2) (0,2) (0,1) (1,1)
```

and draws a fan of eight triangles about the last. A bigger node is drawn the same way
from nine of its own points.

### Where the texture lies

A point `dx` and `dz` cells from the tile's corner has, before the tile's turns
(table at `0068275c`):

```
u = dx / 2        v = 1 − dz / 2
```

`v` is 0 at the picture's top, so an unturned picture has its left at the tile's lower x
and its top at the higher z. `00410c20` then turns and mirrors the coordinates by the tile's
[orientation word](../formats/terrain.md#orientation-of-a-tiles-texture):

- not mirrored, for each quarter turn: `(u, v)` becomes `(v, 1 − u)`;
- mirrored: `u` becomes `1 − u` first, and each quarter turn takes `(u, v)` to `(1 − v, u)`.

This lays the picture so that each of its corners shows the ground number the tile has
there, which is the rule of the format page read the other way.

A coordinate is not left at the picture's edge. The Collector's Edition moves one that is
exactly 0 or 1 in by 1/512 (`00600a20`), half a pixel of the small copy of a texture. The
Steam release keeps every coordinate between 1/32 and 31/32 (`00752310`), which cuts eight
pixels off each side of the picture.

For a node bigger than a tile the coordinates are multiplied by the node's size in tiles
(`00682758`).

### The textures

`0052efb0` gives the texture of a number. The game keeps 224 of them at a time, each with
both of [its copies](../formats/terrain.md#textures-terrdatatex), and drops the one that
was not asked for the longest. A node whose middle is more than 12,288 units from the eye
is drawn with the copy of 128 pixels, a nearer one with the copy of 256 (`00535cb3`).

### States

`00410420` sets the device for the ground: no blending and no alpha test, the depth tested
and written, triangles that turn counter-clockwise left out, linear filters, anisotropic
where the card has them, and the levels of detail as a setting of the game says.

## The colour of the ground

`00536760` makes a vertex of each point (Steam `00566cb0`, with the same numbers). With `S`
the point's shade, `x` and `z` its cells, and `P` the picture `terrmap/RGBBUMPMAP.BMP`,
64 pixels a side and 8 bits a pixel, read as numbers without its palette, `W` wide and `H`
high, in rows from the top:

```
red   = S + P[(z mod H) · W + x mod W] × 0.140625 − 18
green = S + P[(x mod H) · W + z mod W] × 0.140625 − 18
blue  = S + P[(H − z mod H + 1) · W − x mod W] × 0.140625 − 18
```

each kept between 0 and 255. The three colours so read the same picture three ways:
as it is, with x and z changed over, and from the far corner backwards. A number of the
picture adds between −18 and almost 18 to the shade, and the ground gets a faint grain of
colour that comes round every 64 cells.

The sum for blue reads one row past the picture's end where `z mod H` is 0, and one pixel
past it where `z mod H` is 1 and `x mod W` is 0. Both releases do, and show there whatever
lies in memory after the picture.

The game counts the cells from the corner of the blocks it holds, which is a whole number
of blocks from the terrain's corner: for a picture whose sides divide 128, the same as
counting from a block's own corner.

The colour is then multiplied by [the light of the day](#the-light-of-the-day), each part
divided by 255 and cut to a whole number. The texture is multiplied by it.

### Lights

The second byte of a grid point, which the file leaves 0, is the light of light sources in
memory. `0052f350` lays a light of a colour and a radius on the grid (the light the party
carries comes through it, from `0043a030`), at most 16 of them in a frame. For every point
within the radius, with `f` = 1 − distance / radius and `M` the largest part of the light's
colour:

```
shade = the larger of the shade and M × f, at most 255
light = the larger of the light and 255 × f
```

`0052f260` puts the shades back and clears the lights at the start of the next frame.

Where the light byte `L` of a point is above 0, the Collector's Edition mixes the colour
above with the colour before the light of the day: `(L × own + (255 − L) × in daylight) /
255`. A lit place so shows its own colour at night. The Steam release mixes towards a fixed
pale blue of (81, 91.8, 191.25) in place of the point's own colour.

## The light of the day

`0051ac40` makes the colour the ground is multiplied by (Steam `0053e960`). With `d` the
[daylight](../formats/segment-table.md#the-colour-of-the-fog) from 0 to 1 and `n` = 1 − d:

```
light = 160 d + 96, between 32 and 255
red = green = light − 32 n        blue = light
```

Noon is white and midnight (64, 64, 96): a quarter of noon's red and green, and more of its
blue. The Steam release has `112 d + 144`, which makes its midnight (112, 112, 144).

A second colour is lifted towards white, `C + 32 (1 − C / 255)` for each part, and lights
[the water](#water).

### The red sky

While the game is in segment 0 and the place its frame routine goes by (`0311d360`) lies in
the south-west of the terrain, at x below 393,216 and z below 786,432, three blocks by six,
the game has another sky and lights the ground red: red is 96 and green and blue are
`96 − 32 n`, whatever the hour. The Steam release has 128 for 96. The fog changes there
too, see [fog](#fog).

## Roads

`00534ec0` draws a tile with a road a second time, over its ground: with frame `piece` of
`roadway/roadway.al8`, laid by the road's own turns and mirroring as the texture is by the
tile's, in the same colours, blended by the picture's alpha. A piece of 14 or more is not
drawn; the file has 14 frames.

## Water

A tile with the water flag gets a sheet of two triangles over its four corners
(`0051b6a0`), each at the water height of its grid point. The heights differ from corner
to corner: the water lies on the ground's slopes rather than level. In the Collector's
Edition no sheet of the 97,423 has four equal heights, and half of them span more than 200
units.

The corners are taken as (x, z + 2), (x + 2, z + 2), (x, z), (x + 2, z) and drawn as a
strip (table at `00660ff0`), so the two triangles meet between the corner of lowest x and z
and the one of highest.

A corner's colour is `(108, 162, 135) × S / 255` in whole numbers, with `S` the shade of
its grid point, times the lifted [light of the day](#the-light-of-the-day), divided by 255
and cut. Its alpha is 255.

`00537020` draws the sheets as [the water of a level](level-drawing.md#water) is drawn,
with the same two textures, clock and states, and with these differences:

- The shaders are `shaders\BumpWaveFQ.vso` and `shaders\BumpWavePQ.pso`. They do what the
  level's pair does with the colour of the vertex in place of the lightmap, and nothing
  above 1.
- The wave coordinates are the world's x and z divided by 16,384, each counted from a
  multiple of 16,384.
- The picture to mirror is `skywrapE.bmp` in all four segments of the terrain.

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
file of a tree or a bush holds it still, so a prop of the scenery stands still. What moves
of a tree is its leaves.

- **Size.** The scale of [the model](../formats/model-table.md) times the scale in the
  file.
- **Turn.** About the upright alone, as for
  [a level's prop](model-drawing.md#where-a-prop-stands).
- **Height.** A height of exactly 0 stands for the ground's: the routine that makes an
  object puts it on the ground under it (`0050e7e0`). Any other height is kept. A kind is
  of one sort or the other throughout. Bushes, ferns, mushrooms and one conifer are left
  to the ground. Trees, boulders and rocks have a height of their own, which lies under
  the ground at their place: by 128 units at the least, about 1,000 as a rule and tens of
  thousands for the spires. Such a model is sunk into the ground, so that its foot is not
  seen above a slope.
- **Ball.** The ball of the model [where it stands](model-drawing.md#the-lights-of-an-object),
  measured once. The large bush has its radius set to twice the larger of its kind's
  radius and height afterwards, 8,192 units, and keeps the measured centre.

The height of the ground at a place (`00533c80`) is that of the triangle under it. A cell
of the grid is cut in two by the diagonal that goes to the middle point of its tile, which
gives the eight triangles a tile is [drawn with](#a-tile).

### Which props a frame draws

The game keeps the objects of the terrain by squares of 4,096 units. For a frame it marks
the squares under the ground it draws and two squares around them (`005346b0`), and those
within 16,384 units of the eye (`00534820`), and takes the props of the marked squares
that lie within the view distance, 4,096 objects at most (`00534910`). Some hundreds are
in a view.

A prop whose ball lies outside one of the six sides of the view is not drawn (`0048d990`).
The far side is at the [view distance](#fog) `V`.

A prop fades out before the view ends (`0048df40`, Steam `004a5080`). Up to `V − 8,192`
units from the eye, measured to where the prop stands, it is drawn whole. From there its
opacity falls evenly, to nothing at `V − 2,048`, where the game stops drawing it. A fading
prop is blended over what is behind it by that opacity (`00471930`). The [fog](#fog) has
left a twentieth of a prop where the fading starts in the Collector's Edition, and hides
it before the fading ends; in the Steam release it has left a tenth at the start and a
fortieth at the end.

### The light on a prop

A prop is lit as [any object](model-drawing.md#the-sun) outdoors: by a light the game
makes for it alone, from the colour of [the day](#the-light-of-the-day), the size of its
ball and the shade of the ground under the ball's centre.

The shade is taken from the grid's point at the corner of the centre's cell and the eight
points around it (`00532dd0`): the point's own shade eight times, each of the others once,
and a sixteenth of the sum. A point outside the blocks the game holds counts as the one in
the middle.

## What is placed by hand

The towns, the bridges and the camps are not scenery. Their props are on
[a list for the whole overworld](../formats/terrain.md#placed-objects-terrdatalst), with
the items and the monsters that are placed by hand. When the game has loaded a block it
goes through the list and makes what stands in the block (`00530c70`).

### A placed prop

A placed prop is made by the routine that makes a prop of the scenery (`0050e7e0`), and
what is said of [such a prop](#a-prop) holds for it but for this:

- **Size.** The scale of the model alone: the list has no scale.
- **Turn.** By all three of its angles, as for
  [a level's prop](model-drawing.md#where-a-prop-stands). Five of the 809 are tilted.
- **Height.** None is left to the ground: each has a height of its own. Houses, walls and
  towers stand with their feet in the ground, by some hundreds of units as a rule. What
  is in and on them, such as chests, tables, levers, signs and lanterns, stands on their
  floors, up to 19,000 units above the ground under it.
- **Switched off.** Five are of kinds that [start switched off](../formats/level.md#props)
  and are not drawn.

209 kinds are placed. Eight are trees and bushes with [leaves](model-drawing.md#leaves).
The models of 15 have animations, a chest's lid and a flag's cloth among them, and such a
prop starts at the start of its first one. Sixteen kinds have an emitter, for the fire of
a camp or the flame of a torch, a lantern or a fire pot, and most of those carry a
[light](../formats/prop-lights.md).

A prop whose ball has a radius of 4,096 units or more is also put on a list of 256 at the
most (`00530290`). [A frame](#which-props-a-frame-draws) takes from it the props whose
ball reaches a marked square (`0052e2c0`), so that a tower is drawn though the square it
stands in is not marked. 378 of the placed props are that large. Otherwise a placed prop
is drawn and fades as one of the scenery.

### The light on a placed prop

[The sun](model-drawing.md#the-sun) lights a placed prop as it lights the scenery. What
the prop takes of it is by the
[light factors](../formats/prop-lights.md#the-light-factors-of-a-kind) that the game sets
where there is terrain: the usual ones, but for nine kinds, the pieces of Fargrove's wall
and its gates, which take those of their models, 1.33, 0 and 0.5. 38 placed props are of
the nine. In the Collector's Edition those are what every prop has under a sun, which
gives no highlight. In the Steam release the usual third factor is 0.65, so Fargrove's
wall takes less of the ambient light than what stands beside it.

For one of the nine, a gate, the game dims the sun further by how far the player is from
the gate, while the player stands at a lower z than it (`0048d480`).

## The ground cover

The sprites of the scenery are the grass, the scrub and the flowers: 1,010,990 of them in
the overworld of the Collector's Edition and 1,147,148 in that of the Steam release, of
thirteen [kinds](../formats/sprite-kinds.md#ground-cover). A sprite is a picture that
stands upright where it was put.

| | Collector's Edition | Steam Edition |
|---|---|---|
| Makes a sprite | `005112f0` | `00532f80` |
| Draws the sprites of a group | `0052ac20` | `0054f8e0` |
| Makes the rectangle of a sprite | `0052a9a0` | |
| Says how much of a sprite is left | `0052a900` | `0054f5e0` |
| Moves the wind on | `0052afa0` | `0054fcd0` |

### A sprite

The game draws the groups of the squares it has [marked](#which-props-a-frame-draws) for
the frame. A group whose ball, round the middle of its square, lies outside a side of the
view is left out, and so is a sprite by a ball of its own (`0052b1d0`).

A sprite is a rectangle with its middle where the sprite stands, as wide and as high as
[its kind and its record](../formats/sprite-kinds.md#ground-cover) make it. It stands
upright and is turned about the vertical to lie across the way the camera looks: with `d`
the camera's direction laid flat and made one unit long, the width runs along
`(−d.z, 0, d.x)`, which is to the left of the picture. A camera that looks up or down does
not lean it.

The corners take the first and the last pixel of the picture, not its edges: 0 and
`(w − 1) / w` of the way across a picture `w` pixels wide, and the same down it
(`0048cfc0`). The left side has 0, and on every second sprite of its group the right side
has it. The picture is filtered and goes round at its edges: no routine of the Collector's
Edition sets another address mode than the device's own. So the first half pixel of a
sprite's top row is mixed with the picture's bottom row, and of its left column with the
right one.

The whole sprite has one colour, which its picture is multiplied by: the
[light of the day](#the-light-of-the-day) on the ground, times the shade of the ground
under it, taken as [for a prop](#the-light-on-a-prop) (`00532dd0`), over 255, each part
made whole. Where that routine also finds the light of a light source, the colour is mixed
with the shade alone, a grey, by the strength of the light. Each corner has the ground's
[fog](#fog), by its depth into the view.

A pixel of a sprite is drawn where the alpha of its picture is 40 of 255 or more
(`00410e20`). It is not blended, both sides of the rectangle show, and it writes its depth.

### The wind

After the corners are turned into the view, the two at the top are moved: by `Sx` to the
camera's right and by `Sz` into the view. The sway is the camera's and not the world's.

```
a  = (z + x) / 12, made whole, of where the sprite stands
Sx =       sway × A × sin(a + p)
Sz = 1.5 × sway × A × sin(a + p + 768)
```

Angles are in 1/1,024 of a turn, `sway` is the kind's, and `A` and `p` are the wind's. The
game moves the wind on once a frame by the seconds `t` the frame took:

```
gust += (r + 128) × t / 2          r: any whole number from 0 to 127
s     = sin(gust)
A     = reach × (1 + s / 8)        reach: 256, in the Steam release 128
p    += 256 × t / (1.25 − 0.35 s)
```

A top goes to and fro once in 3.6 to 6.4 seconds, quicker while the gust is up, and a gust
swells and dies away in some eleven seconds. A sprite that sways fully goes 288 units to
either side at the most, 144 in the Steam release, and half as far again in depth.

### Fading

A sprite fades out before the view ends (`0052a900`), by the distance from the eye to its
middle. Up to 0.66 of the [view distance](#fog) it is whole. From there what is gone of it
rises evenly, in steps of 1/255, and at 0.85 of the view distance the game stops drawing
it: from 47,309 to 60,928 units in the Collector's Edition and from 70,287 to 90,522 in
the Steam release.

Only a sprite that fades is blended over what is behind it, by the alpha of its picture
times what is left of it, and it is that product which has to be 40 of 255 or more: a
sprite with less than 40/255 left has no pixel drawn. Fading sprites are blended in the
order of their groups, not by their depth, and write their depth as the others do.

## Fog

The terrain's segments have their own
[ranges of fog](../formats/segment-table.md#the-settings-in-each-release), and the
[two sums](level-drawing.md#fog) are those of a level. In world units:

| | Ground, by depth into the view | Water and models, by distance | View distance |
|---|---|---|---|
| Collector's Edition | 25,600 to 65,400 | 25,600 to 65,400 | 71,680 |
| Steam Edition | 30,720 to 104,000 | 30,720 to 106,496 | 106,496 |

The ground clears 25 cells from the eye and is gone at 64, in the Steam release at 30 and
at 102. The end of the first range is used as the segment gives it: on the terrain the
Collector's Edition does not shorten it by the view distance.

The colour follows [rule 0](../formats/segment-table.md#the-colour-of-the-fog) and the
hour. On coming under [the red sky](#the-red-sky) the game's frame routine (`00442b90`)
sets rule 5 and the ranges of the Collector's Edition, in both releases, and on leaving it
the rule and the ranges of the segment again.

## The two releases

| | Collector's Edition | Steam Edition |
|---|---|---|
| A texture coordinate at the picture's edge | Moved in by 1/512 | Kept between 1/32 and 31/32 |
| Light of the day | 160 d + 96 | 112 d + 144 |
| Red under the red sky | 96 | 128 |
| What a light source mixes into the ground | The point's own colour | A fixed pale blue |
| Fog and view distance | See [fog](#fog) | Farther |
| Sheets of water with four equal heights | None | 615 |
| The light on a prop | The colour of the day | Mixed with a blue of the sky by the hour, see [the sun](model-drawing.md#the-sun) |
| Sprites a square of the ground cover holds | 49 | 100 |
| Reach of the wind in the ground cover | 256 | 128 |

The noise, the sums of the colours, the roads, the water's colour and the order of a
tile's points are the same.

## What the code here does

The code keeps what the picture is made of and not how the game holds it: a block is its
grid of points once, where the game makes nine points of its own for each tile as it draws
it.

`odl::terrain::build_ground` makes the `GroundMesh` of a block from its grid, its quadtree
and the noise picture: the 129 by 129 points of the grid, each with its height, its shade
and the three numbers of its noise, in 12 bytes. Where a point stands is in its number.
The point in the middle of a tile also says what covers the tile: which texture, which
piece of road and how each of the two lies. `odl::terrain::Rules` holds the numbers in
which the releases differ. `noise_at`, `colour_of`, `water_colour`, `laid_on_tile`,
`day_colours` and `in_daylight` are the sums above, one each.

The triangles are the game's, a fan of eight about the middle of each tile, because the
colours of the points spread over the ground by them. Every block has the same ones, and
each names its tile's middle first: that is the point a triangle takes its tile's texture
and road from. Where a pixel lies in the tile's picture is worked out for the pixel, from
how far along the tile it is and how the picture lies, which comes to what the game's
coordinates at the nine points come to.

Every tile is built, at every distance. The game's choice between a node and its children
saved triangles that a card of today draws without effort: a block is 32,768 of them. It
also made the ground change shape as the eye came nearer. The quadtree's roughness and the
fixed-detail flag are so not used here.

`odl::terrain::BlockLoader` reads and builds blocks on a thread of its own, so that the
thread that draws the frames never waits for the disk. It is told which blocks are wanted,
the most wanted first, and each new list takes the place of the one before, so that a block
the eye has turned from is not read for nothing. With a block comes each texture of its
tiles that no block before it has brought, with its levels of detail
(`odl::terrain::texture_levels`). Whoever draws takes the blocks that are ready, as many in
a frame as it chooses, and gives them to the renderer. The loader rests while eight blocks
wait to be taken.

`odl::render::TerrainRenderer` draws the blocks it is given:

- The ground's textures are one stack of pictures in the 16 bits a pixel of the file,
  filled a texture at a time as blocks come to need them. Each has levels of detail down to
  a pixel, made here from the copy of 256: the far ground is blurred by them where the
  game changes to its copy of 128. The stack has room for every texture of the file, some
  118 MB of the card's memory, where the game keeps 224 textures at a time. Vulkan asks
  every device for the 16-bit format; a device that lacks it all the same, as an older Mac
  may through MoltenVK, has no other way here yet.
- The colour of a point is worked out in the vertex shader from the shade and the noise,
  with the game's numbers and the cut to a whole number, so the light of the day can change
  without the blocks being built again.
- A tile's piece of road is blended over its texture in the same pass. Both are multiplied
  by the same colour, which comes to what the game's second pass leaves.
- Textures do not repeat: the sampler holds the picture's edge.
- A block is drawn from where the eye is, the difference worked out in double precision,
  so the far corner of the terrain, two million units from its origin, is drawn as finely
  as the near one.
- A block's points are in the card's own memory, 200 kB of them, and 51 MB for the whole
  land. In memory that the program can write, a card of its own reads them across the bus
  in every frame, which can take longer than drawing them.
- Giving a texture or a block copies it to memory the card reads and records the commands
  that take it from there. They go to the card with the next frame, ahead of it, and
  nothing waits for them. A block that is dropped or replaced is let go when the card has
  done the frames that drew it.
- How far a tile's picture is cut short of its edges is the renderer's to be told, with
  the light of the day and the fog: a block is built the same for both releases.
- A block whose box, by its lowest and its highest ground, lies wholly beyond one edge of
  the view is left out of the frame, and its water by the box of its sheets
  (`odl::render::out_of_sight`).
- The fog is worked out for each pixel: the ground by its depth into the view, the water by
  its distance from the eye.
- The water takes the surface of [a level's water](level-drawing.md#what-a-pixel-shows),
  the colour of its corners in place of a lightmap, and waves by the world's x and z.

Where the game reads the blue of the noise past the picture's end, the code reads on from
the picture's start.

`odl::terrain::scenery_of` makes the props of a block as [above](#a-prop): where each
stands, with `height_at` for the ground under it, its ball, and the shade under the ball,
by `shade_under`. The block loader makes them on its thread, with the ground. A model of
the scenery comes with the first block that has a prop of it, as a texture does, and the
shade at a block's edge is read from the grid of the block beside it, so a prop is the
same whichever blocks are held.

`odl::terrain::placed_scenery_of` makes the [placed props](#a-placed-prop) of a block by
the same steps: those of the list that stand in the block, by their three angles and at
the scale of their models. A prop of a kind that starts switched off is counted and not
made. A prop of a kind that the game lights by its model where there is terrain has the
model's light factors with it; the kinds come from
[the import](../formats/prop-lights.md#getting-the-table). The block loader makes the
placed props with the scenery, and a model comes once for both.

The light of the day is one sun for the whole overworld, not a light kept for each prop.
`odl::terrain::sun_of` works out what is the same for every thing: the colour of the day
with the hour and the release's numbers in it, and how the light stands by a ball. A prop
adds the two things that are its own, its ball and its shade, and the shader makes the
game's light for it from them. `odl::terrain::sunlight` is the same sum for one thing,
for whatever is not drawn that way.

`odl::render::SceneryRenderer` draws the props of the blocks it is given in that sun,
through the renderer of models:

- A prop is drawn from where the eye is, as the ground is.
- A block's props are left out of a frame together when the box around their balls is out
  of sight, and a prop by its ball as a level's prop is.
- The placed props of a block are a list beside its scenery's, drawn the same way and
  shown or hidden on their own.
- All props within the reach of the view are drawn: the squares, the limit of 4,096
  objects and the list of large props are not kept.
- A prop is left out from `V − 2,048` units, where the game has let it fade to nothing
  (`odl::terrain::prop_reach`). The fading before that is not drawn: the prop is whole up
  to there. In the game's fog that is off by less than a hundredth of the prop's colour in
  the Collector's Edition and a twenty-fifth in the Steam release; with the fog off a prop
  is seen to come and go at once.
- The props of a model are drawn together, [by instancing](model-drawing.md#the-first-pass),
  each with its ball and its shade in its instance: a part of a model is one draw for all
  its copies in a slice of the view's depth, however many they are. A new hour changes one
  record for them all.
- A prop with light factors of its own is not in that sun, whose factors are the usual
  ones. Its light is worked out for it alone, by `odl::terrain::sunlight`, and it is drawn
  with a lighting of its own. 38 props of the overworld are.
- Where two props far beyond the game's view lie at one depth of a pixel, the one drawn
  later shows. Which that is follows the order of the draws and not the game's.
- The lights of light sources do not reach a prop yet, which the game adds to the sun. A
  prop near one would take a lighting of its own, with the sun first.

`odl::terrain::cover_of` makes the sprites of a block as [above](#the-ground-cover): the
size of each, where its middle is, the shade under it and which way round its picture is,
by the squares and the limit of the release. The block loader makes them with the props,
and the picture of a kind comes with the first block that has a sprite of it.
`cover_reach` and `cover_opacity` are the fading, and `cover_sway_at` the wind at a time.

`odl::render::CoverRenderer`, which the scenery renderer has, draws them after the props:

- A block's sprites are in the card's memory once, 32 bytes each: where it stands, how far
  ahead of the wind, half its sizes, its shade and which way round. The card stands each
  up: the vertex shader makes the four corners across the camera's level direction, moves
  the top two by the frame's wind, and takes the light, the fog and what is left of the
  sprite as the game does. The sprites of a kind in a block are one call.
- A sprite is drawn from where the eye is, as the ground is.
- The wind goes by the clock, as [the leaves'](model-drawing.md#leaves) does: the gust
  takes the mean of its steps, 95.75 of a turn's 1,024 a second, in place of a random one,
  so that a moment has one picture.
- A sprite that is whole and one that fades are drawn alike: the first gives an alpha of
  1, which leaves nothing of what is behind it.
- A block is left out of a frame when its box, widened by how far the wind may take a top,
  is out of sight, or all of it is farther than where a sprite is gone. The squares and
  their balls are not kept: the card clips a sprite that is out of the picture, and one
  that is gone is given no size.
- A picture has levels of detail, each made to cover as much as the picture does
  (`formats::cutout_levels`), where the game has one level, which glitters far away.
- A picture is kept at its size. The game makes a texture whose sides are the powers of
  two at or below the picture's (`00414750`), which halves the rows of kind 26's picture.
- A sprite is not mixed with the light of a light source, as nothing on the ground is yet.

`odl::terrain::under_red_sky` says where the red sky lies and what it makes of a segment's
settings, and `fog_of` gives the fog of the terrain in world units. `stretched` gives the
fog of a view that reaches farther than the game's: it starts and ends as many times as
far, so that as much of the view is clear. Nothing in the files holds the view to the
game's distance, which is of its fog, its far plane and the four by four blocks it keeps.

It does not yet draw:

- The items and the monsters of `TERRDATA.LST`.
- What streams from a placed prop, such as the fire of a camp, and the second model of a
  kind that has one. A placed prop that moves holds the start of its model's own
  animation, as [in a level](level-drawing.md#what-the-code-here-does).
- The dimming of one gate's sun by where the player stands.
- The light of light sources on the ground and on the scenery, and so the light the party
  carries.
- The Steam release's weather, which greys the fog, and its
  [sky of models](sky-drawing.md#the-steam-releases-sky-of-models).

## Open points

- What the second walk of the quadtree does at the sides of a node (`005342f0`): it is
  where neighbours of different detail would be made to meet.
- Which texture a node bigger than a tile is drawn with, and how the device is told to
  repeat it.
- How the texture and the vertex's colour are combined: `00410420` does not set it, and
  the code here multiplies them.
- How far the waves of the terrain's water slide. The vertex shader of the terrain slides
  them by a constant that the routine for a model's shaders (`00482d40`) sets and that was
  not read; the code here slides them as a level's.
- How the four segments of the terrain share it out, and the flag the Steam release also
  asks for before it shows the red sky (`007dab34`).
- The routine of the Steam release that lays a light on the grid (`005612a0`), and why it
  mixes towards a fixed colour.
- What a device without shaders draws of the terrain's water.
- Whether the place a leaf is turned to (`0311d360`) is the eye's in every view. The code
  here takes it to be.
- Whether the day's colour that lights a prop in the Steam release is the one that lights
  its ground. The sums of [the sun](model-drawing.md#the-sun) were read there, and the
  colour they start from was taken to be it.
- Whether the Steam release has the pictures of the ground cover go round at their edges
  as the Collector's Edition does: its sampler states are set through one routine, whose
  callers were not followed.
- The ground cover was read from the code and has not been held against the running game.
