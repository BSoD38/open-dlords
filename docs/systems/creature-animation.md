# Creature animation

This page is about which animation a creature plays, and when. Every [body type](../formats/tables/body-table.md) has a
numbered list of animations. [Model drawing](model-drawing.md#playing-an-animation) explains how a single animation
moves the model.

**Source:** the code of the Collector's Edition (1.5C). Steam does the same, except that its routines also take a speed.

| | 1.5C | Steam |
|---|---|---|
| Plays an animation on the whole body | `0046f6a0` | `00489010` |
| Queues an animation to follow the body's animation | `00470770` | `004886b0` |
| Plays an animation over the body, once | `004701e0` | `004880d0` |
| Plays an animation over the body and holds it | `004704e0` | `00488400` |
| Puts a creature in a state | `00449fb0` | `0045bb60` |
| Has a creature do a single action | `00449550` | `0045c460` |
| Picks the idle animation of a creature | `00449330` | `0045b8e0` |
| Plays the same on what the creature wears | `00449040` | `0045b0d0` |

## Ways to play an animation

An object of a model has eight slots for animations that play at the same time, and Granny blends them by their weights.
There are four routines that start an animation. Each takes the number of an animation, a loop count (0 means looping
without end) and an ease-in time.

- **The whole body** (`0046f6a0`). The body's current animation fades out over the ease-in time and ends, and the new
  one fades in at weight 1. An animation that is played a set number of times fades out again over the same time before
  its end.
- **What follows** (`00470770`). Queues an animation that starts as the body's animation ends. It fades in over the last
  moments of the body's animation, also at weight 1. The game uses this right after it starts an animation that is
  played once.
- **Over it, once** (`004701e0`). The animation has weight 100, so the bones that it has curves for follow it and not
  the body's animation. The files for these animations have `UTP` in their names and have curves for the upper body
  only. That is why a creature can strike while it walks.
- **Over it, held** (`004704e0`). The animation has weight 50 and loops without end, until something stops it.

All of these animations play at the speed of the object. Steam multiplies that speed by the speed that the routine is
given.

### Easing

The game eases each animation in and out: its weight is multiplied by a factor that rises from 0 to 1 as the animation
is eased in, and falls back to 0 as it is eased out. The factor follows a cubic Bezier curve of four values over the
time, which Granny evaluates (granny `500152d0`).

| | Over | Values |
|---|---|---|
| The whole body's animation, eased in | The time asked for | 0, 0, 1, 1 |
| The same, played a number of times, eased out | That time before its end | 1, 1, 0, 0 |
| What follows, eased in | The time asked for, before the end of the body's animation | 0, 0, 1, 1 |
| Over the body, eased in | The time asked for | 0, 0, 0.01, 1 |
| Over the body once, eased out | Its last half second | 1, 0.01, 0, 0 |
| Any of them, replaced by another animation of its kind | The time asked for with the new animation | The current factor, 0.01, 0, 0 |

- An animation that is played over the body once and then replaced still ends at its own end, if that comes first.
- An animation of the body that is shorter than its easing is only eased out.
- An animation queued to follow one that loops without end never starts. A new animation of the whole body drops
  whatever was queued to follow the old one.
- An animation that is held over the body is let go over 0.35 seconds (`004492c0`).

### Blending

Granny samples every animation whose weight is above 0.001. For each bone it takes the animations that have a track for
the bone, and averages them by their weights (granny `50024e10`, `50025050`):

- Positions, scale and shear are averaged part by part.
- A rotation is added as a quaternion, or as the opposite quaternion where that is nearer to the bone's own rotation.
  The sum is then normalised.
- Where the weights on a bone add up to less than 0.2, the bone's own transform makes up for what is missing.
- A bone that no animation has a track for keeps its own transform. So does a model that plays nothing.

This is why an attack over the body, at a hundred times the weight, moves the bones it has tracks for almost entirely by
itself until the last moments of its easing out. The legs go on as they were.

An animation that is eased out while nothing else is eased in keeps control of its bones until its weight falls below
0.2. The bones then sink towards the pose of the skeleton itself.

Going by its code, the game shows this before a queued animation with an ease of 0, for the last 0.29 of the easing.
That is 0.06 seconds for the 13 actions of creatures that do so, and up to 0.29 for two kinds of talking heads. The code
here does the same. The [roadmap](../roadmap.md#phase-4-beyond-the-original) lists easing the two animations into each
other as a setting to come.

## Actions and states

The rest of the game does not ask for animation numbers. It asks for an **action** of a creature, a number from 0 to 166
(0 to 168 in Steam). It does so through one of two routines, and each action belongs to one of the two. The routine
picks the number of the animation, the playback mode and the easing time. For most actions these are fixed. The [action
table](../formats/tables/action-table.md) lists all actions.

### States (`00449fb0`)

A state puts the whole body into something that lasts, or into something that leads back to standing.

- **Looping**: standing, walking, running, stepping sideways and back, jumping, falling, blocking, flying, swimming,
  wading, climbing a ladder, kneeling, lying on the ground and sleeping. The animation becomes the body's animation,
  loops without end, and as a rule is eased in over 0.3 seconds.
- **Once, then on**: the animation is played once on the body, and another one is queued to follow it.
  - After a landing, the end of a block, a hit, a dodge or a roll, a turn on the spot or getting up, the creature's idle
    animation follows.
  - After a fall to the knees the creature kneels, and after a fall on the back it lies.
  - After a death the creature lies dead. The game picks one of the two deaths at random, and each has its own way of
    lying.

### Single actions (`00449550`)

Single actions are attacks, shots, throws, spells, drinking a potion, and the looks around of a creature that stands
idle.

- **Over the body, once**: most attacks and casts of people. The body goes on walking or standing under them.
- **With the whole body, once, then standing**: the attacks whose files move the whole body, such as kicks, jumps, bites
  and the finisher of a combo. They are eased in over 0.2 seconds.
- **Over the body, held**: three actions. They hold a gun at the ready, hold a block, and show the cough of a player who
  is [ill](statuses.md#the-conditions).

Some body types have no animations for the upper body alone. The code has lists of body types, among them the monsters
with combos. For these, the actions that everyone else plays over the body are played with the whole body.

An action over the body needs a body that stands or walks. So before such an action the game looks at the animation the
body is in (`0044aae0`, `0044abe0`):

- If the body is in the stance of a fight (or the stance is queued to follow), is looking around or is turning on the
  spot, the creature first goes back to standing as it does out of a fight. A player character can be marked to skip
  this.
- If the body is taking the steps of a fight, it changes to walking.

When the action has ended and the body still stands, the creature goes back into the stance it should be in
(`00497cc0`).

### The idle animation

The idle animation is the animation of a creature that stands. Wherever an action leads back to standing, and for the
action of standing itself, the game asks a routine for its number:

| Number | When |
|---|---|
| 0 | As a rule |
| 9 | In a fight |
| 62 | In a fight, a player character with a bow in hand |
| 152 | Hovering |
| 170 | A player character in water |

One kind of creature has two more idle animations, and which one it uses depends on the single creature. Steam has one
more: in one state a creature stands in 21, an animation of blocking.

### When a player's equipment changes

A routine builds the model of a player character from what the character wears (`004825a0`; Steam `00498fb0`). It runs
[whenever that changes](monsters-and-items.md#the-textures-of-a-player). Whatever changed, it does this to what the
player plays:

- **It stops everything that the model plays**, at once and without easing (`0046fc10`): the animation of the body, what
  is played over it and what is held over it.
- **It removes the player's delayed actions of type 60**, which show an item in a socket ([launching
  effects](effects/launching.md#delayed-actions)). The other delayed actions stay, so an attack that is on its way still
  lands.
- **It ends by putting the player in the state of standing.** It sets a flag (`006aaeb8`; Steam `007e36ec`) that makes
  the idle animation 0, whatever the player is in. The animation eases in over 0.3 seconds from nothing, so the body
  goes from the pose of its skeleton into standing.

### Left and right

An object can be mirrored. The states that have a left and a right form then swap their two animations: the sidesteps,
and the dodges and rolls to the side. Every second monster is mirrored, except for monsters of some body types
([monsters-and-items.md](monsters-and-items.md#mirrored-monsters)).

### What a creature wears

A creature has up to sixteen objects attached. Each time one of the two routines plays something on the creature, it
makes the same call for every attached object that has one particular flag set: the same animation number, played the
same way.

Such an object therefore has animations of its own under the numbers of the body's animations. This fits a piece of
clothing or armour that is a model on the body's skeleton. These pieces are the head pieces that are worn in place of
the body's hair ([monsters-and-items.md](monsters-and-items.md#where-a-piece-is-drawn)). The viewer plays on such a
piece the animation that its body is in.

## What this engine does

- The [body table](../formats/tables/body-table.md#getting-the-table) gives the animations of each body type by number,
  and the styles. The [action table](../formats/tables/action-table.md) gives what the actions play.
- `odl::model::Playback` is what a model plays at one time: the animations with their weights and their easing, as the
  four routines start them. It depends on the time alone, so a pose can be computed for any moment. `pose_at` gives that
  pose, blended by `blended_pose` in the way Granny does it.
- `odl::simulation::act` makes a creature do an action. It goes by the creature's body type, whether the creature is
  mirrored and the stance it is in. It includes what the game does before an action over the body, and it takes a speed
  for the animation of the whole body. `update` takes the creature back into its stance afterwards.
- `PlayerCharacter::dress_again` is for [a player that is dressed](#when-a-players-equipment-changes). The scenes call it when
  what the player wears or the player's weapon stance changes. The `start` that follows eases the player into standing
  at ease.
- The [viewer](../viewer/README.md#actions) has a body do the actions one after another.

Not as in the game:

- Granny keeps the four values of a curve as bytes; the code here keeps them as they are.
- All animations play at their own speed, except for the steps behind a player's
  [guard](combat/steam.md#other-rules-in-steam) in Steam.

It does not do:

- The parts of the game that ask for an action. The exceptions are the walks, the poses of statues, the actions of
  scripts and the stance of a fight that a creature takes [by itself](creature-behaviour.md).
- The choice of a creature's stance by whether it swims.
- The gear of a creature. `act` handles one model, and a head piece that is worn in place of hair has to be given the
  same `Playback`, as the viewer does.

[The audio page](audio.md#animations) covers the sounds and camera shakes that happen at moments of an animation
(`004491b0`).

## Open points

- What calls for each action. The names of the animation files say what most of the actions show.
- How a creature's action is passed on, before it is played, when the game is run with others.
- What gives the speed that the routines of Steam take (`0045bb60`), other than for the steps behind a guard and for [a
  cast](spells.md#how-long-it-takes-in-steam). Most calls give 1.
