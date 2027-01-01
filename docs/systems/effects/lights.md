# Lights of effects

Eight kinds of [effect](README.md) light up the walls, the ground and the models around them. This page describes their
light, where these effects are and how long they last. The game can show 32 effects at a time, and numbers their kinds
up to 137.

**Source:** the code of the Collector's Edition (1.5C). The routine that makes the lights is the same in Steam.

| | 1.5C | Steam |
|---|---|---|
| Runs the effects of a frame and makes their lights | `0044f740` | `00463610` |
| Makes an effect | `0044fc60`, `00524ad0` | |
| Moves one that flies | `0051e240` | |
| What stops it: the level's solids and the ground | `00416bb0` | |
| Runs a missile | `00521e30` | |
| Runs a flare | `00522a00` | |
| Runs a burst | `005234c0` | |
| Runs an orb | `00522c20` | |
| Runs a swirl | `00523c50` | |
| Adds a moving light to a level | `0044e500` | `00462340` |
| Registers a special light for the models | `0048acc0` | `004a2870` |
| Puts a light on the overworld's ground | `0052f350` | `005612a0` |

## The kinds that are lit

The names in this table are made up for this page, after what each kind does.

| Kind | | Its light | How it behaves | What it leaves |
|---|---|---|---|---|
| 102 | Burst | Warm | Stays, for as long as its texture has frames | |
| 111 | Fire missile | Warm | Flies 8,192 units a second until something stops it | A burst |
| 115 | Bolt | Warm | Flies 10,240 units a second until something stops it | A flare |
| 116 | Flare | Warm | Stays, for 1,350 ms | |
| 117 | Orb | Warm | Flies 2,536 units a second, for 5,000 ms at most | A flare |
| 121 | Swirl | Warm | Stays, for 3,000 ms | A flare |
| 126 | Shadow missile | Violet | Flies 10,240 units a second until something stops it | A shadow flare |
| 127 | Shadow flare | Violet | Stays, for 1,350 ms | |

Five more kinds of missile, 97 to 101, also leave a burst but have no light themselves. They are among [the kinds that
are not lit](kinds.md), which live as the lit ones do.

## The light

Every frame, after the game has run an effect of one of the eight kinds, it picks four whole numbers at random and makes
the effect's light from them:

| | Warm | Violet |
|---|---|---|
| Red | 255 | 128 to 255 |
| Green | 180 to 211 | 0 |
| Blue | 0 to 127 | 255 |

