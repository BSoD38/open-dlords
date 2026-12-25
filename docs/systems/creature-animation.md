# How the game animates a creature

A creature's [body](../formats/body-table.md) keeps its animations by number.
[model-drawing.md](model-drawing.md#playing-an-animation) has how one animation moves a
model. This page is about which one the game plays and when, as read from the Collector's
Edition (1.5C). The Steam release was not read for it.

| | 1.5C |
|---|---|
| Plays an animation as the one the whole body is in | `0046f6a0` |
| Lines one up to follow it | `00470770` |
| Plays one over it, once | `004701e0` |
| Plays one over it and holds it | `004704e0` |
| Puts a creature in a state | `00449fb0` |
| Has a creature do one thing | `00449550` |
| The animation a creature stands in | `00449330` |
| Gives the same to what the creature wears | `00449040` |

## Four ways to play

An object of a model has eight places for animations that play at once, and Granny mixes
them by their weights. The four routines each take an animation's number, how often to
play it (0 for without end) and a time to ease in over.

- **The whole body** (`0046f6a0`). The animation that was the body's fades out over the
  time and ends; the new one fades in at weight 1. Played a number of times, it fades out
  again over the same time before its end.
- **What follows** (`00470770`). Lines an animation up to start as the body's one ends,
  fading in over its last moments, also at weight 1. The game uses it right after starting
  an animation that is played once.
- **Over it, once** (`004701e0`). Weight 100, so that the bones it has curves for follow
  it and not the body's animation. The files for it have `UTP` in their names and have
  curves for the upper body alone, and so a creature can strike while it walks.
- **Over it, held** (`004704e0`). Weight 50, without end, until something stops it.

All of them play at the speed the object has.

## What the game asks for

The rest of the game does not ask for animation numbers. It asks one of two routines for
an **action**, a number from 0 to 166, for a creature. The routine picks the animation's
number, the way to play it and the time to ease over. For most actions those are fixed;
each action belongs to one of the two routines.

### States (`00449fb0`)

These put the whole body into something that lasts, or that leads back to standing.

- **Round and round**: standing, walking, running, stepping sideways and back, jumping,
  falling, blocking, flying, swimming, wading, climbing a ladder, kneeling, lying on the
  ground, sleeping. The animation becomes the body's, without end, eased in over 0.3
  seconds as a rule.
- **Once, then on**: the animation is played once as the body's and another is lined up to
  follow. After a landing, the end of a block, a hit, a dodge or a roll, a turn on the
  spot or getting up, what follows is the animation the creature stands in. A fall to the
  knees is followed by kneeling, a fall on the back by lying, and a death by lying dead:
  the game picks one of the two deaths at random, and each has its own way of lying.

### Single actions (`00449550`)

Attacks, shots, throws, spells, drinking a potion, the looks around of a creature that
stands idle.

- **Over the body, once**: most attacks and casts of people. The body goes on walking or
  standing under them.
- **With the whole body, once, then standing**: the attacks whose files move all of the
  body, such as kicks, jumps, bites and the last blow of a row, eased in over 0.2 seconds.
- **Over the body, held**: three actions. They hold a gun at the ready, hold a block and
  show a creature being choked.

Some bodies have no animations for the upper body alone. For lists of bodies in the code,
the monsters that attack in a row among them, the actions that are played over the body
for everyone else are played with the whole body.

### The animation a creature stands in

Wherever an action leads back to standing, and for the action of standing itself, the game
asks a routine which animation that is:

| Number | When |
|---|---|
| 0 | As a rule |
| 9 | In a fight |
| 62 | In a fight, a member of the party with a bow in hand |
| 152 | Hovering |
| 170 | A member of the party in water |

One kind of creature has two more, by what the single creature is.

### Left and right

An object can be mirrored. The states that have a left and a right then swap their two
animations: the sidesteps, the dodges and the rolls to the side. Every second monster is
mirrored, but for those of some bodies
([monsters-and-items.md](monsters-and-items.md#mirrored-monsters)).

### What a creature wears

A creature has up to sixteen objects attached. Each time one of the two routines plays
something on the creature, the same call is made for every attached object that has one
flag set: the same animation number, played the same way. So such an object has animations
of its own under the body's numbers, which fits a piece of clothing or armour that is a
model on the body's skeleton. Those are the head pieces worn in place of the body's hair
([monsters-and-items.md](monsters-and-items.md#where-a-piece-is-drawn)). The viewer plays
on such a piece the animation that its body stands in.

## What the code here does

The [imported table](../formats/body-table.md#getting-the-table) gives each body's
animations by number and the styles. The [viewer](../viewer.md#bodies) plays them one at a
time on the whole body. Nothing here knows the actions yet, nor mixes animations.

## Open points

- The table of actions is in the two routines as code. Importing it, as the bodies are
  imported, is not done: each action's animation, way of playing and easing, and the lists
  of bodies that differ.
- What calls for each action. The names of the files say what most of them show.
- A call in both routines that takes the action and a number by the body, and seems to set
  off steps or other sounds at moments of the animation (`004491b0`).
- When the game is run with others, a creature's action is passed on before it is played;
  how was not read.
- Whether the Steam release does the same.
