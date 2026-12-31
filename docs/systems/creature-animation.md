# How the game animates a creature

A creature's [body type](../formats/body-table.md) keeps its animations by number.
[model-drawing.md](model-drawing.md#playing-an-animation) has how one animation moves a
model. This page is about which one the game plays and when, as read from the Collector's
Edition (1.5C). The Steam release's routines are the same but for a speed that they take
too.

| | 1.5C | Steam |
|---|---|---|
| Plays an animation as the one the whole body is in | `0046f6a0` | `00489010` |
| Queues one to follow it | `00470770` | `004886b0` |
| Plays one over it, once | `004701e0` | `004880d0` |
| Plays one over it and holds it | `004704e0` | `00488400` |
| Puts a creature in a state | `00449fb0` | `0045bb60` |
| Has a creature do a single action | `00449550` | `0045c460` |
| Picks the idle animation of a creature | `00449330` | `0045b8e0` |
| Gives the same to what the creature wears | `00449040` | `0045b0d0` |

## Four ways to play

An object of a model has eight slots for animations that play at once, and Granny blends them
by their weights. The four routines each take an animation's number, a loop count (0 for
looping without end) and an ease-in time.

- **The whole body** (`0046f6a0`). The animation that was the body's fades out over the
  time and ends; the new one fades in at weight 1. Played a number of times, it fades out
  again over the same time before its end.
- **What follows** (`00470770`). Queues an animation to start as the body's one ends, fading
  in over its last moments, also at weight 1. The game uses it right after starting an
  animation that is played once.
- **Over it, once** (`004701e0`). Weight 100, so that the bones it has curves for follow
  it and not the body's animation. The files for it have `UTP` in their names and have
  curves for the upper body alone, and so a creature can strike while it walks.
- **Over it, held** (`004704e0`). Weight 50, looping without end, until something stops it.

All of them play at the speed the object has, which the Steam release multiplies by the one that it is
given.

### Easing

Each animation's weight is multiplied by a factor that goes from 0 to 1 as it is eased in
and back to 0 as it is eased out: a cubic Bezier curve of four values over the time, which
Granny evaluates (granny `500152d0`).

| | Over | Values |
|---|---|---|
| The whole body's animation, eased in | The time asked for | 0, 0, 1, 1 |
| The same played a number of times, eased out | That time before its end | 1, 1, 0, 0 |
| What follows, eased in | The time asked for, before the other's end | 0, 0, 1, 1 |
| Over the body, eased in | The time asked for | 0, 0, 0.01, 1 |
| Over the body once, eased out | Its last half second | 1, 0.01, 0, 0 |
| Any of them, replaced by another of its kind | The time asked for with the other | The factor it has, 0.01, 0, 0 |

- What is played over the body once and replaced leaves by its own end if that comes first.
- An animation of the body shorter than its easing is only eased out.
- What follows an animation that loops without end never starts, and a new animation of the
  whole body drops what was to follow the last one.
- What is held over the body is let go over 0.35 seconds (`004492c0`).

### Blending

Granny samples every animation whose weight is above 0.001 and gives each bone the average
of those with a track for it, by their weights (granny `50024e10`, `50025050`):

- Positions, scale and shear are averaged part by part. A rotation is added as a quaternion,
  or as its opposite where that is nearer to the bone's own rotation, and the sum normalised.
- Where the weights on a bone add up to less than 0.2, the bone's own transform makes up for
  what is missing.
- A bone that no animation has a track for keeps its own transform, and so does a model that
  plays nothing.

So an attack over the body, at a hundred times the weight, moves the bones it has tracks for
all but alone until the last moments of its easing out, while the legs go on as they were.

