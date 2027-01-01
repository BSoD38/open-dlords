# Emitters and particles

Part of [effects](README.md), which lists the other pages on the subject.

An emitter is made from a [kind](../../formats/tables/effect-table.md#the-kinds-of-emitter), at a place, with a scale
and up to three textures that replace those of its kind. The scale multiplies the kind's size, speed, their ranges, the
distance from the emitter and the gravity. The game has room for 128 such emitters and 4,096 particles at a time.
[Lasting emitters](carried-emitters.md#lasting-emitters) are counted apart.

**Its direction.** Every routine that makes an emitter gives it a direction, but the game uses that direction only for a
kind with flag 0x200 (`00485390`). Any other emitter has the direction of its kind, made of unit length, until something
aims it.

**Emitting.** An emitter emits for the seconds of its kind, or until it is stopped. It counts the time since its last
particle, starting from a random part of an interval. It emits a particle for each interval gone by, while it has fewer
particles than its kind allows. A particle that was due earlier in the frame starts that much older and farther along
its path. An emitter is gone when it emits no more and its last particle has ended.

**A new particle** takes:

- a speed and a size at random within the range around the emitter's,
- a texture at random among the emitter's, and a random frame of it,
- a direction. It is any direction, or with flag 0x4 one within the cone around the emitter's direction: a random
  direction across it, of a random length up to the width of the cone in hundredths, is added to it.

The particle starts at the emitter, or at a random distance from it up to the kind's, in any direction.

**Its life** has three phases, each of a length that the kind gives: it fades in, stays and fades out. A phase of no
length is passed over. Its opacity goes from nothing to full over the first phase and back over the third, times 0.2,
0.35 or 0.5 with the flags that say so.

- Flag 0x80000 gives each phase its own texture.
- Flag 0x2000000 sets the size to the emitter's size times the share of full opacity, plus the range of the size.
- Flags 0x8000 and 0x10000 multiply the size and the speed by a number between a half and one with every frame that the
  particle is not at full opacity.

**It moves** along its direction at its speed. In each frame its height falls by the square of its age times the
gravity, the length of the frame and 100. So the gravity is not an acceleration: how far a particle falls depends on how
many frames there are in a second. With flag 0x20000 the particle is put at once where it would be after fading in, and
is then at full opacity.

**Circling.** A particle of a kind with flag 0x40 or 0x80 does not fly. It circles its emitter (`00485130`): it starts
at a random angle `a` and goes round by its speed, 1,024 to a turn, so that 512 is half a turn a second. The game has
3.14 for pi there.

How far out the particle is, is picked at random up to the kind's number at 0x18 either way of the emitter, and the
first number of the emitter's direction is added. As the direction is of unit length, that adds one unit at the most:
the hundreds that these kinds have there do not count. The gravity takes the particle farther out, as it takes a flying
particle down: in each frame by the square of its age times the gravity, the length of the frame and 100.

- With flag 0x40 the particle is on a ring. With `c` the cosine of a random share of 1.57, it is its distance times `c`
  out, one unit at the least, and the distance times `1 − c` above or below the emitter.
- With flag 0x80 it is on a sphere, and `h` is a random share from −1 to 1 of the way up or down. The particle is at its
  distance from the emitter along the unit vector of `(sin a, ±0.25 sin(1.57 |h|), cos a)`: 14 degrees above or below at
  the most.
- With flag 0x100 as well, `h` goes from 0 to 1, `4 h` is added to the height of that vector and `1,024 h` to the
  distance: a funnel that widens as it rises.

**Rings.** A particle of a kind with flag 0x200 is drawn as a ring of sprites around its direction of flight
(`00489cd0`):

- The ring has as many sprites as the kind's number at 0x18, spread evenly round.
- Its radius is the kind's number at 0x1C, at the emitter's scale, times the age of the particle, one unit at the least.
- It turns by 200 units a second for each unit of the kind's range of speed. The ring of one particle turns one way and
  that of the next particle the other way.
- The sprites take the emitter's textures in turn, each the frame after the one before, and do not fade out far away.

Such a particle leaves at its kind's speed exactly and starts at the emitter. With `d` the direction of the particle,
the ring is in the plane of `(d.z, 0, −d.x)`, which is not made of unit length, and of the unit vector across that and
`d`. That is a circle about a level direction, which narrows to a line about a vertical one.

**Lit.** A particle of a kind with flag 0x200000 has a colour that its texture is multiplied by. Where there is terrain,
that colour is [the light of the day](../terrain-drawing.md#the-light-of-the-day).

Elsewhere the game takes the lights around the emitter as it does [for an
object](../model-drawing.md#the-lights-of-an-object) with a radius of one unit (`0048a9c0`). It keeps two of them
(`004129c0`): the two that are the most intense at the emitter, or a special light and the most intense of the others. A
particle is then, channel by channel, as bright as the brighter of the two is where the particle is, its colour times
`(range − distance) / range`, and no darker than 64 of 255 (`00412be0`).

**What stops it.** A particle with flag 0x8 or 0x10 asks the world whether anything is in its way from where it was to
where it is now, as [a flying effect does](lights.md#how-the-lit-kinds-behave). With flag 0x8 it bounces: it leaves the
surface the way a mirror would send it, at 0.8 of its speed, and its age starts again. With flag 0x10 it ends there.

**The next kind.** Where a particle ends, the game makes an emitter of the kind that follows the emitter's own, if there
is one. If the particle ended at a surface, the new emitter gets the surface normal for [its direction](particles.md),
which only a kind drawn as rings uses.

**Frames.** The texture of a particle goes one frame further 16 times a second, unless flag
0x400 keeps it still.

**Drawing.** The particles of an emitter are billboards of their size, blended as their kind says. They are drawn from
the latest to the earliest, or with flag 0x8000000 from the farthest from the camera to the nearest (`00489be0`). A
particle is at full opacity up to 0.8 of the farthest depth, 39,322 units, and fades out from there to the farthest.

**The emitter of a prop.** A torch, a brazier or a fire is a prop that carries an emitter of one of these kinds, as its
record says. That emitter lasts: its time does not run down, and its particles leave no next kind. The game runs it for
3 seconds as it makes the prop, and from then on only in the frames that draw the prop. The page of the [prop
lights](../../formats/tables/prop-lights.md#particle-emitters-of-props) says which emitter a kind of prop has and where.
