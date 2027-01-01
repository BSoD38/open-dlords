# Emitters and particles

Part of [effects](README.md), which lists the other pages on the subject.

An emitter is made of a [kind](../../formats/tables/effect-table.md#the-kinds-of-emitter), at a place,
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
by. Where there is terrain that is [the light of the day](../terrain-drawing.md#the-light-of-the-day).
Elsewhere the game takes the lights around the emitter as it does [for an
object](../model-drawing.md#the-lights-of-an-object) of a radius of one unit (`0048a9c0`), and
keeps two (`004129c0`): the two that are the most intense at the emitter, or a special light
and the most intense of the others. A particle is then, channel by channel, as bright as the
brightest of the two is where the particle is, its colour times `(range − distance) / range`,
and no darker than 64 of 255 (`00412be0`).

**What stops it.** A particle with flag 0x8 or 0x10 asks the world whether anything is in
its way from where it was to where it is now, as [a flying effect
does](lights.md#how-the-lit-kinds-behave). With flag 0x8 it bounces: it leaves the
surface the way a mirror would send it, at 0.8 of its speed, and its age starts again. With
flag 0x10 it ends there.

**The next kind.** Where a particle ends, an emitter of the kind that follows its own is
made, if there is one. One that ended at a surface gives it the surface normal for [its
direction](particles.md), which only a kind drawn as rings takes.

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
where is on the page of the [prop lights](../../formats/tables/prop-lights.md#the-emitter-of-a-kind).