An animation that is eased out with nothing eased in against it keeps its bones until its
weight falls below 0.2, and then sinks towards the skeleton's own pose. By its code the game
shows that before what follows with an ease of 0, for the last 0.29 of the easing: 0.06
seconds for the 13 actions of creatures that do so, up to 0.29 for two kinds of talking
heads. The code here does the same; the [roadmap](../roadmap.md#phase-4-beyond-parity) has
easing the two into each other as a setting to come.

## What the game asks for

The rest of the game does not ask for animation numbers. It asks one of two routines for
an **action**, a number from 0 to 166 (to 168 in the Steam release), for a creature. The
routine picks the animation's number, the way to play it and the time to ease over. For most
actions those are fixed; each action belongs to one of the two routines. The [action
table](../formats/action-table.md) has them all.

### States (`00449fb0`)

These put the whole body into something that lasts, or that leads back to standing.

- **Looping**: standing, walking, running, stepping sideways and back, jumping, falling,
  blocking, flying, swimming, wading, climbing a ladder, kneeling, lying on the ground,
  sleeping. The animation becomes the body's, looping without end, eased in over 0.3
  seconds as a rule.
- **Once, then on**: the animation is played once as the body's and another is queued to
  follow. After a landing, the end of a block, a hit, a dodge or a roll, a turn on the spot
  or getting up, what follows is the creature's idle animation. A fall to the knees is
  followed by kneeling, a fall on the back by lying, and a death by lying dead: the game
  picks one of the two deaths at random, and each has its own way of lying.

### Single actions (`00449550`)

Attacks, shots, throws, spells, drinking a potion, the looks around of a creature that
stands idle.

- **Over the body, once**: most attacks and casts of people. The body goes on walking or
  standing under them.
- **With the whole body, once, then standing**: the attacks whose files move all of the
  body, such as kicks, jumps, bites and the last blow of a row, eased in over 0.2 seconds.
- **Over the body, held**: three actions. They hold a gun at the ready, hold a block and
  show the cough of a member that is [ill](statuses.md#the-conditions).

Some body types have no animations for the upper body alone. For lists of body types in the code,
the monsters that attack in a row among them, the actions that are played over the body
for everyone else are played with the whole body.

An action over the body needs a body that stands or walks. Before one the game looks at the
animation the body is in (`0044aae0`, `0044abe0`):

- From the stance of a fight, also one that is to follow, from looking around and from
  turning on the spot, the creature first goes back to standing as it does out of a fight. A
  member of the party can be marked to skip this.
- From the steps of a fight it goes over to walking.

When the action has ended and the body still stands, the creature goes back into the stance
it should be in (`00497cc0`).

### The idle animation

Wherever an action leads back to standing, and for the action of standing itself, the game
asks a routine which animation that is:

| Number | When |
|---|---|
| 0 | As a rule |
| 9 | In a fight |
| 62 | In a fight, a member of the party with a bow in hand |
| 152 | Hovering |
| 170 | A member of the party in water |

One kind of creature has two more, by what the single creature is. The Steam release has one
more: in one state a creature stands in 21, an animation of blocking.

### A member that is dressed

The routine that builds the model of a member of the party from what it wears (`004825a0`;
Steam `00498fb0`) runs [whenever that changes](monsters-and-items.md#the-textures-of-a-member).
It does this to what the member plays, whatever changed:

- **It stops everything that the model plays**, at once and without easing (`0046fc10`): the
  animation of the body, what is played over it and what is held over it.
- **It removes the member's delayed actions of type 60**, which show an item in a socket
  ([effect-launching.md](effect-launching.md#delayed-actions)). The others stay, so a blow
  that is on its way still lands.
- **It ends by putting the member in the state of standing**, with a flag set (`006aaeb8`;
  Steam `007e36ec`) that makes the idle animation 0 whatever the member is in. The animation
  eases in over 0.3 seconds from nothing, so the body goes from the pose of its skeleton
  into standing.

### Left and right

An object can be mirrored. The states that have a left and a right then swap their two
animations: the sidesteps, the dodges and the rolls to the side. Every second monster is
mirrored, but for those of some body types
([monsters-and-items.md](monsters-and-items.md#mirrored-monsters)).

### What a creature wears

A creature has up to sixteen objects attached. Each time one of the two routines plays
something on the creature, the same call is made for every attached object that has one flag
set: the same animation number, played the same way. So such an object has animations of its
own under the body's numbers, which fits a piece of clothing or armour that is a model on the
body's skeleton. Those are the head pieces worn in place of the body's hair
([monsters-and-items.md](monsters-and-items.md#where-a-piece-is-drawn)). The viewer plays on
such a piece the animation that its body is in.

## What the code here does

- The [body table](../formats/body-table.md#getting-the-table) gives each body type's animations
  by number and the styles, and the [action table](../formats/action-table.md) what the
  actions play.
- `odl::model::Playback` is what a model plays at once: the animations with their weights
  and their easing, as the four routines start them. It depends on the time alone, so that a
  pose can be had for any moment. `pose_at` gives that pose, blended by `blended_pose` as
  Granny does.
- `odl::simulation::act` has a creature do an action by its body type, whether it is mirrored and
  the stance it is in, with what the game does before an action over the body, and at a speed
  for what the whole body is in; `update` takes it back into its stance afterwards.
- `PartyMember::dress_again` is for [a member that is dressed](#a-member-that-is-dressed): the
  scenes call it when what the leader wears or its way of holding changes, and the `start` that
  follows eases the member into standing at ease.
- The [viewer](../viewer.md#actions) has a body do the actions one after another.

Not as in the game: Granny keeps the four values of a curve as bytes, the code here as they
are; and all animations play at their own speed, but for the steps behind a member's
[guard](combat.md#other-rules-in-steam) in the Steam release.

It does not do:

- What asks for an action, but for the walks, the poses of statues, the actions of scripts
  and the stance of a fight that a creature [by itself](creature-behaviour.md) takes.
- The choice of a creature's stance by whether it hovers or swims.
- The gear of a creature: `act` is for one model, and the head piece worn in place of hair
  has to be given the same `Playback`, as the viewer does.

## Open points

- What calls for each action. The names of the files say what most of them show.
- A call in both routines that takes the action and a number by the body type, and seems to set
  off steps or other sounds at moments of the animation (`004491b0`).
- When the game is run with others, a creature's action is passed on before it is played;
  how was not read.
- What gives the speed that the Steam release's routines take (`0045bb60`), besides the steps
  behind a guard and [a cast](spells.md#how-long-it-takes-in-steam). Most calls give 1.
