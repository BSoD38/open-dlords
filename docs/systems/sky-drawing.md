# Drawing the sky

How the game draws the stars, the moon and the clouds. Steam uses the same ones with the same numbers, and adds [models of the
sky](#the-steam-releases-sky-of-models) behind them ([all differences](#the-two-releases)).

`odl::sky` and `odl::render::SkyRenderer` implement this page ([what is built](#what-the-code-here-does)), and [the
viewer](../viewer/README.md#the-sky) shows the result. Lengths are in world units and angles in 1,024ths of a turn.

**Source:** the code of the Collector's Edition (1.5C), which the addresses belong to unless they say Steam.

## The frame

The sky is three things, drawn in this order before anything else of a frame, over a
framebuffer cleared to [the colour of the
fog](../formats/tables/segment-table.md#the-colour-of-the-fog):

1. [The stars](#the-stars) (`00401590`, from the frame routine `00442b90`).
2. [The moon](#the-moon) (`0051a950`).
3. [The clouds](#the-clouds) (the rest of `0051b080`, which starts with the moon).

Over the overworld the terrain's frame (`00536c80`) calls `0051b080` before it draws the
ground. Over [a level under the sky](#where-there-is-a-sky) the frame routine calls it
through `0051b680` before it draws the level.

All three are camera-relative: `0051b570` sets a camera with the orientation of the view at
the origin of the world (`009cb700`), and the positions of the moon and the clouds are
relative to it. Nothing of the sky moves when the player does.

Nothing of it writes depth, and none of it is in the fog. What is drawn later covers it;
where nothing is drawn, the sky shows. The far ground fades to the colour of the fog, which
is the colour behind the sky, so the sky has no edge at the horizon.

None of it is drawn while [the camera is under water](#under-water).

### Under water

The camera is under water while the player it follows is: one that is in water deep enough to
swim, with its feet at least its height below the surface. The follow camera (`0051c1c0`,
Steam `00540370`) says so anew each frame in a flag (`006b01e4`, Steam `007f0f2c`), which the
routines of the sky test, and the frame routine [for the
fog](../formats/tables/segment-table.md#changes-while-a-segment-runs).

### The game's perspective

The stars are projected by the game's own arithmetic (`0040cb70`), which gives [its
perspective](camera.md#the-perspective) in full: the larger dimension of the screen, divided
by a zoom of 1.6 in the Collector's Edition and 1.3 in the Steam release, is the focal length
in pixels, the distance of the screen from the camera.

## The stars

`0052d0f0` scatters 1,024 stars when the game starts. For each it picks two angles and a
brightness with [the game's random numbers](#random-numbers): `a` and `b` from 0 to 1,023,
and the brightness from 0 to 255. The star lies in the direction

```
(cos a × cos b, cos a × sin b, sin a)
```

so far away that only the direction counts. Uniformly distributed angles do not spread
the stars uniformly: they crowd towards the north and the south of the sky, where `a` is
near 90 degrees.

`0052d180` draws them, each as a point of one pixel that is neither blended nor tested, when
it is in front of the camera and on the screen. Half of the stars are under the horizon,
where the ground hides them.

The intensity of the stars, `intensity` below, is `0.8 − daylight`, and nothing is drawn when
that is 0 or less (`00439460`): the stars come out as [the
daylight](../formats/tables/segment-table.md#the-colour-of-the-fog) falls under four fifths and are
brightest at night, at 0.8. A star is a grey blended with the colour of the fog. Each of red,
green and blue is

```
fog + (brightness − fog) × intensity
```

truncated to an integer, with the fog's channel out of 255. A star that is darker than the
fog is a dark point in the sky.

The stars twinkle. The routine keeps one countdown of 50 milliseconds, from which it
subtracts the frame time once for every star it draws. Whenever the countdown runs out, the
current star gets a new brightness offset: one of eight, six apart, from −16 to 26. The
offset is added to the star's brightness, which is then clamped to 0 to 255. Every visible
star so takes a new brightness about twenty times a second, however many are visible and
however long a frame takes, and the stars off screen keep theirs.

## The moon

`0052d360` gives the moon's position by the clock. With `m` the minutes since midnight, and a
day's worth more when that is before noon, the moon is at the angle

```
(m − 1440) × 160 / 240 + 256
```

on the circle that goes from the east (+x) over the zenith to the west: 16,384 units from the
camera, at `(cos, sin, 0)` of the angle. It is overhead at midnight, rises at 17:36 and sets
at 6:24. By day it is under the horizon. A day rotates it by 960 units and not by the full
1,024, so it jumps a little at noon, when nobody sees it.

`0051a950` draws it as a screen-aligned billboard: a quad about the moon's position whose
edges lie along the camera's right and up vectors, not rotated to face the camera. It is 12
units to the pixel of its image (`00660fe8`), 1,536 units across for the 128 pixels of
`sky/moon.al4`. That file holds five images of the moon, of which the game shows the fifth
(`00660fe4`). Nothing writes either number: the moon has one phase and one size.

The texture is mirrored horizontally: the corner at the camera's upper left shows the
image's upper right.

It is drawn white, alpha-blended over what is behind it by the alpha of its texture, with
linear filtering and from the one mip level the texture has.

## The clouds

There are 24 clouds: horizontal textured quads above the camera that drift north.

### Where a cloud is

`0051ae00` scatters them when the sky is set up. A cloud has a corner, a size and one of two
images, `sky/cloud-lg.al8` and `sky/cloud-sm.al8`. With the random numbers again:

- x and z of the corner are each from −3,072 to 3,071,
- its height is from 1,024 to 2,047,
- the image is the large one or the small one, with equal probability,
- the cloud is 8 units wide and deep to the pixel of its image: 4,096 for the large
  image of 512 pixels, 2,048 for the small one of 256.

The cloud extends from its corner towards greater x and z.

Every frame moves every cloud north by 16 units a second. The time of a frame is the mean
of the last seven and a tenth of a second at the most (`006af864`). A cloud whose corner
has come to 3,072 north of the camera is respawned (`0051af60`): x, height and image are
picked again, and it is placed with its far edge at 3,072 south of the camera, where it
cannot be seen yet.

A respawned cloud so drifts for two or four minutes before it shows, which the clouds of the
set-up do not: nearly all 24 are visible when the sky is set up, and about sixteen at a time
once they have wrapped round.

### How a cloud is drawn

A cloud is not quite horizontal. Its edge that is farther from the camera, north or south, is
lower than the other by

```
|z| / 3072 × height of the image / 2
```

with `z` of the corner and the image's height in pixels: up to 256 units for a large cloud
and 128 for a small one. Far clouds so tilt down towards the horizon.

The texture is mapped onto the cloud with its first row in the south and its first column in
the east. Seen from below with the north ahead, it is upside down.

A cloud is faint. Its texture's alpha is multiplied by an opacity out of 255 that is 48 while
the corner is within 1,536 units north or south of the camera, and one less for every 32
units beyond, truncated to an integer; a cloud whose opacity is not above 0 is not drawn.
Every cloud so fades in from nothing as it comes and out again as it goes.

Its colour is its texture's times [the light of the
day](terrain-drawing.md#the-light-of-the-day) on the ground, truncated to integers out of
255: the clouds are bright by day and dark at night, and red under the red sky. `0051b080`
asks for that light itself (`0051ac40`).

The clouds are drawn from the highest down, so that a lower one lies over a higher one
(`0051ad70` sorts them after every frame). They are alpha-blended like the moon, with
the same filtering.

### The red sky's clouds

While the player is under [the red sky](terrain-drawing.md#the-red-sky) of the overworld's
first segment, the two images are `sky/firecloud-lg.al8` and `sky/firecloud-sm.al8`
(`0051a880`, which the frame routine calls when the player crosses the border). They are
as large as the usual ones.

## No sun

Neither release draws a sun. By day [the moon](#the-moon) is under the horizon, and what
shows is the colour of the fog and the clouds, with the Steam release's
[model of the sky](#the-steam-releases-sky-of-models) behind them, whose textures of the day
have no sun either.

Both releases come with the two textures of one in `sky/`, `sunmap.bmp` and `sunalpha.bmp`:
a sun's disc with its glow, 60 pixels square, and its alpha. The files are the same in both,
and neither executable holds either name.

[The light of the day](model-drawing.md#the-sun) does not come from a place in the sky
either: the game makes it for each object, on the same side of it at every hour, and only its
colour goes by the clock. A sun is [an addition for later](../roadmap.md#phase-4-beyond-the-original),
off unless the player asks for it.

## Where there is a sky

The terrain's four segments have a sky, and so have the eight segments of levels that
[the loader sets it up for](../formats/tables/segment-table.md#the-colour-of-the-fog): 15, 36, 37,
39, 40, 41, 43 and 46. In segment 46 the frame routine takes it away on every level but
the first.

Under the red sky, where x is below 393,216 and z below 786,432, the game draws neither
moon nor stars, and lights the clouds red.

The Collector's Edition checks the player's position alone, in every segment (`00401590`,
`0051a950`, `0051ac40`). A level is placed in the world where [its segment puts
it](../formats/tables/segment-table.md#arguments-of-the-level-reader), and every level under the sky
lies inside that rectangle. So in the Collector's Edition no level has a moon or stars, and
the clouds over every one of them are in the red sky's light at all hours, though they are
the usual clouds: the images change in the first segment alone. The Steam release also checks
for the first segment in all three places.

## Random numbers

The game has one generator for all its chances (`009f9c70` holds its state). A number below
`n` is made by

```
state = state × 0x01DF5E0D        (32 bits)
number = ((state >> 16) × n) >> 16
```

Where the state stands when the stars and the clouds are scattered depends on everything
the game has done before: no two runs need show the same sky.

## The two releases

The stars, the moon and the clouds are the same in the Steam release, number for number.
What differs:

| | Collector's Edition | Steam Edition |
|---|---|---|
| Stars | `0052d0f0`, `0052d180`, from `00401590` | `00550e60`, from `00401ee0` |
| Moon | `0051a950` | `0053f310` |
| Clouds | `0051ae00`, `0051b080`, `0051af60`, `0051ad70` | `0053ec30`, `0053f5e0`, `0053ed90`, `0053ea90` |
| No moon, no stars, red light on the clouds | In the red sky's rectangle, whatever the segment | There, in the first segment alone |
| Zoom | 1.6 | 1.3 |
| Behind them | The colour of the fog | Models of the sky, see below (`00533680`) |

The light of the day that the clouds take [differs](terrain-drawing.md#the-two-releases)
as it does for the ground.

### The Steam release's sky of models

The Steam release draws a model of the sky first, before the stars (Steam `00533680`, which
the frame routine calls wherever [there is a sky](#where-there-is-a-sky)). The model is a
dome: half a sphere of 480 triangles with one texture of 256 by 256 texels, seen from
inside. Its file is one of [a table of names](../formats/tables/sky-model-table.md) in the
executable, by the sky and the weather.

**The sky** goes by the clock, and by the place:

| Sky | When |
|---|---|
| Of the day | From 6:00 |
| Of the dusk | From 18:00 |
| Of the night | From 20:00 until 6:00 |
| The red sky | At every hour in the first segment where x is below 393,216 and z below 786,432 |

**The weather** is a number from 0 to 3, fair when a segment is loaded. Whenever the hour
of the clock changes, the game takes [a random number](#random-numbers) below 12, and at 0
it takes a new weather below 4. Weather 3 is overcast: it also changes the light on the
dome and the colour of the fog, below.

That is all the weather does. Six instructions of the executable touch the number (Steam
`008c0088`): the loader sets it to 0 in two places (Steam `0044e0b0`), the routine of the
dome draws it anew and reads it for the model, the routine of the dome's light (Steam
`004a4800`) and that of the fog's colour (Steam `004455c0`) compare it with 3. There is no
rain, no snow, no thunder and no sound of any of them: the executable names no such file and
the install holds none. The number is not saved and not sent to the other players of a game.

The dice are cast in the routine that draws the dome, so only under a sky, and once however
many hours have gone by since it last ran.

Both releases keep what is left of an older weather, which does nothing either. The event
script `@SETWEATHER` of [`EVENTS.DCL`](../formats/tables/scene-tables.md), "Set Weather Conditions
0-Clear 1-Rain 2-Snow", has one opcode of its own, 25, which stores its argument in a number
(`006921e4`, Steam `007c9944`). The routine that scatters the stars when the game starts
(`004014a0`, Steam `00401f30`) sets that number to 0, with a few more beside it and a time
drawn at random (`00401530`, Steam `00401e80`). Nothing reads any of them, and no trigger of
either release runs the event. The Collector's Edition also has a console command `weather`
that [does nothing](../formats/configuration.md#commands); the Steam release does not have
the command.

**The fade.** The routine holds two models, the one in place and one coming in. When the sky
or the weather asks for another model than the one it is heading for, the new one starts
coming in with an opacity of 0, which rises to 1 in five seconds; then it is the one in
place. A model that was still coming in is dropped, unless it was past half of its fade
and the weather is unchanged: then it takes the place at once and the new one fades in over
it. A segment is loaded with the fair sky of the day in place whatever the hour, so the
right sky fades in over the first five seconds.

**The placement.** The dome is drawn through [the routines that draw any
model](model-drawing.md), 1,024 times as large as its file has it and without rotation, at
the player's position less 32,768 units of height. Its radius is then about 45,800 units:
the zenith is some 13,000 units above the player, and the rim, as far below the player as
the centre, is where the ground's fog has long hidden everything. It moves with the player,
so nothing of it ever comes nearer. Its file has an animation of three and a third seconds
that leaves it still: the one curve of it [holds no
rotation](../formats/gr2.md#the-curves-of-the-newest-tag).

**The states.** It writes no depth, is not in the fog, and is culled like any model that is
not mirrored, which leaves the inside of the dome. The model in place is opaque; the one
coming in is alpha-blended over it by its opacity.

**The light.** A model of the sky is lit like a prop, but by one light of its own in place
of those around it (Steam `004a4800`). The light is at the player's position. Its range is
32 times the radius of the sphere around the dome's bounding box, some 2,200,000 units, so
its [falloff](model-drawing.md#the-sums) takes off less than 3 hundredths anywhere on the
dome. Each channel of its colour is the square of [the light of the
day](terrain-drawing.md#the-light-of-the-day) on the ground, out of 255, divided by 256:
white at noon, and 81 of 255 at night. Under an overcast sky all three channels are that of
the blue, times 102 / 255. Being the only light, it stands where the main light of [the
sums](model-drawing.md#the-sums) stands, but the routine marks it as a plain one, and a
plain light brings neither ambient light nor a highlight (Steam `0049a130`, `0049a2a0`).
With the diffuse factor of 1.33 that every model without factors of its own has, a pixel of
the dome is

```
texture × min(colour × 1.33 × falloff, 1) × max(N · L, 0)
```

where N is the normal, which points into the dome, and L the direction to the player. The
player is nearer the zenith than the centre of the sphere is, so N · L is 1 overhead and
0.7 at eye level: the sky is the brighter the higher one looks, and never brighter than its
texture.

While [the camera is under water](#under-water) the dome is drawn all the same, the only part
of the sky that is. The colour of its light is then that of [the fog under
water](../formats/tables/segment-table.md#the-colour-of-the-fog), rule 4, times 3, 1.35 and 0.5 for
red, green and blue and times 1.9: 45.6, 61.56 and 26.6 of 255 at every hour and in every
weather, a dim green.

The Steam release's routines that hand a light to the shaders match those of the
Collector's Edition, and the sums are taken to be the same. The shaders themselves were
not read in the Steam release.

**The fog under an overcast sky.** While the weather is 3, the two [colour rules of the
fog](../formats/tables/segment-table.md#the-colour-of-the-fog) that go by the day, 0 and 1, give
another colour (Steam `004455c0`): the rule's blue at that daylight times 0.384, 0.504 and
0.552 for red, green and blue, a grey with a little blue in it. The other rules keep their
colour.

The Steam release has a second way to light models, with the fixed-function lights of
Direct3D, for a graphics card without the shaders it otherwise uses. It was not followed.

## What the code here does

`odl::sky` holds the sky as numbers, without drawing anything:

- `Random` is the game's generator.
- `stars` scatters the stars as the game does, and `star_intensity`, `star_twinkle` and
  `star_colour` give what a star looks like.
- `moon_direction` gives the direction of the moon at an hour, and `moon_corners` the four
  corners of its quad for a camera.
- `Clouds` holds the 24 clouds, advances them and respawns them; `quads` gives those that
  show, with their corners and their opacity, in the order they are drawn.
- `under_red_sky`, `clouds_of_the_red_sky` and `over_level` are the rules of
  [where there is a sky](#where-there-is-a-sky), by `Rules` for the two releases.
- For [the Steam release's sky of models](#the-steam-releases-sky-of-models): `sky_at` gives
  the sky of an hour and `weather_after_an_hour` the weather as the game draws it;
  `SkyModels` holds the model in place and the one coming in, and fades as the game does;
  `dome_of` places a model's vertices around the viewer, `dome_light` gives its light,
  `dome_light_under_water` that of a camera under water, and `fog_colour` the colour of the
  fog in a weather.

`odl::render::SkyRenderer` draws a frame's sky in a few draw calls that neither test depth
nor write it, so it has to be drawn first:

- A model of the sky is one draw call for each of its textures, from vertices that are
  placed once, relative to the viewer, and stay in GPU memory. The pixel shader works out
  the one light. The model coming in is drawn the same way over the one in place, blended
  by its opacity. Their depth is set like that of the moon and the clouds, below.
- The stars are one instanced draw call, an instance to a star. The vertex shader projects a
  star, finds the pixel it falls in and makes the four corners of that pixel; a star behind
  the camera gets no pixels. It also computes the star's colour, so that nothing of a star is
  rewritten from one frame to the next.
- The moon and the clouds are one draw call from a small vertex buffer that is rewritten for
  each frame, in the order above. A vertex carries its camera-relative position, its texture
  coordinates, its light and its opacity, and which of three textures it samples. Their depth
  is set to the middle of the depth range, so that neither the near plane nor the far one
  clips them, whatever the view distance.

It is as the game draws it but for these:

- **Twinkling is a function of the time.** A star's brightness offset is computed from the
  index of the star and the time (`star_chance`), not stored and picked with the generator:
  every star changes twenty times a second at moments of its own, by the same eight steps. In
  the game a star changes a little less often when frames are long, and a star off screen
  keeps its brightness.
- **A star is more than one pixel in a large frame.** One pixel is what the game draws and
  what is drawn here in a frame of fewer than 1,440 lines; from there a star is two pixels
  wide and high, and one more for every 720 lines, so that the stars do not fade away on a
  screen of many more pixels than the game was made for.
- **There is no alpha test.** The game draws a pixel of the moon or of a cloud when its alpha
  is 1 of 255 or more. Less than that changes no colour of a render target with eight bits a
  channel, so there is nothing to test.
- **The clouds move in steps of a tenth of a second at the most**, the longest frame the
  game counts, however long the time that is given.
- **A model of the sky is lit per pixel with its normal renormalised there**, like every
  model here. The game's shaders interpolate between the dome's 257 vertices, which are
  close enough for the two to look alike.
- **The fade goes by the time that is given.** The game adds the time it counts for each
  frame (Steam `007f0584`), which was not checked for a limit like that of [the
  clouds](#the-clouds).
- **Returning to the model in place ends a fade.** The game then fades that model in over
  itself, which shows the same.

The viewer scatters the stars and the clouds with seeds of its own choosing, the same in
every run. Its camera has [the game's perspective](camera.md), so the moon and the clouds are
as large in its frames as on the game's screen. It is [given its
weather](../viewer/README.md#the-sky) and does not draw one, and it opens under the sky of its
hour, without the fade from the fair sky of the day that starts a segment in the game.

A scene says whether [the camera is under water](#under-water), and the sky then has
neither stars nor moon nor clouds. The game says so while the top of the player it follows
is below the surface, which is the game's own test. The viewer's camera follows nobody, so
there it is the camera itself that has to be under the surface.

Not built:

- The game's clock, which would change the weather.

## Open points

- Whether the texture of the moon is meant to be mirrored: it is how the routine maps it.