The radius is 160 to 191 level units and the widening 16 to 31, as [a moving light of a
level](../level-drawing.md#moving-lights) has them. A violet light uses one random number for its colour, a warm one
two. So the light flickers from frame to frame, in colour and in size.

Three kinds dim as they end. With `left` the milliseconds that a flare has left, and `done` the share of its life that a
burst has lived:

```
flare:  brightness = left / 1000        while left is 1,000 or less
burst:  brightness = 1 − 2 (done − ½)   once done is above ½
```

The brightness of anything else is 1. A light of brightness 0 or less is not made. Below 1 the brightness scales the
three colours, the radius and the widening alike, so a dying flare shrinks as it dims.

## What it lights

The light is at the effect's position. It reaches the world in three ways:

- **To the models.** The game registers a [special light](../model-drawing.md#the-lights-of-an-object) of the colour,
  each channel truncated to a whole number. Its range is 16 world units for each unit of the radius, which is the radius
  in level units. This light is always registered, in a level and over the overworld. The game keeps 64 special lights
  for a frame.
- **To the ground.** Where the terrain is loaded, the game makes a [light on the ground](../terrain-drawing.md#lights)
  of the same colour and radius. Nothing else is tested.
- **To the walls.** Where the terrain is not loaded, the game makes a moving light of the level that the position is in,
  with the radius, the widening and the colour as they are. Three things can keep it from the walls:
  - the level is not being drawn,
  - the position is behind the camera or outside the frame (`00438f00`),
  - as many effects as the game allows have had their light on the walls in this frame. It allows four at most and one
    at least: one more after a frame that took less than 34 ms, one fewer after any other.

A model takes the most intense special light at its centre as its main light, and ranks the other special lights with
the lights that are not special ([model-drawing.md](../model-drawing.md#the-lights-of-an-object)). So a chest beside a
flare has its highlight from the flare, not from the light that the player carries, for as long as the flare is the
brighter light there.

## How the lit kinds behave

An effect is made with a kind, a start and a target. A kind that flies starts at the start and flies along the line to
the target, at the speed that a table gives for its kind (`005d4ef0`). A kind that stays is put at the target.

**What flies.** Every frame the effect moves by its speed times the frame's seconds. Two things stop it:

- a step that crosses a solid of the level or the ground of the overworld,
- whatever one more routine finds within 256 units of the effect (`0050d4f0`), which includes creatures at the least.

A creature that [guards](kinds.md#guarding-against-missiles-and-streams) can send the effect back instead of stopping it (`004187f0`). One shield of
the game [sends missiles back](../../formats/tables/item-table.md#flags).

**A missile** (111, 115, 126) flies until it is stopped. It then leaves the kind named in the table above and ends with
the next frame. What it leaves is not put where the missile stopped but 256 units nearer the camera, along the line from
the camera to that place, and past the camera when the camera is nearer than 256 units.

**An orb** (117) flies for 5,000 ms or until it is stopped. When it is stopped, it stays there, lit, for 400 ms or for
what it had left of the 5,000, whichever is less. It leaves a flare in either case, moved nearer the camera as a
missile's is.

**A swirl** (121) stays for 3,000 ms and leaves a flare 2,048 units above itself.

**A flare** (116, 127) stays for 1,350 ms. It is at its brightest for the first 350 ms and fades for the rest.

**A burst** (102) shows the frames of its texture one after another, each for 62 ms, and ends with the last. Its texture
has 18 frames in both versions, which makes 1,116 ms. The burst is at its brightest for the first half and fades for the
second.

## What this engine does

`odl::effects` has the eight kinds as `LitKind`. `light_of` gives the light of a kind at a brightness, from the four
numbers of a `Flicker`, and a `Light` gives what it puts on the walls, on the objects of a level, on the ground and on
the objects of the overworld. `behaviour_of` has the behaviour of each kind, of the lit kinds and of the others that the
code runs, by `EffectKind`, and `ActiveEffects` keeps the effects that are alive: it launches one, moves and ends them
as time passes, and leaves what each leaves.

- Nothing limits the lights to four, and a light is not dropped when its effect leaves the
  frame: a wall in view stays lit by a flare beside the camera. The renderers take 31 moving
  lights in a level and 16 lights on the ground.
- `ActiveEffects` holds as many effects as are launched, not 32.
- The caller says what stops a flying effect. Creatures do not stop it, and nothing is sent back.
- A long step gives what many short ones give: an effect that is stopped halfway through a
  step leaves what it leaves at that moment, with the rest of the step lived.
- A missile that nothing stops is dropped after 30 seconds of flight. It is not known whether the game ever ends one.
- `level::lighting_with` ranks the lights of a frame with those that an object has of its
  level, and `terrain::lights_beside_the_sun` does the same outdoors.

`EffectSystem` runs the effects that `ActiveEffects` keeps together with [what they show](engine.md). [The
viewer](../../viewer/effects.md) launches them from its camera, in a level and over the overworld, stops them at the
level's solids or at the ground, and draws a new flicker 60 times a second.

## Open points

- Which spell gives which status and what each does where it lands. [What launches each
  kind](launching.md) is on a page of its own.
- Whether anything ends a missile that nothing stops. Every effect is made with a second number by its kind
  (`005d5118`), 55,296 for each of the lit kinds, which the routines of the effects do not read.
- What a special light does with the second number it is registered with, here 16 times the widening.
- What besides a creature stops a flying effect, a prop for one, and what the test that turns the effect round does.
- What Steam's routines do, apart from the one that makes the lights.
- The sounds of the effects.
