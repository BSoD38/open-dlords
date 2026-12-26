# How the game draws its effects

An effect is what a spell or an attack shows. [Eight kinds light what is around
them](effect-lights.md), and that page has how long and where they live. This page is about
what is seen of them: a sprite that faces the camera, a glow behind it, a trail of puffs,
and the particles of the emitters that follow an effect or are left where it ends.

It was read from the Collector's Edition (1.5C). Of the Steam release only the lists were
read that the [effect table](../formats/effect-table.md) is imported from.

| | 1.5C |
|---|---|
| Draws a billboard | `0051e020` |
| Sets the render states of the effects | `0040ee40` |
| Sets a blend mode | `0040eb90` |
| Draws a burst | `00523580` |
| Draws a missile | `00522600` |
| Draws an orb | `00523100` |
| Draws a glow | `0051f310` |
| Gives a kind of effect its trail | `0051fab0` |
| Leaves, runs and draws the puffs of a trail | `0051f760`, `0051f3c0`, `0051f500` |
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

## What each kind shows

The numbers are those of [effect textures](../formats/effect-table.md#the-textures) and of
[kinds of emitter](../formats/effect-table.md#the-kinds-of-emitter).

| Kind | Glow | Sprite | Trail | Emitters with it | Emitters where it ends |
|---|---|---|---|---|---|
| Burst | | 99, half size 1,536, by alpha | | | |
| Fire missile | 110, half size 336 | 110 | Of smoke | 41 with texture 108; 42 with 110 | 43 with 108; 45 with 110 |
| Bolt | 118, half size 440, opacity 180 of 255 | 115 | | 51 with 115, 116, 117; 42 with 115, at 0.85 | 52 and 53 with 115, 115, 116 |
| Shadow missile | 126, half size 440, opacity 180 of 255 | 126 | Of shadow | 51 with 126; 42 with 128, at 0.85 | 52 with 126; 53 with 128 |
| Orb | 118, half width 440 and half height 220 | 108, half width 256 and half height 64 | | Two of 54 with 108, 119, 120 | 53 with 115, 115, 121, at 0.65 |
| Swirl | | | | 36 and 37 with 95 | 62 with 95, at 2; 63 with 95, at 3 |
| Flare, shadow flare | | | | | |

A flare is a light and nothing else.

**A sprite** is added to what is behind it, with a half size of 256 unless the table says
otherwise. Its texture goes one frame further every 33 ms. The burst's goes one frame every
62 ms and the burst ends with the last, which is where
[its life](effect-lights.md#how-the-lit-kinds-live) comes from.

**A glow** is drawn before the sprite, by its alpha, with a frame of its texture that is
picked at random every time it is drawn. It flickers.

**A missile** is drawn while it flies. Its two emitters are at the missile, aimed back along
its path. When something stops it they emit no more, and the two of its end are made where
[what it leaves](effect-lights.md#how-the-lit-kinds-live) is put, 256 units nearer the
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

| | Smoke | Shadow |
|---|---|---|
| Texture | 110 | 128 |
| Blend | By alpha | Multiplied |
| A puff every | 20 ms | 10 ms |
| A puff lasts | 0.35 s | 0.5 s |
| Half size | 256 | 16 |
| Growth | 1 | 16 |
| It rises, in units a second | | Up to 32 |

A puff starts on a random frame of the texture and takes a random share of the rise, and of
the growth a random share between 0.5 and 0.975. Its opacity goes from full to nothing over
its life. Its half size goes from the trail's to that times its growth: a puff of smoke
shrinks a little and a puff of shadow grows to between 8 and 15.6 times its size. The game
holds 47 puffs for an effect. The trail goes with its missile: the puffs are not drawn once
the missile has ended.

Three more trails are set up for kinds of effect that this page does not cover.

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

**Rings.** A particle of a kind with flag 0x200 is drawn as a ring of sprites around the way
it flies (`00489cd0`): as many as the kind's number at 0x18, evenly round. The radius of
the ring is the kind's number at 0x1C, at the emitter's scale, times the age of the
particle, one unit at the least. The ring turns by 200 units a second for each unit of the
kind's range of speed, one particle's one way and the next one's the other. The sprites take
the emitter's textures in turn, each the frame after the one before, and do not fade out
far away. Such a particle leaves at its kind's speed exactly and starts at the emitter.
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
does](effect-lights.md#how-the-lit-kinds-live). With flag 0x8 it bounces: it leaves the
surface the way a mirror would send it, at 0.8 of its speed, and its age starts again. With
flag 0x10 it ends there.

**The next kind.** Where a particle ends, an emitter of the kind that follows its own is
made, if there is one. One that ended at a surface gives it the way the surface faces for
[its direction](#emitters-and-particles), which only a kind drawn as rings takes.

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
`odl::effects::EffectSystem` the effects with what they show: it launches an effect, runs it
with the emitters that follow it, makes those of its end, and gives the billboards of a
frame in the order to draw them. `odl::render::BillboardRenderer` draws billboards, and
[the viewer](../viewer.md#effects) shows the five effects that it can launch. An emitter made
with `EmitterSetup::lasting` is a prop's, `odl::level::carried_emitter` says which one a prop
has and where, and the viewer makes those of the props of a level and of the overworld.
`odl::effects::ParticleLighting` is what lights the particles of a lit kind, which the
viewer gives by the lights of its level or the hour over its overworld, and `--emit` makes an
emitter of any kind in front of the camera.

This is what differs from the game:

- **A fixed step for the particles.** The game runs its particles once for every frame it
  draws, and what flags 0x8000 and 0x10000 and the gravity do depends on how many frames
  that is. Here the emitters take 60 steps a second whatever the frame rate, which shows
  what the game shows at 60 frames a second. Between two steps a particle is drawn where
  its speed takes it, so that it moves with every frame drawn.
- **Effects, sprites and trails move with the frame**, in slices of a sixtieth of a second
  at the most, so that a long frame leaves its puffs and its particles all along the path.
- **No limits.** There are as many emitters, particles and puffs as are made, where the
  game holds 128, 4,096 and 47 for an effect.
- **Textures at their full size.** The two that the game makes at a quarter of their size
  are not made smaller.
- **Drawn last.** The billboards are drawn after everything else of the frame, water
  included, effect by effect in the order they were launched: the glow, the sprite, then
  the puffs of the trail. The particles of all the emitters come after. The game's order
  between its effects and its emitters was not read.
- **Which way a surface faces** is worked out from where it stops two more lines beside the
  particle's path, since what stops a flying effect here only says where.
- **A blend mode is a blend state**, and the added mode is an addition outright. The alpha
  test is done in the pixel shader, and the texture coordinates are scaled there to end on
  the last texel.
- **Its own random numbers**, one sequence that starts the same in every run.
- **The lights of a lit emitter** are picked as an object's are and the first two kept. That
  is the game's pick unless two special lights reach one emitter, of which the game leaves
  out the dimmer and this ranks it with the others.
- **The emitters of props all run**, in view or not, where the game runs one only in a
  frame that draws its prop.
- **A level's emitters are run ahead in steps.** Where the game runs the emitter of a new
  prop once, for a frame of 3 seconds, the viewer has the emitters of a level take the 180
  steps of that time, those of the two kinds that the game leaves out too. On the overworld
  it runs none ahead: a flame fills in once its block is loaded.

What is not done:

- Flag 0x100000 changes nothing: the renderer draws without multisample antialiasing.
- The other kinds of effect, which are most of them, and the three trails that go with
  some of them.
- The emitter that one kind of prop gets one time in two, and the emitters of anything
  but props, such as an item that lies in the world.
- An emitter is made with its prop and stays as it is: nothing here hides or shows a prop
  as an event of the game does, which stops and starts its emitter.

## Open points

- The order in which the game draws its effects, its emitters and its water.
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
- The Steam release's routines.
