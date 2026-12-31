# How the game draws its effects

An effect is what a spell or an attack shows. [Eight kinds light what is around
them](effect-lights.md), and that page has how long and where they live. This page is about
what is seen of them and of [the kinds that give no light](#the-kinds-that-are-not-lit): a
sprite that faces the camera, a glow behind it, a trail of puffs, the particles of the
emitters that follow an effect or are left where it ends, the quads that do not face
the camera, of rings that lie flat and of beams, bolts of [lightning](#lightning), the
sprites of [streams and clouds](#streams-and-clouds), the [models](#models) and what is
[on a creature or goes for one](#rings-that-rise). [Every kind of
effect](#every-kind-of-effect) lists them all, and [another page](effect-launching.md) has
what launches each kind.

It was read from the Collector's Edition (1.5C). Of the Steam release the lists were read
that the [effect table](../formats/effect-table.md) is imported from, the effects on a
creature, and [how the effects of spells fly and whom they
meet](#how-an-effect-gives-its-spell).

| | 1.5C |
|---|---|
| Draws a billboard | `0051e020` |
| Sets the render states of the effects | `0040ee40` |
| Sets a blend mode | `0040eb90` |
| Makes an effect of a kind | `0044fc60` |
| Gives a kind its routines, its scale and its life | `00524ad0` |
| Draws a burst | `00523580` |
| Runs and draws a missile | `00521e30`, `00522600` |
| Runs and draws a missile that is a row of sprites | `00521c00`, `00521cc0` |
| Draws an orb | `00523100` |
| Makes the emitters of a kind that is nothing else | `00522a50`, `00523990`, `00523a40`, `00523f90` |
| Runs and draws the wide sprite | `00523ab0`, `00523b60` |
| Draws a flat quad | `0044dab0` |
| Runs and draws the rings | `00521940`, `00521a90` |
| Runs and draws a beam, and draws one quad of it | `00524450`, `005246c0`, `00524320` |
| Runs and draws the beam that lasts, and draws its quad | `00524130`, `00524210`, `00524030` |
| Runs and draws lightning | `00528000`, `00528550` |
| Sets up a bolt, gives it its shape for a frame, and hands out its triangles | `005ab260`, `005ab830`, `005ad1e0` |
| Makes a stream, and a cloud | `00526270`, `00526b90` |
| Places a beam, and a stream or a cloud, by who made it and who it is for | `0051e480`, `0051e740` |
| Runs the streams and the clouds | `00527e20` |
| Sends and moves the sprites of a stream | `00526410`, `00527480` |
| Sends and moves the sprites of a cloud | `00526dd0`, `00527a80` |
| Advances the frames of their sprites, and draws them | `00525500`, `00525970` |
| Draws a glow | `0051f310` |
| Gives a kind of effect its trail | `0051fab0` |
| Leaves, runs and draws the puffs of a trail | `0051f760`, `0051f3c0`, `0051f500` |
| Makes the model of an effect, and draws it | `0051ffe0`, `0051fec0` |
| Says where an effect on a creature is, and gives the axes of a socket | `0051f1b0`, `0052db40` |
| Runs and draws the model of a status | `005205e0`, `005209c0` |
| Runs and draws the model about a creature's feet | `00520b30`, `00520d00` |
| Runs and draws the rings that rise | `00521470`, `00521800` |
| Makes the bubbles, makes one, runs and draws them | `0051ecd0`, `0051eaa0`, `0051ede0`, `0051f030` |
| Turns an effect to its target, and flies it | `0051df20`, `0051e240` |
| Says which creature a flight meets, and which one a sprite of a stream | `0050d4f0`, `00527190` |
| Says whether a creature guards, and whether it sends back | `004187f0`, `00418690` |
| Applies the spell of an effect that has ended, and deals the stream damage of one | `0044f740`, `0041f1d0` |
| Gives the spell of an effect to all within reach | `00527bb0` |
| Runs the emitters that go for a creature | `00520f50`, `005211c0` |
| Runs the emitter that turns at its maker | `005231d0` |
| Runs the emitters of a creature that is hurt | `00523640` |
| Makes an emitter | `00485390` |
| Moves, aims or stops an emitter | `0048a630` |
| Runs an emitter and its particles | `00484290` |
| Fades a particle | `00485250` |
| Draws the particles of an emitter | `00489cd0` |

## Billboards

Everything an effect shows is a billboard: a quad on the view plane, with a frame of a
texture on it. The game takes the centre into view space and puts the four corners at the
half width and the half height to each side of it there, so the quad faces the plane of the
view and not the eye, and it does not roll with what it belongs to. The frame is upright on
it, its first row at the top.

- A billboard is drawn only when its centre is between 256 and 49,152 world units ahead of
  the camera.
- The texture coordinates go from the first texel to the last, not to the edges of the
  texture: over 255 texels of a texture 256 wide.
- The states: no fog, no culling, the depth test on and no depth written, linear filtering,
  and a pixel is drawn when its alpha is 1 of 255 or more.

A blend mode sets the alpha of a pixel to the texture's times an opacity, and one of three
ways to put the pixel on what is drawn already:

| Mode | What is drawn |
|---|---|
| By alpha (1, 2, 5) | The colour by its alpha over what is behind it |
| Added (3, 9) | The colour times its alpha, added to what is behind it |
| Multiplied (8) | The colour times what is behind it, plus what is behind it times what the alpha leaves |

The added modes ask Direct3D for the source's alpha and the destination's. The game draws
to a target without alpha, whose alpha reads as 1, which makes the mode an addition.

Two kinds of quad do not face the view plane. They are drawn with the same states, and the
game clips them to its view instead of leaving them out by their centre.

**A flat quad** lies level, at a half width and a half depth to each side of its centre,
turned about the vertical by an angle. The frame's first row is at the side that the
angle turns the world's +Z to. Before it is drawn its centre is moved 320 units nearer the
camera, along the line to it, so that the quad shows over the ground it lies on.

**A quad of a beam** runs from one point to another, at a half width to each side of the
line between them. It is turned about that line to face the camera: its width lies along
the cross product of the line's direction with the direction from the line to the camera.
Nothing is drawn for a camera on the line. The frame's first row is at the first point.
Each corner has a colour, which the texture is multiplied by, and one mode (4) draws the
colour alone, at an opacity, over what is behind it.

## What each kind shows

The numbers are those of [effect textures](../formats/effect-table.md#the-textures) and of
[kinds of emitter](../formats/effect-table.md#the-kinds-of-emitter).

| Kind | Glow | Sprite | Trail | Emitters with it | Emitters where it ends |
|---|---|---|---|---|---|
| Burst | | 99, half size 1,536, by alpha | | | |
| Fire missile | 110, half size 336 | 110 | Of smoke | 41 with texture 108; 42 with 110 | 43 with 108; 45 with 110 |
| Bolt | 118, half size 440, opacity 180 of 255 | 115 | | 51 with 115, 116, 117; 42 with 115, at 0.85 | 52 and 53 with 115, 115, 116 |
| Shadow missile | 126, half size 440, opacity 180 of 255 | 126 | | 51 with 126; 42 with 128, at 0.85 | 52 with 126; 53 with 128 |
| Orb | 118, half width 440 and half height 220 | 108, half width 256 and half height 64 | | Two of 54 with 108, 119, 120 | 53 with 115, 115, 121, at 0.65 |
| Swirl | | | | 36 and 37 with 95 | 62 with 95, at 2; 63 with 95, at 3 |
| Flare, shadow flare | | | | | |

A flare is a light and nothing else.

**A sprite** is added to what is behind it, with a half size of 256 unless the table says
otherwise. Its texture goes one frame further every 33 ms. The burst's goes one frame every
62 ms and the burst ends with the last, which is where
[its life](effect-lights.md#how-the-lit-kinds-behave) comes from.

**A glow** is drawn before the sprite, by its alpha, with a frame of its texture that is
picked at random every time it is drawn. It flickers.

**A missile** is drawn while it flies. Its two emitters are at the missile, aimed back along
its path. When something stops it they emit no more, and the two of its end are made where
[what it leaves](effect-lights.md#how-the-lit-kinds-behave) is put, 256 units nearer the
camera, with the directions of their kinds.

**An orb** has its two emitters at its own place, aimed level and away from each other, and
turns them one and a half times a second, from an angle picked at random when it is
launched. Once it is stopped it stays drawn for the 400 ms that its light lasts, its sprite
on the frame it had, and its emitters emit no more. The emitter of its end is made with the
flare, at the flare's place.

**A swirl** carries one emitter round a circle of 1,024 units around its place, one and a
half times a second, and a second one 6,144 units above the first. The first sends its
particles up and the second down. When its three seconds are over they emit no more, and
the two of its end are made at its place.

### Trails

A missile with a trail leaves puffs behind it as it flies: so many a second, spread along
what it flew in the frame.

| | Fire | Sparks | Smoke | Shadow |
|---|---|---|---|---|
| Of | The fire missile | Kind 98 | Kind 106 | No kind |
| Texture | 110 | 95 | 109 | 128 |
| Blend | By alpha | By alpha | By alpha | Multiplied |
| A puff every | 20 ms | 15 ms | 20 ms | 10 ms |
| A puff lasts | 0.35 s | 0.1 s | 0.5 s | 0.5 s |
| Half size | 256 | 256 | 64 | 16 |
| Growth | 1 | 1 | 6 | 16 |
| It rises, in units a second | | | Up to 48 | Up to 32 |
| Opacity at first | Full | 0.35 | Full | Full |

A puff starts on a random frame of the texture and takes a random share of the rise, and of
the growth a random share between 0.5 and 0.975. Its opacity goes from the trail's to
nothing over its life. Its half size goes from the trail's to that times its growth: a puff
of fire shrinks a little and a puff of smoke grows to between 3 and 5.85 times its size.
The game holds 47 puffs for an effect. The trail goes with its missile: the puffs are not
drawn once the missile has ended.

**The shadow missile leaves no puffs**, in either release. The trail of shadow is set up,
and the routine that draws a missile asks for it for the shadow missile (`00522600`). But
puffs are left and drawn only for an effect that was given a trail, and the routine that
runs a missile gives one to kind 98 and to the fire missile alone (`00521e30`, Steam
`00545900`). The only other call of the routine that gives a trail is kind 106's, and
nothing else writes the effect's trail (Steam `00543770`, with the same two calls).

One more trail is set up and given to no kind, of texture 95 for 0.75 seconds at a half
size of 64.

## The kinds that are not lit

A hundred and twelve more kinds give no light: thirty-four made of the same parts, three
that are [lightning](#lightning), sixteen that are [streams and clouds](#streams-and-clouds)
of sprites, forty-five that are [models](#models), six that are [rings over a
creature](#rings-that-rise), one that is [bubbles](#bubbles) and seven that are emitters
which [go for a creature](#emitters-that-go-for-a-creature) or [are on
one](#emitters-on-a-creature). They go by the game's numbers here, as [the lit
kinds](effect-lights.md#the-kinds-that-are-lit) do beside their names.

### Missiles

| Kind | Units a second | Glow | Sprite | Emitters with it | Emitters where it stops | Leaves |
|---|---|---|---|---|---|---|
| 23 | 8,192 | 10, half size 420 | 9, by alpha | 75 with 11, 10; 76 with 10 | 77 with 11, 10; 78 with 9, 10 | |
| 36 | 6,144 | | 30, half size 160 | 51 with 30; 42 with 30, at 0.65 | 52 and 53 with 30, at 0.65 | |
| 98 | 8,192 | | 95, with the trail of sparks | | | A burst |
| 99 | 8,192 | | 96 | | | A burst |
| 100 | 8,192 | | 97 | | | A burst |
| 128 | 4,096 | 114 | 128 | 71 with 131 | | |
| 129 | 4,096 | 118 | 134 | 71 with 108 | | |
| 130 | 4,096 | 106 | 133 | 71 with 120 | | |
| 131 | 4,096 | 135 | 127 | 71 with 132 | | |
| 97 | 16,384 | | A row of 94 | | 32 with 94 | A burst |
| 101 | 16,384 | | A row of 98 | | 32 with 98 | A burst |

They fly until something stops them, the world or [a creature](#how-an-effect-gives-its-spell),
as [the lit missiles](effect-lights.md#how-the-lit-kinds-behave) do. Only a missile that leaves
something is moved 256 units nearer the camera before it ends: one that leaves nothing makes the
emitters of its end where it was stopped.

**Kinds 128 to 131** are a glow of half size 3,072 and a sprite of half size 768, both drawn
1,024 units behind the missile on its path. They fade in over the first second of the
flight: the opacity of the glow goes from nothing to 32 of 255 in whole steps, the sprite's
is twice the glow's, and neither is drawn before the glow's is 1. The sprite goes one frame
further every 333 ms.

**Kinds 97 and 101** are twelve sprites of half size 64 in a row, the first at the missile
and each of the others 28 units behind the one before, on the missile's path. They are
added to what is behind them, and each shows a frame of the texture picked at random every
time it is drawn. Where the missile is stopped it leaves its burst and its emitter, there
and not nearer the camera.

### Emitters and nothing else

| Kind | Emitters | At a scale of |
|---|---|---|
| 21, 114 | 43 and 45 with texture 95 | 0.75 |
| 95 | 43 and 45 with 30 | 0.75 |
| 96 | 43 and 45 with 115 | 0.75 |
| 118 | 43 and 45 with 116 | 0.75 |
| 122 | 43 and 45 with 110 | 0.75 |
| 125 | 43 and 45 with 126 | 0.75 |
| 68 | 77 with 11, 10; 78 with 9, 10 | 0.75 |
| 109 | 39 with 108; 44 with 109 | 1 |
| 110 | 40 with 107 | 1 |
| 113 | 49 with 109 | 2.5 |
| 132 | 72 with 137 | 2.5 |
| 123 | 66 with 128 | 2.5 |

Such a kind makes its emitters where it is put, with the directions of their kinds, and is
over at once: the emitters emit for the time that their kinds give them. Kind 123 lasts
three seconds and then tells its emitter to emit no more. The emitter's kind emits for 0.4
seconds in both releases, so that changes nothing. The pairs 43 with 45 and 77 with 78 are
those that the fire missile and kind 23 leave where they stop.

### A second burst and a wide sprite

**Kind 103** is the burst with texture 100 in place of 99: a frame every 62 ms, and over
with the last.

**Kind 120** is one billboard of half width 1,024 and half height 512 with texture 125,
drawn by its alpha. It shows the frames 0, 1, 0, 2, 3, 2 over and over, one every 62.5 ms.
It stays for 30 seconds and then fades for two more: its opacity is what it has left of
them, as a share, in steps of 1 of 255 and never less than one step.

### Rings

**Kinds 26 to 29** are three [flat quads](#billboards) with texture 4, 5, 6 or 7, drawn by
their alpha. Kind 26 is put at its target and the other three where they were launched
from. The first ring is there at once, the second after 75 ms and the third after 150.

- A ring starts with a half size of 512 and widens by 32,768 units a second, a speed that
  falls by three times itself every second: after a second the half size is about 10,900,
  and it ends near 11,435.
- It is whole for its first second, fades evenly over the next two and is gone.
- The first ring lies 512 units under the effect's place, the second 256 under it and the
  third at it, each turned a third of a turn more than the one below.

The effect is over after 3,150 ms, with its last ring. The game also turns the rings by the
effect's direction, read as three angles of 1,024 to a turn: a third of a degree at the
most, which the code here leaves out.

### Beams

**Kinds 88, 89 and 105** are a beam from the caster to its target, for 2,400 ms. [Both ends are
taken anew every frame](#where-a-beam-or-a-stream-is), and then the beam is cut where the world
stops it, and by a creature within 128 units of it, which it hits. It is drawn in
[quads](#billboards) with texture 101, added to what is behind them at an opacity of 145 of 255:
as many quads of one length as the beam is 128 half widths long, rounded down, and one at the
least.

| Kind | Half width | Colour | Emitters where it ends |
|---|---|---|---|
| 88 | 64 | 0, 255, 0 | 80 with 116, 116, 132, at 0.5; 81 with 116, at 1.25 |
| 89 | 64 | 128, 0, 255 | 80 with 92, 92, 131, at 0.5; 81 with 92, at 1.25 |
| 105 | 52 | 255, 224, 0 | 80 with 115, 115, 108, at 0.5; 81 with 115, at 1.25 |

The two emitters are moved to the beam's end every frame and aimed back at its start. When
the beam is over they emit no more.

**Kind 104** is a beam of a half width of 16 and of the colour 255, 64, 0 alone, without a
texture, drawn over what is behind it at an opacity of 145 of 255, as one quad. Every frame
it reaches 49,152 units in the direction it was aimed, or to where the world stops it, or
512 units past where a creature is within 128 units of it. It has no emitters and no end of
its own, and [nothing in the game launches
it](effect-launching.md#the-kinds-that-nothing-launches).

### Lightning

**Kinds 92, 93 and 137** are a bolt from 32 units above where a beam would start to its
target, for 2,400 ms. Every frame it is cut as a beam is, by the world and by a creature
within 128 units, which it hits from 350 ms on. Where it meets no creature it hits its
target all the same, one behind a wall too.

| Kind | Colour of the core, and of the glow at the start | Of the glow at the end | Textures of the emitters |
|---|---|---|---|
| 92 | 32, 0, 160 | 16, 0, 96 | 126 |
| 93 | 160, 120, 0 | 96, 80, 0 | 115 |
| 137 | 0, 24, 160 | 0, 24, 96 | 95 |

**Its shape** is a cubic Hermite curve from the one place to the other, cut into 23 equal
steps of its parameter. The bolt is a strip along those 24 points: each point is widened to
both sides along the cross product of the direction from the point before and the line from
the camera, with the top of the texture above a bolt that runs to the right. Its half width
goes in straight lines through these values, and at both ends a transparent tip reaches
0.25% of the bolt's length farther:

| Share of the points | 0 | 0.2 | 0.5 | 0.8 | 1 |
|---|---|---|---|---|---|
| Half width | 61.44 | 307.2 | 204.8 | 614.4 | 122.88 |

**It bends** by its two tangents. They are zero when the bolt is made, picked anew within
the first 190 ms and every 190 ms from then on. The new tangent at the start is the offset
from the start to the end, and the one at the end 0.9 of it, each with up to a fifth of that
offset's length added or taken off on every axis at random. The start turns from its last
tangent to the new one over the 190 ms, and the end jumps to it.

**It grows** over its first 300 ms: it reaches a fifth of the way at once and the rest by the
square of the share of that time. Until it has grown its start keeps its last tangent. Over
its last 100 ms it fades out.

**It is drawn** with texture 12, twice over the same strip. Both times it is added to what is
behind it, multiplied by its alpha, and only where that alpha is 25 of 255 or more:

- **The core** is the upper half of the texture. Its colour goes from the kind's, where the
  texture is transparent, to the texture's own, which is white, where it is opaque.
- **The glow** is the lower half, multiplied by a colour that goes from the one of the start
  to the one of the end, while its opacity goes from 255 to 128 of 255.

The texture repeats along the bolt, once every 0.43953 × length + 1.61217 units, and runs
towards the bolt's end by 49.2921 × length^0.5169 units a second. The length is the
straight distance as far as the bolt has grown.

After 350 ms the bolt gets two emitters, of kinds 80 and 81 at 2 and 3 times their size.
They are moved, aimed and stopped as those of a beam are.

### Streams and clouds

**Sixteen kinds** are not effects as the others are. The game keeps them as up to 32
records of their own, each with up to 128 sprites, and draws them after the other effects
and before the particles of the emitters. A record has where it was launched from and its
target, and the game [takes both anew every frame](#where-a-beam-or-a-stream-is).

A **stream** sends a sprite every so often for a set time, from where it was launched
towards its target:

- **Its aim sways.** The point it is aimed at goes from side to side of the target, level
  and square to the line to it, up to 512 units either way. It moves 1,024 units a second,
  but only in a frame that sends a sprite.
- **A sprite starts** where the stream does, up to 64 units off on every axis, on a frame of
  its texture picked at random, and flies straight at the stream's speed. Sprites sent in
  one frame start as far apart as they would have flown.
- **It grows** from its first half size to its last over three quarters of the way to the
  point it was aimed at.
- **It sinks** by its kind's lift, in units a second, once it has flown three quarters of
  its reach. Most kinds have none.
- **It lands** where the world stops it or at the end of its reach. It then drifts 1,024
  units a second in a new direction, its own turned back with up to 512 units added on
  either level axis and up to 512 upwards, fades out evenly and shrinks to half its last
  size over its kind's fading time, and is gone.
- **A creature in its way is hit** (`00527190`): the sprite lands there and the creature takes
  the stream's spell. So a sprite touches one creature, once. The creature is a cylinder
  about its body, three quarters as wide as its radius, and the kind of the stream says how
  much farther out it is touched. The dead are passed, and so is whoever sent the sprite. Only
  creatures within 8,191 units of the stream are looked at, or as far off as its target is if
  that is farther.
- **A creature that [guards](#a-guard)** against the stream is not hurt. The sprite lands, or
  flies back.
- **The frames** of its texture go by 18 a second.

The stream is over when its time is up and the last of its sprites is gone.

| Kind | Textures | Blend | A sprite every | Half size | Speed | Opacity | For | Lift | Reach | Fades over | Touches farther by |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 24 | 124 | Alpha | 50 ms | 96 to 1,024 | 2,048 | 128 | 2.1 s | -128 | 4,096 | 1.5 s | 1,024 |
| 25 | 110 | Added | 25 ms | 128 to 640 | 4,096 | 255 | 3 s | | 3,072 | 0.5 s | 512 |
| 31 | 11, 8, 10 | Alpha | 25 ms | 128 to 640 | 8,192 | 255 | 2.5 s | | 8,192 | 0.5 s | 512 |
| 35 | 128 | Alpha | 25 ms | 128 to 640 | 4,096 | 255 | 3 s | | 3,072 | 0.5 s | 1,024 |
| 41 | 31, 31, 31 | Alpha | 15 ms | 128 to 640 | 6,048 | 255 | 2.5 s | | 6,144 | 0.5 s | 768 |
| 67 | 127 | Alpha | 50 ms | 96 to 1,024 | 2,048 | 128 | 1.2 s | -128 | 2,048 | 1.5 s | 1,024 |
| 69 | 110 | Added | 25 ms | 128 to 640 | 4,096 | 255 | 2.5 s | | 8,192 | 0.5 s | 1,024 |
| 90 | 109 | Alpha | 25 ms | 128 to 640 | 12,840 | 255 | 2.5 s | | 12,288 | 0.5 s | 768 |
| 91 | 24, 23, 124 | Alpha | 25 ms | 128 to 640 | 8,192 | 255 | 2.5 s | | 6,144 | 0.5 s | 512 |
| 94 | 128 | Alpha | 25 ms | 128 to 640 | 4,096 | 255 | 3 s | | 7,168 | 0.5 s | 1,536 |
| 124 | 110 | Added | 25 ms | 128 to 640 | 4,096 | 255 | 2 s | | 5,120 | 0.5 s | 512 |
| 134 | 127 | Alpha | 50 ms | 96 to 1,280 | 2,560 | 128 | 1.75 s | -128 | 5,120 | 1.25 s | 1,536 |
| 135 | 110 | Added | 50 ms | 128 to 1,024 | 3,072 | 255 | 1 s | -1,024 | 3,072 | 0.35 s | 1,024 |
| 136 | 110 | Added | 25 ms | 128 to 640 | 4,096 | 255 | 3 s | | 8,192 | 0.5 s | 1,024 |

- **Kinds 134 and 135** slow down: a sprite loses a quarter of its speed every second,
  while the way it has flown is counted at the full speed. Kind 135 sends its sprites
  straight up, and they drift 3,072 units a second once they have landed. Its sprites also
  touch a creature that they start inside of.
- **Kinds 31, 41 and 91** have three textures. A sprite is one of four at random: of the
  first texture, of the first with its frames run backwards, of the second, of the third.
  It starts up to 160 units off, and its size is multiplied by 0.2, 0.35 or 1 by its
  texture, in kind 41 by 0.6, 0.5 or 0.4. A sprite of the second texture of kinds 31 and 91
  keeps one frame, which the game takes from its place in the record.
- **The kinds drawn by their alpha** draw their sprites from the farthest from the camera
  to the nearest, the others in the order of their record.

A **cloud**, kinds 22 and 33 with textures 128 and 127, is made where it was launched and
goes to its target, 2,048 units a second in a frame that sends a sprite, until it is within
1,024 units and is put there. For 20 seconds it sends a sprite every 35 ms, to a place
picked at random within 3,072 units around it and up to 200 above it. The sprite appears
over 1.5 seconds: its half size grows from 96 to 1,024 and its opacity to 80 of 255. Over
the next 1.5 seconds it rises 1,024 units a second, shrinks back and fades out. It keeps
its frame, and the sprites are drawn by their alpha, the farthest first. Every frame, for as
long as a sprite of it is left, the cloud gives its spell to the creatures within 2,457.6
units of where it then is.

[Nothing in the game launches](effect-launching.md#the-kinds-that-nothing-launches) kinds
22 and 135.

### Where a beam or a stream is

Every frame, before a beam (`0051e480`), a stream or a cloud (`0051e740`) runs, the game sets
its two ends:

- **Its start** is the socket on the caster's hand that it was launched with. Without one it is
  three quarters up the caster's body and 128 units in front of it. A cloud keeps where it
  was made.
- **Its end** is halfway up the creature that the caster fights at that moment, and only if it
  fights none halfway up the one that the spell was cast at. So a stream is not held on one
  target: it swings to the next as soon as the caster turns to that one. Without either it
  goes in the direction that the caster faces, from halfway up its body: 4,096 units for a
  beam, 12,384 for a stream and 16,384 for a cloud.

### How an effect gives its spell

An effect that carries a spell applies it in one of two ways.

**Once, where it ends.** `0044f740` applies the spell of an effect as soon as the effect says
that it is over.

- **A missile** meets a creature as it flies (`0051e240`, Steam `00542210`). The game tests the
  way of a frame, made 256 units longer, against the posed model of every creature near it,
  widened by 256 units (`0050d4f0`, Steam `0052ff40`), and stops the missile 256 units short of
  where they touch. It passes its caster, the dead and [the
  bystanders](../formats/data-tables.md#the-flags-of-a-creature). A prop that has a radius
  stops it as well. A missile that the world stopped still has the target it was launched at.
- **Kinds 98 to 100, 111, 115 and 126** apply it at the place that is moved 256 units nearer
  the camera, the one where they leave their burst.
- **The rings**, 26 to 29, apply it after 250 ms, and **the models of kinds 60 to 65**
  after the first of their two seconds.
- **The kinds that are emitters and nothing else** apply it at once.

**As damage over time, for as long as it lasts.** `0041f1d0` (Steam `00421ed0`) adds the damage
to what the creature [has taken of that spell](spells.md#streams-beams-and-clouds). Such a
spell has no other result: nothing is applied when its effect ends.

| Kinds | Whom | When |
|---|---|---|
| 88, 89, 105 | The creature that cuts the beam | Every frame |
| 92, 93, 137 | The creature that cuts the bolt, or its target | Every frame, after 350 ms |
| The streams | The creature that a sprite lands on | Once for each sprite |
| 22, 33 | All within 2,457.6 | Every frame |
| 32, 42 | All within 1,024 | Every frame, after 250 ms |
| 34 | All within 1,536 | Every frame, after 250 ms |
| 117 | All within 3,072 | Every frame, after 1 s, and for the 400 ms after it stopped |
| 133 | All within 5,120 | Every frame, after 600 ms |

**Within reach** (`00527bb0`, Steam `00549f00`) is measured to the creature's body: the greater
of the level distance less its radius and the distance over or under it less half its radius.
The one that cast the spell is spared, and members are by members.

The Steam release does the same with the same numbers, in `00545900` (missiles), `0054b5d0`
(kind 117), `0054be30` and `0054ce00` (beams and lightning), `0054ca00`, `00549880` and
`00549550` (streams), `0054c8b0` (clouds), `0054aed0`, `0054b140` and `0054bb00`. It also spares
the creatures that are bound to a member from the spells of members.

### A guard

A creature guards (`004187f0`, Steam `004269e0`) while it does its action 5 with something to
guard with, a shield or a status, and faces where the thing comes from: within 160 of the
1,024 parts of a turn to either side for a missile, and within 280 for the sprite of a stream.
[The attack of a weapon](combat.md) has an arc of 128.

It sends the thing back (`00418690`) if it holds an item with [the flag for
it](../formats/item-table.md#flags), has status 29, or is of body type 63, 149 or 150. Statuses
27 and 28 only stop it.

- **What is sent back** counts from then on as cast by the one that guards, and has no target.
  It flies at a point up to 128 units off, on every axis, from the position of whoever sent
  it, or back the way it came if that one is gone.
- **A missile that is only stopped** has met the creature and applies its spell to it as if it
  had no guard. A sprite that is stopped lands and gives nothing.

### Models

Some kinds show one of the 30 models of the [effect
table](../formats/effect-table.md#the-models), at a scale of the kind:

| Kinds | Models | Scale | How long |
|---|---|---|---|
| 1 to 9 | 1 to 9 | 20 | 1 and 6 with the status, the others fade out over 2 s |
| 10 to 18 | 1 to 9 | 5 | 11 fades out over 2 s, the others with the status or the damage |
| 44 to 49 | 16 to 21 | 8 | 45 fades out over 2 s, the others with the status |
| 70 to 78 | 1 to 9 | 4 | 77 with the status, the others fade out over 2 s |
| 60 to 65 | 10 to 15 | 4 | 2 s, fading over the last 0.5 s |
| 106 | 0 | 10 | It flies |
| 37 to 40 | 25 to 28 | The body's | 39 fades out over 2 s, the others with the status |
| 30 | 22 | The radius of the creature's kind × 0.01953125 | With the damage: it plays animation 101 as it starts and 103 as it ends |

All but kind 106 are on a creature and go with it every frame (`005205e0`, `005209c0`). The
effect has the creature, and with it one of the
[sockets](../formats/attachment-table.md#sockets) of its body if [what launched
it](effect-launching.md#statuses-and-conditions) names one. The model is where the socket
is, or at the creature's position without one, and turned about the vertical as the creature
is. Where a socket is (`0051f1b0`):

- At the bone of the body that the attachment table names for it. A body without that bone
  gives the creature's position.
- Socket 10, where a helm goes, is 256 units above its bone. A body without that bone gives
  its bone `Bip01 Head`, and one without either the creature's position raised by the
  creature's height and 256.

**How long.** Every frame the game gives the effect ten seconds more while the creature is
there, is [not dead](creature-behaviour.md#the-modes-of-a-creature) (its condition, at
0x388 of the creature, is under 3), and has what the kind goes with. Once that fails the
effect has two seconds left at the most, and fades out evenly over them.

- A status is a bit of one word of the creature (at 0x350), bit 9 for status 9. Each of
  these kinds asks for the bit of the status that [launches
  it](effect-launching.md#statuses-and-conditions), kind 77 for either of statuses 3
  and 4, and kind 38 for status 29 alone. Status 28 launches kind 38 as well and does not
  give status 29, so under status 28 alone that model fades out from the start.
- Kinds 10, 12, 16, 18 and 30 go with a [condition](statuses.md#the-conditions): 2, 0, 1, 8 and 13.
  The creature keeps a number for each of sixteen types, four bytes each from 0x394, and the kind
  stays while the number of its type is above zero. For these five the number is the time that the
  damage has left, in milliseconds.
- The game looks for nothing for the other kinds, so they fade out from the start.

The routine that gives a creature damage of a type adds its amount to the type's number
(`0041dae0`, Steam `00429c70`). Types 0, 3 and 13 also hold the creature for that long
(`0041d8d0`): they put it in mode 12 with its timers at the amount. What ends a number:

- The frame counts the numbers of types 1, 2, 7 and 8 down by its time (`00496db0`).
- Those of types 0, 3 and 13 are set to 0 when the timer of the hold has run out, and that
  of type 12 too unless the creature is dead (`00497f80`, `0049a4a0`).
- A hit ends types 0 and 8, unless type 3, 12 or 13 holds the creature (`0041ba50`).
- A cure sets them to 0, a group of types at a time (`00419c70`).

So kinds 12 and 30 end with the hold, and kinds 10, 16 and 18 when their time is up. Not
every number is a time: that of type 6 is a level of 16 at the most, which takes a hit point
at intervals and drops by a roll (`00497090`), and those of types 9 and 10 are sets of bits
(`0041d990`). While the number of type 12 or 13 is above zero on a creature that lives, its
animation stands still (`0041d9e0`).

**The Steam release** runs these models otherwise (`005442c0`; it draws them the same,
`00544890`):

| Kind | Collector's Edition | Steam release |
|---|---|---|
| 1 | With status 1 | Fades out from the start |
| 11 | Fades out from the start | With the damage of type 3 |
| 13 | With status 10 | With the damage of type 6 |
| 14 | With status 5 | With the number that follows those of the sixteen types |
| 45 | Fades out from the start | With status 6, and 180 units above the creature's position as 44 and 46 to 49 are |
| 77 | With status 3 or 4 | With status 3 alone |

Its kind 6 is never more than half opaque: where the Collector's Edition draws it at an opacity
`o`, the Steam release draws it at `o` × 127 ÷ 255. Its kinds 44 to 49 pulse: their opacity is
that times a share that goes up to 79 of 255 and back down to 23 over two seconds, by 67.2 of 255
a second. What gives the Steam release's statuses and damage their kinds was not read, so which of
these a player sees is not known.

Kinds 44 and 46 to 49 take from the socket only where it is across the ground, and stand 180
units above the creature's position. Kinds 60 to 65 are at the creature's position, turned
as it is, and are drawn 320 units nearer the camera than they stand (`00520d70`,
`00520e70`).

**Kinds 37 to 40** are drawn by their socket, the shield's: at its place and with its own
axes (`0052db40`), not upright. Those axes have the scale of the body, and the scale of 7.5
that the kind is given is never used.

**Kind 30** stands where its socket is across the ground, 64 units under the creature's
position and turned as the creature is (`00520b30`, `00520d00`). Its scale is the radius of
the creature's kind, the one of its [record](../formats/data-tables.md#d6monsdat), times
0.01953125.
The model is animated as a prop that is switched on: the game starts animation 101 as it
makes the model and 103 once the creature is let go, and the model fades out over the two
seconds that follow.

**Kind 106** is a missile of 10,000 units a second, with model 0 pointing where it flies
(`00520330`, `00520500`). From the point 256 units behind it come its trail of smoke and the
particles of an emitter of kind 35 with texture 98. Where it is stopped it leaves a burst,
there and not nearer the camera, and an emitter of kind 32 with texture 98. Nothing was found
that launches it.

A model is drawn as [any other](model-drawing.md) but for this:

- Outdoors the sun gives it no light, only the special lights and those of the level or the
  props do.
- It casts no shadow.
- It is left out where it has faded out. A fading model is blended by the opacity it has
  left, as [any object that fades](model-drawing.md#the-second-pass) is.

Models 1 to 21 and 23 to 28 are alpha-blended and unlit, 22 is alpha-tested and 0 is opaque.

### Rings that rise

**Kinds 50 to 55** are [flat quads](#billboards) of half size 768 with texture 1, 2, 16, 17,
18 or 19, drawn by their alpha and not moved nearer the camera (`00521470`, `00521800`).
They are on a creature: where its socket is across the ground, from 128 units above its
position.

- A ring appears every second and rises 256 units a second. Three are drawn, so a ring is
  gone after three seconds.
- With `t` its age in seconds, a ring is transparent by 255 − 1,020 × `t` of 255 in its
  first quarter of a second, by 106.25 × `t` − 21.25 for the rest of its first second, and
  by 85 × `t` from then on.
- All turn together about the vertical, by 64 of the 1,024 parts of a turn a second.
- The texture goes one frame further every 62.5 ms, and each ring shows the frame after the
  one of the ring under it.

They stay and fade out as [the models of a status](#models) do: kind 50 with status 9, the
others for as long as the creature is there with a state under 3. Over the two seconds that
it has left then, every ring gets more transparent, evenly, until none is seen.

### Bubbles

**Kind 43** is 32 bubbles that rise through water (`0051ecd0`, `0051ede0`, `0051f030`):
billboards with frame 0 of texture 136, drawn by their alpha at an opacity of 80 of 255. The
game holds 32 such effects.

- **Where they start.** 128 units under the effect's place. For an effect that a creature
  made that place is socket 10 of a member of the party, and for any other creature its
  position raised by its height.
- **How many.** Three at once, then 32 a second, until 32 were sent.
- **A bubble** (`0051eaa0`) starts up to 64 units off on every axis, with a half size
  between 14 and 33: 24 and a fifth of a number from −50 to 49, cut to a whole number. It
  is given the water over it: in a level the game looks for the surface of the liquid up to
  16,384 units above, and over the overworld it takes the height of the terrain's water
  (`00533d50`). No bubble is made with a unit of water over it or less.
- **It rises** 1,024 units a second until it has risen that far, and is gone. The game also
  moves it sideways, by a number worked out in whole milliseconds that comes to nothing at
  more than some eleven frames a second.

The effect is over with its last bubble.

### Emitters that go for a creature

Three kinds are an emitter that flies at a creature and turns to it on the way.

| Kind | Emitters | Units a second | Flies for | Gives its spell within |
|---|---|---|---|---|
| 32 | 82 with 13, 14, 15, at 2 | 2,048 | 10 s | 1,024 |
| 42 | 82 with 20, 21, 22, at 2 | 2,048 | 10 s | 1,024 |
| 34 | 86 with 124, 109; 25 with 124, 109, at 5 | 1,024, and 1,536 in the Steam release | 30 s | 1,536 |

**It turns** (`0051df20`) to a point three quarters of the way up its target, each frame,
for as long as the cosine of the angle it has to turn by is 0.83 or more. Once the target is
farther round than that, it flies straight on for good.

**It flies** (`0051e240`) until the world stops it or it [meets a
creature](#how-an-effect-gives-its-spell), as a missile does, and [a guard](#a-guard) can send
it back. The creature it meets is its target from then on, unless that one is farther off than
the radius of its kind and 1,536 units, 2,048 for kind 34. What the world stopped has no target
any more.

**Kinds 32 and 42** (`00520f50`) move their emitter with them and do not aim it: the
particles of kind 82 circle it. One that is stopped stays where it is, for what is left of
its ten seconds and two seconds at the least. One that flew for all ten has two more. They
play a sound that loops (`0051deb0`).

**Kind 34** (`005211c0`) aims its two emitters where it flies. Every frame it is also moved
toward the height 128 units under the ground, by as many units a second as it is from there
and upward by 512 a second at the most. The ground is where the game would set an object
down (`00445d80`). Nothing ends its flight: stopped, it presses on. After its thirty
seconds it stays for two more.

From 250 ms on each of the three gives its spell every frame to the creatures within reach
of it (`00527bb0`).

### Emitters on a creature

**Kind 133** (`005231d0`) is one emitter of kind 54 with texture 108, at the creature that
made it: at its position, raised by 0.9 of its height. For 3.5 seconds it is aimed level and
turned one and a half times a second, from an angle picked at random, as [an orb's
are](#what-each-kind-shows). From 600 ms on it gives its spell to the creatures within 5,120
units.

**Kinds 107, 108 and 112** (`00523640`) are two emitters, of kinds 11 and 47 with texture
102, 130 or 113, at the place where a creature was hurt. They stay as far from the
creature's position as they were made, for as long as it lives, and the effect is over when
both are gone. The first sprays back against the launch direction. With `d` that direction
reversed and `r(n)` a random whole number under `n`, the game writes into the definition of
kind 11 itself, before it makes the emitter:

- the direction `(d.x + r(200) / 100 − 1, d.y / 10 + r(25) / 100 − 0.125, d.z + r(200) / 100 − 1)`,
  made of unit length,
- a speed of 768 + `r(768)`,
- and 0.2 + `r(30)` / 100 seconds of emitting.

So the next emitter of kind 11 that anything makes has those numbers too. Kind 133 writes
the direction it starts with into the definition of kind 54 the same way.

## Every kind of effect

The kinds are numbered up to 137. This is what each is. The code here runs them all.

| Kinds | What it is | Here |
|---|---|---|
| 102, 111, 115, 116, 117, 121, 126, 127 | [The lit kinds](effect-lights.md#the-kinds-that-are-lit) | Run |
| 23, 36, 97 to 101, 128 to 131 | [Missiles](#missiles) | Run |
| 21, 68, 95, 96, 109, 110, 113, 114, 118, 122, 123, 125, 132 | [Emitters](#emitters-and-nothing-else) | Run |
| 103, 120 | [A burst and a wide sprite](#a-second-burst-and-a-wide-sprite) | Run |
| 26 to 29 | [Rings](#rings) | Run |
| 88, 89, 104, 105 | [Beams](#beams) | Run |
| 92, 93, 137 | [Lightning](#lightning) | Run |
| 22, 24, 25, 31, 33, 35, 41, 67, 69, 90, 91, 94, 124, 134 to 136 | [Streams and clouds](#streams-and-clouds) | Run |
| 106 | [A model that flies](#models) | Run |
| 1 to 18, 44 to 49, 60 to 65, 70 to 78 | [A model on a creature](#models), for as long as a status lasts or for two seconds | Run |
| 37 to 40 | [A model at a creature's shield](#models) | Run |
| 30 | [A model about a creature's feet](#models), as wide as the creature | Run |
| 50 to 55 | [Three flat quads that rise over a creature](#rings-that-rise) | Run |
| 43 | [Thirty-two bubbles that rise through water](#bubbles) | Run |
| 32, 42 | [One emitter that goes for a creature](#emitters-that-go-for-a-creature) and stays where it is stopped | Run |
| 34 | [Two emitters that go for a creature](#emitters-that-go-for-a-creature) under the ground | Run |
| 107, 108, 112 | [Two emitters that stay with a creature that was hurt](#emitters-on-a-creature) | Run |
| 133 | [An emitter that turns at the creature that made it](#emitters-on-a-creature) | Run |
| 19, 20, 56 to 59, 66, 79 to 87, 119 | No such kind | |

## Emitters and particles

An emitter is made of a [kind](../formats/effect-table.md#the-kinds-of-emitter), at a place,
with a scale and up to three textures that take the place of its kind's. The scale
multiplies the kind's size, speed, their ranges, the distance from the emitter and the
gravity. The game holds 128 emitters and 4,096 particles.

**Its direction.** Every routine that makes an emitter gives it a direction, and the game
takes that only for a kind with flag 0x200 (`00485390`). Any other emitter has the direction
of its kind, made of unit length, until something aims it.

**Emitting.** An emitter emits for the seconds of its kind, or until it is stopped. It
counts the time since its last particle, from a random part of an interval, and emits a
particle for each interval gone by while it has fewer than its kind allows. A particle that
was due earlier in the frame starts that much older and further along its path. An emitter
is gone when it emits no more and its last particle has ended.

**A new particle** takes a speed and a size at random within the range around the
emitter's, a texture at random among the emitter's, and a random frame of it. Its direction
is any, or with flag 0x4 within the cone around the emitter's direction: a random direction
across it, of a random length up to the width of the cone in hundredths, is added to it. It
starts at the emitter, or a random distance from it up to the kind's, in any direction.

**Its life** has three phases, each of the kind's length: it fades in, stays and fades out.
A phase of no length is passed over. Its opacity goes from nothing to full over the first
and back over the third, times 0.2, 0.35 or 0.5 with the flags that say so. Flag 0x80000
gives each phase its own texture. Flag 0x2000000 sets the size to the emitter's times the
share of full opacity, plus the range of the size. Flags 0x8000 and 0x10000 multiply the
size and the speed by a number between a half and one with every frame that the particle is
not at full opacity.

**It moves** along its direction at its speed. In each frame its height falls by the square
of its age times the gravity, the length of the frame and 100, so the gravity is not an
acceleration: what a particle falls depends on how many frames there are in a second. With
flag 0x20000 it is put at once where it would be after fading in, and is then at full
opacity.

**Circling.** A particle of a kind with flag 0x40 or 0x80 does not fly. It circles its
emitter (`00485130`): it starts at a random angle `a` and goes round by its speed, 1,024 to a
turn, so that 512 is half a turn a second. The game has 3.14 for pi there. How far out it is
is drawn at random up to the kind's number at 0x18 either way of the emitter, and the first
number of the emitter's direction is added. As the direction is of unit length that is one
unit at the most: the hundreds that these kinds have there do not count. The gravity takes
the particle farther out as it takes a flying one down, by the square of its age times the
gravity, the length of the frame and 100 in each frame.

- With flag 0x40 it is on a ring. With `c` the cosine of a random share of 1.57, it is its
  distance times `c` out, one unit at the least, and the distance times `1 − c` above or
  below the emitter.
- With flag 0x80 it is on a sphere, and `h` is a random share from −1 to 1 of the way up or
  down. It is at its distance from the emitter along the unit vector of
  `(sin a, ±0.25 sin(1.57 |h|), cos a)`: 14 degrees above or below at the most.
- With flag 0x100 as well, `h` goes from 0 to 1, `4 h` is added to the height of that vector
  and `1,024 h` to the distance: a funnel that widens as it rises.

**Rings.** A particle of a kind with flag 0x200 is drawn as a ring of sprites around its
direction of flight (`00489cd0`): as many as the kind's number at 0x18, evenly round. The
radius of the ring is the kind's number at 0x1C, at the emitter's scale, times the age of
the particle, one unit at the least. The ring turns by 200 units a second for each unit of
the kind's range of speed, one particle's one way and the next one's the other. The sprites
take the emitter's textures in turn, each the frame after the one before, and do not fade
out far away. Such a particle leaves at its kind's speed exactly and starts at the emitter.
With `d` the direction of the particle, the ring is in the plane of `(d.z, 0, −d.x)`, which
is not made of unit length, and of the unit vector across that and `d`: a circle about a
level direction, which narrows to a line about a vertical one.

**Lit.** A particle of a kind with flag 0x200000 has a colour that its texture is multiplied
by. Where there is terrain that is [the light of the day](terrain-drawing.md#the-light-of-the-day).
Elsewhere the game takes the lights around the emitter as it does [for an
object](model-drawing.md#the-lights-of-an-object) of a radius of one unit (`0048a9c0`), and
keeps two (`004129c0`): the two that are the most intense at the emitter, or a special light
and the most intense of the others. A particle is then, channel by channel, as bright as the
brightest of the two is where the particle is, its colour times `(range − distance) / range`,
and no darker than 64 of 255 (`00412be0`).

**What stops it.** A particle with flag 0x8 or 0x10 asks the world whether anything is in
its way from where it was to where it is now, as [a flying effect
does](effect-lights.md#how-the-lit-kinds-behave). With flag 0x8 it bounces: it leaves the
surface the way a mirror would send it, at 0.8 of its speed, and its age starts again. With
flag 0x10 it ends there.

**The next kind.** Where a particle ends, an emitter of the kind that follows its own is
made, if there is one. One that ended at a surface gives it the surface normal for [its
direction](#emitters-and-particles), which only a kind drawn as rings takes.

**Frames.** The texture of a particle goes one frame further 16 times a second, unless flag
0x400 keeps it still.

**Drawing.** The particles of an emitter are billboards of their size, blended as their
kind says, drawn from the latest to the earliest, or with flag 0x8000000 from the farthest
from the camera to the nearest (`00489be0`). A particle is at full opacity up to 0.8 of the
farthest depth, 39,322 units, and fades out from there to the farthest.

**The emitter of a prop.** A torch, a brazier or a fire is a prop that carries an emitter
of one of these kinds, as its record says. That emitter lasts: its time does not run down,
its particles leave no next kind, and the game runs it for 3 seconds as it makes the prop
and from then on only in the frames that draw the prop. Which emitter a kind of prop has and
where is on the page of the [prop lights](../formats/prop-lights.md#the-emitter-of-a-kind).

## What the code here does

`odl::effects::Emitters` holds the emitters and their particles, and
`odl::effects::EffectSystem` the effects with what they show: it launches an effect of an
`EffectKind`, which is the game's number, runs it with the emitters that follow it, makes
those of its end, and gives the billboards of a frame in the order to draw them, its bolts of
lightning and its models. It launches the 120 kinds of [the table
above](#every-kind-of-effect) and refuses the other numbers. The beam that lasts has no end of
its own and ends when it is told to, at once.
A stream or a cloud it ends itself, with the last of its sprites. A `Billboard` with two axes
is a flat quad or a quad of a beam. An `EffectModel` has the number of a model with where it
is, how it is turned, its scale and its opacity, and `odl::render::ModelRenderer` draws it as
an instance.

An effect is launched with a `Bound`: the creature that made it, the one it is on or goes
for, and the socket. A creature goes by the number that the game gives it. Every frame the
effects ask a `Surroundings` for what they need of the world: the `Body` of a creature,
which is its position, its heading, its height, the radius of its kind and whether it is
alive, the transform of a socket of that body, the surface of the water over a place and the
ground under one, the creature that something flying meets, how it guards, and whom a
creature fights. `odl::simulation::Simulation::surroundings` answers for the creatures, and
`odl::scene::LevelScene` and `OverworldScene` add the rest, once the creatures have moved and
have their poses for the frame. `scene::socket_transform` is where
a socket of a posed body is, which [the emitters of a
creature](carried-emitters.md#the-emitters-of-a-creature) want as well. An `EffectModel` at a
socket has the socket's transform, and that of kind 30 says since when it is switched on or
off, which `odl::scene::Effects` plays with the model's animations as it does a prop's.

A kind that the game holds on a creature, the model or the rings of a status, stays until
`EffectSystem::end` is called for it or its creature is dead or gone, and fades out over its
two seconds then. `odl::scene::EffectsOfStatuses` launches and ends those of a list of
`odl::simulation::StatusVisual`.

**What carries a spell flies in the simulation.** `odl::simulation::SpellFlights` launches the
effect of a spell, moves it with each step of the simulation, and says where its spell arrives
and whom it touches with what share of the damage. It draws nothing: an `effects::ActiveEffects`
moves its missiles, beams and emitters and an `effects::Flow` its sprites, the same two that
move a drawn effect. The simulation asks for the drawn effect of each launch among its
`effect_launches`, with the number of the flight in `Bound::flight`. Such an effect is not moved
by itself. It goes where its flight is and shows the sprites of that flight, so both end at the
same place.

`odl::render::BillboardRenderer` draws billboards. It draws a `Lightning` from the two ends
and the two tangents of its curve: the vertex shader places the strip, and the pixel shader
adds the core and the glow in one draw. [The viewer](../viewer.md#effects) launches any of
those kinds from its camera, and those of a creature on the creature that it looks at. An
emitter made with `EmitterSetup::lasting` is a prop's,
`odl::level::carried_emitter` says which one a prop has and where, and `odl::scene::Effects`
makes those of the props of a level and of the overworld. `odl::effects::ParticleLighting` is
what lights the particles of a lit kind, which `odl::scene` gives by the lights of a level or
the hour over the overworld. The viewer's `--emit` makes an emitter of any kind in front of
the camera.

This is what differs from the game:

- **A fixed step for the particles.** The game runs its particles once for every frame it
  draws, and what flags 0x8000 and 0x10000 and the gravity do depends on how many frames
  that is. Here the emitters take 60 steps a second whatever the frame rate, which shows
  what the game shows at 60 frames a second. Between two steps a particle is drawn where
  its speed takes it, so that it moves with every frame drawn.
- **Every light that reaches the emitter lights its particles**, not two of them, so that
  nothing changes at once where another light becomes the brighter. A particle is still as
  bright as the brightest of them.
- **Effects, sprites and trails move with the frame**, in slices of a sixtieth of a second
  at the most, so that a long frame leaves its puffs and its particles all along the path.
- **No limits.** There are as many emitters, particles and puffs as are made, where the
  game holds 128, 4,096 and 47 for an effect, and as many streams, where it holds 32 of 128
  sprites, which no kind fills.
- **A creature is a cylinder** to a missile and a beam, as wide as it is to one that walks into
  it, where the game tests the triangles of the posed model.
- **A sprite's damage does not depend on the frame rate.** The game multiplies the damage
  of a spell that is counted by the second by the length of the frame in which the sprite
  lands. Here that is a sixtieth of a second.
- **A stream sways and a cloud travels by the clock.** The game moves both only in a frame
  that sends a sprite, so how fast depends on how many frames it draws. Here they move all
  the time, by what that comes to at 60 frames a second: 1,024 units a second for the kind
  that sends a sprite every 15 ms, and that times a sixtieth of a second over its interval
  for a kind that sends them farther apart.
- **A sprite that keeps one frame** has it picked at random, where the game takes it from
  the sprite's place in its record.
- **Textures at their full size.** The two that the game makes at a quarter of their size
  are not made smaller.
- **Drawn last.** The billboards are drawn after everything else of the frame, water
  included, after the models of the effects and after the lightning, which the game draws
  among them, effect by effect in the order they were launched: the glow, the sprite, then
  the puffs of the trail. The sprites of the streams and the clouds come next and the
  particles of all the emitters last, which is the game's order of the three.
- **Which direction a surface faces** is worked out from where it stops two more lines
  beside the particle's path, since what stops a flying effect here only says where.
- **A blend mode is a blend state**, and the added mode is an addition outright. The alpha
  test is done in the pixel shader, and the texture coordinates are scaled there to end on
  the last texel.
- **A model that flies straight up or down** points that way, where the game turns it over.
- **Its own random numbers**, one sequence that starts the same in every run.
- **A ring widens by its age**, not by steps of a frame: its half size is what the game's
  steps add up to at any frame rate, 512 + 10,922.7 × (1 − e^(−3 × seconds)).
- **The beam of a set reach is cut into quads as the other beams are**, where the game
  draws it as one. It is of one colour, so that shows the same.
- **A quad that does not face the view plane is clipped by the view's frustum**, and so is
  lightning, where the game clips the quad at 256 and at 49,152 units ahead as well.
- **The lights of a lit emitter** are picked as an object's are and the first two kept. That
  is the game's pick unless two special lights reach one emitter, of which the game leaves
  out the dimmer and this ranks it with the others.
- **The emitters of props all run**, in view or not, where the game runs one only in a
  frame that draws its prop. The particles of an emitter are left out of the frame when the
  box around their sprites lies outside the view frustum.
- **The emitters of props are run ahead in steps.** Where the game runs the emitter of a new
  prop once, for a frame of 3 seconds, `odl::scene` has it take the 180 steps of that time,
  those of the two kinds that the game leaves out too.
- **What launched an effect says when its status is over.** The game looks at the statuses
  of the creature every frame. Here a kind that goes with one is held until it is ended, and an
  effect launched on no creature stays where it is put. A creature that is alive stands for one
  whose state is under 3.
- **A missile that meets nothing** is dropped after 30 seconds.
- **An emitter departs from its kind.** The game writes a direction, a speed and a time
  into the definitions of kinds 11 and 54, which every later emitter of those kinds then
  has. Here `EmitterSetup` gives them to the one emitter, and the kinds stay as imported.
- **A bubble rises straight**, as the game's does at more than some eleven frames a second.
  In a level the water over it is looked for 64 units at a time and then to within a unit,
  where the game traces up to the surface of the liquid.

What is not done:

- Flag 0x100000 changes nothing: the renderer draws without multisample antialiasing.
- The game's own scenes launch what a spell and a magic weapon, a status and a condition, a hit, a
  door that hurts somebody and a member under water show. The viewer launches any kind.
- Kinds 32 and 42 play no sound.
- A spell applies where its missile stopped, also for the kinds that the game first moves 256
  units nearer the camera.
- Over the overworld a socket is found only on a creature that is animated, within the
  distance its poses are worked out. Farther off the effect is at the creature's position.
- A model of an effect does not fade with its distance, and over the overworld the lights
  that props carry do not reach it. Of those that are drawn only model 0 is lit.
- Kind 21 is put where it is launched. The game first places it as it does a beam.
- The emitter that one kind of prop gets one time in two.
- What the Steam release does otherwise to [the models of the statuses](#models): the engine has
  the Collector's Edition's for both releases. Kind 34 flies at the Steam release's speed only
  where it carries a spell.

## Open points

- Where the game draws the puffs of its trails and its water among its effects, its
  streams and its emitters.
- Whether the added blend mode is an addition on every target the game draws to.
- How the two tests of the world treat a particle that starts inside a solid or under the
  ground.
- The angle a swirl starts at. Here it starts at 0.
- What flags 0x2 and 0x40000 are for.
- Which of the game's two tables of 1,024 numbers is the sine and which the cosine where the
  sprites of a ring are placed. A quarter turn puts the 16 sprites of the one such kind
  where others of them were.
- How fast the original ran on the machines of its day, which is what its particles were
  tuned at.
- What a kind of effect is for that [nothing
  launches](effect-launching.md#the-kinds-that-nothing-launches), kinds 39 and 51 to 55
  among them.
- Of the Steam release, how the missiles, the streams, the clouds, the beams and the lightning
  are drawn was not compared, nor what gives a status or a type of damage its kind. One
  difference was seen in them: a routine of its flights (`005420f0`) asks, for the kinds with
  bit 1 in a table by kind (`006e1cb0`), whether the place is in water or lava (`0041c980`).
  Nothing in the Collector's Edition's effects asks what a point is in (`00405470`). Those of
  the effects on a creature were: the models (`005442c0`, `00544890`, `00543ca0`, `00543b70`),
  the sockets (`00542880`, `005427b0`, `0055f890`), kind 30 (`00544a10`, `00544bf0`), kinds 60
  to 65 (`00544c50`, `00544d50`), the rings that rise (`00544e30`, `005451e0`), the bubbles
  (`0054ab50`, `005424a0`, `0054ac70`, `005426f0`), the emitters that go for a creature
  (`00541eb0`, `00542210`, `0052ff40`, `0054aed0`, `0054b140`), kind 133 (`0054bb00`) and the
  blood (`005467f0`). They do the same with the same numbers, but for [the models of the
  statuses](#models) and the speed of kind 34. Its routines of the other rings (`00545330`,
  `00545510`) take a kind 20 that the Collector's Edition has not, and widen kind 28 at 16,384
  units a second against 32,768; they were read once and not set against the engine's rings.
