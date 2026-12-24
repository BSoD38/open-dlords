# How the game draws the sky

Read in the executable of the Collector's Edition (1.5C); addresses are its own. The Steam
release has the same stars, moon and clouds by the same numbers, and
[a sky of models](#the-steam-releases-sky-of-models) behind them that the Collector's
Edition lacks: [the two releases](#the-two-releases).

`odl::sky` and `odl::render::SkyRenderer` follow this page as far as
[they go](#what-the-code-here-does); [the viewer](../viewer.md#the-sky) shows the result.

World units are used throughout, and angles are counted in 1,024ths of a turn.

## The frame

The sky is three things, drawn in this order before anything else of a frame, over a screen
cleared to [the colour of the fog](../formats/segment-table.md#the-colour-of-the-fog):

1. [The stars](#the-stars) (`00401590`, from the frame routine `00442b90`).
2. [The moon](#the-moon) (`0051a950`).
3. [The clouds](#the-clouds) (the rest of `0051b080`, which starts with the moon).

Over the overworld the terrain's frame (`00536c80`) calls `0051b080` before it draws the
ground. Over [a level under the sky](#where-there-is-a-sky) the frame routine calls it
through `0051b680` before it draws the level.

All three are around the eye: `0051b570` sets a camera that looks the way the view does and
stands at the origin of the world (`009cb700`), and the moon and the clouds are given from
there. Nothing of the sky moves when the party does.

Nothing of it writes depth, and none of it is in the fog. What is drawn later covers it;
where nothing is drawn, the sky shows. The far ground fades to the colour of the fog, which
is the colour behind the sky, so the sky has no edge at the horizon.

None of it is drawn while the camera is taken to be under water (`006b01e4`).

### The game's perspective

The stars are projected by the game's own arithmetic (`0040cb70`), which gives its
perspective in full. A point that is `x` to the right of the camera, `y` over it and `z`
ahead of it lies on the screen at

```
centre x + x / z × s        centre y − y / z × s        s = max(width, height) / zoom
```

(`00460ab0` sets `s`). The zoom is 1.6 in the Collector's Edition and 1.3 in the Steam
release, the same in every segment
([segment-table.md](../formats/segment-table.md#settings-that-are-not-imported)). On a
screen that is wider than high the view is therefore `2 × atan(zoom / 2)` wide: 77.3° in
the Collector's Edition and 66.0° in the Steam release, whatever the shape of the screen.
Its height follows from the shape: 61.9° and 52.0° at four to three.

## The stars

`0052d0f0` scatters 1,024 stars when the game starts. For each it draws two angles and a
brightness with [the game's random numbers](#random-numbers): `a` and `b` from 0 to 1,023,
and the brightness from 0 to 255. The star stands in the direction

```
(cos a × cos b, cos a × sin b, sin a)
```

so far away that only the direction counts. Angles drawn evenly do not spread the stars
evenly: they crowd towards the north and the south of the sky, where `a` is near a quarter
turn.

`0052d180` draws them, each as a point of one pixel that is neither blended nor tested,
when it is ahead of the camera and on the screen. Half of the stars are under the horizon,
where the ground hides them.

How strongly the stars show is `0.8 − daylight`, and nothing is drawn when that is 0 or
less (`00439460`): the stars come out as
[the daylight](../formats/segment-table.md#the-colour-of-the-fog) falls under four fifths
and are strongest at night, at 0.8. A star is a grey mixed with the colour of the fog. Each
of red, green and blue is

```
fog + (brightness − fog) × strength
```

cut to a whole number, with the fog's part of 255. A star that is darker than the fog is a
dark point in the sky.

The stars twinkle. The routine keeps one countdown of 50 milliseconds, from which it takes
the time of the frame once for every star it draws. Whenever the countdown runs out, the
star in hand gets a new change of brightness: one of eight, six apart, from −16 to 26. The
change is added to the star's brightness, which is then held within 0 to 255. Every star in
sight so takes a new brightness about twenty times a second, however many are in sight and
however long a frame takes, and the stars out of sight keep theirs.

## The moon

`0052d360` gives the moon's place by the clock. With `m` the minutes since midnight, and
a day's worth more when that is before noon, the moon stands at the angle

```
(m − 1440) × 160 / 240 + 256
```

on the circle that goes from the east (+x) over the zenith to the west: 16,384 units from
the eye, at `(cos, sin, 0)` of the angle. It is overhead at midnight, rises at 17:36 and
sets at 6:24. By day it is under the horizon. A day turns it by 960 units and not by the
full 1,024, so it jumps a little at noon, when nobody sees it.

`0051a950` draws it as one picture on the camera's plane: a rectangle about the moon's
place whose sides lie along the camera's right and its up, not turned to the eye. It is 12
units to the pixel of its picture (`00660fe8`), 1,536 units across for the 128 pixels of
`sky/moon.al4`. That file holds five pictures of the moon, of which the game shows the
fifth (`00660fe4`). Nothing writes either number: the moon has one phase and one size.

The picture is laid on the other way round from left to right: the corner at the camera's
upper left shows the picture's upper right.

It is drawn white, mixed with what is behind it by the alpha of its picture, with linear
filtering and from the one level of detail the picture has.

## The clouds

There are 24 clouds: flat pictures that lie level over the eye and drift north.

### Where a cloud is

`0051ae00` scatters them when the sky is set up. A cloud has a corner, a size and one of two
pictures, `sky/cloud-lg.al8` and `sky/cloud-sm.al8`. With the random numbers again:

- x and z of the corner are each from −3,072 to 3,071,
- its height is from 1,024 to 2,047,
- the picture is the large one or the small one, as likely one as the other,
- the cloud is 8 units wide and deep to the pixel of its picture: 4,096 for the large
  picture of 512 pixels, 2,048 for the small one of 256.

The cloud reaches from its corner towards greater x and z.

Every frame moves every cloud north by 16 units a second. The time of a frame is the mean
of the last seven and a tenth of a second at the most (`006af864`). A cloud whose corner
has come to 3,072 north of the eye is made anew (`0051af60`): x, height and picture are
drawn again, and it is put with its far edge at 3,072 south of the eye, where it cannot be
seen yet.

A cloud that has been made anew so drifts for two or four minutes before it shows, which
the clouds of the set-up do not: nearly all 24 are in sight when the sky is set up, and
about sixteen at a time once they have gone round.

### How a cloud is drawn

A cloud is not quite level. Its edge that is farther from the eye, north or south, hangs
lower than the other by

```
|z| / 3072 × height of the picture / 2
```

with `z` of the corner and the picture's height in pixels: up to 256 units for a large
cloud and 128 for a small one. Far clouds so lean down towards the horizon.

The picture lies on the cloud with its first row in the south and its first column in the
east. Seen from below with the north ahead, it is upside down.

A cloud is faint. Its picture's alpha is taken times an opacity of 255 that is 48 while
the corner is within 1,536 units north or south of the eye, and one less for every 32
units beyond, cut to a whole number; a cloud whose opacity is not above 0 is not drawn.
Every cloud so fades in from nothing as it comes and out again as it goes.

Its colour is its picture's times
[the light of the day](terrain-drawing.md#the-light-of-the-day) on the ground, cut to whole
numbers of 255: the clouds are bright by day and dark at night, and red under the red sky.
`0051b080` asks for that light itself (`0051ac40`).

The clouds are drawn from the highest down, so that a lower one lies over a higher one
(`0051ad70` sorts them after every frame). They are blended like the moon, with the same
filtering.

### The red sky's clouds

While the party is under [the red sky](terrain-drawing.md#the-red-sky) of the overworld's
first segment, the two pictures are `sky/firecloud-lg.al8` and `sky/firecloud-sm.al8`
(`0051a880`, which the frame routine calls when the party crosses the border). They are as
large as the usual ones.

## Where there is a sky

The terrain's four segments have a sky, and so have the eight segments of levels that
[the loader sets it up for](../formats/segment-table.md#the-colour-of-the-fog): 15, 36, 37,
39, 40, 41, 43 and 46. In segment 46 the frame routine takes it away on every level but
the first.

Under the red sky, where x is below 393,216 and z below 786,432, the game draws neither
moon nor stars, and lights the clouds red.

The Collector's Edition asks for the party's place alone, in every segment
(`00401590`, `0051a950`, `0051ac40`). A level stands in the world where
[its segment puts it](../formats/segment-table.md#arguments-of-the-level-reader), and
every level under the sky stands inside that rectangle. So in the Collector's Edition no
level has a moon or stars, and the clouds over every one of them are in the red sky's
light at all hours, though they are the usual clouds: the pictures change in the first
segment alone. The Steam release asks for the first segment in all three places.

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
| Behind them | The colour of the fog | Models of the sky, see below |

The light of the day that the clouds take [differs](terrain-drawing.md#the-two-releases)
as it does for the ground.

### The Steam release's sky of models

The Steam release draws a model of the sky first, before the stars. It has a table of
twenty names of models (`0078b080`): one for each of four kinds of weather by day, at dusk
and at night, a fourth row that the routine does not reach, and one model for the red sky.
`00533680` chooses by the clock and the weather, which it draws anew one hour in twelve,
and fades from one model to the next within five seconds. The model stands where the party
does and is drawn without writing depth.

None of this is built here. The files of these models use a form of curve that the reader
of [Granny files](../formats/gr2.md) does not read yet.

## What the code here does

`odl::sky` holds the sky as numbers, without drawing anything:

- `Random` is the game's generator.
- `stars` scatters the stars as the game does, and `star_strength`, `star_twinkle` and
  `star_colour` give what a star looks like.
- `moon_direction` gives where the moon stands at an hour, and `moon_corners` its four
  corners for a camera.
- `Clouds` holds the 24 clouds, moves them and makes them anew; `quads` gives those that
  show, with their corners and their opacity, in the order they are drawn.
- `under_red_sky`, `clouds_of_the_red_sky` and `over_level` are the rules of
  [where there is a sky](#where-there-is-a-sky), by `Rules` for the two releases.

`odl::render::SkyRenderer` draws a frame's sky in two draws that neither test depth nor
write it, so it has to be drawn first:

- The stars are one draw of as many instances. The vertex shader projects a star, finds
  the pixel it falls in and makes the four corners of that pixel; a star behind the eye
  gets no pixels. It also works out the star's colour, so that nothing of a star is
  touched from one frame to the next.
- The moon and the clouds are one draw from a small buffer of corners that is written
  anew for each frame, in the order above. A corner carries its place from the eye, its
  place in the picture, its light and its opacity, and which of three pictures it shows.
  Their depth is set to the middle of the view's, so that neither the near plane nor the
  far one cuts anything of them, wherever the view's reach is.

It is as the game draws it but for these:

- **Twinkling goes by the clock.** A star's change of brightness is worked out from the
  number of the star and the time (`star_chance`), not kept and drawn with the generator:
  every star changes twenty times a second at moments of its own, by the same eight
  steps. In the game a star changes a little less often when frames are long, and a star
  out of sight keeps its brightness.
- **A star is more than one pixel in a large picture.** One pixel is what the game draws
  and what is drawn here in a picture of fewer than 1,440 lines; from there a star is two
  pixels wide and high, and one more for every 720 lines, so that the stars do not fade
  away on a screen of many more pixels than the game was made for.
- **The alpha test is left out.** The game draws a pixel of the moon or of a cloud when
  its alpha is 1 of 255 or more. Less than that changes no colour of a picture with eight
  bits to a colour, so there is nothing to test.
- **The clouds move in steps of a tenth of a second at the most**, the longest frame the
  game counts, however long the time that is given.

The viewer scatters the stars and the clouds by numbers of its own choosing, the same in
every run. Its camera has a field of view of its own, not
[the game's](#the-games-perspective), so the moon and the clouds are not quite the size in
its pictures that they have on the game's screen.

Not built:

- The Steam release's [sky of models](#the-steam-releases-sky-of-models).
- Leaving the sky out under water.

## Open points

- Whether the picture of the moon is meant to be the other way round: it is how the
  routine lays it on.
- What the two pictures of `sky/` that neither release names were for, `sunmap.bmp` and
  `sunalpha.bmp`. No sun is drawn.
- The weather of the Steam release beyond the choice of a sky's model.
