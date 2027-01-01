# How the game animates a prop

A prop's model keeps its animations by number, as the [model
table](../formats/model-table.md#animations) lists them.
[model-drawing.md](model-drawing.md#playing-an-animation) has how one animation moves a
model. This page is about which one a prop plays and when: a chest that opens, a lever that
goes down, a crate that falls apart, a blade that swings. It was read from the Collector's
Edition (1.5C). Of the Steam release the routine that plays an action was read, and it is
the same.

| | 1.5C | Steam |
|---|---|---|
| Makes a prop | `0050e7e0` | |
| Makes the object of a prop's model and starts its animation | `0050e610` | |
| Has a prop play an action | `0044a830` | `0045b410` |
| The same for a model without a prop | `0044a9a0` | |
| Stops everything a model plays | `0046fc10` | `00485350` |
| Plays an animation as the one the model is in | `0046f6a0` | `00489010` |
| Queues one to follow it | `00470770` | `004886b0` |
| Shows a prop's second model in place of its first | `0053b310` | |

## The animations of a model

68 models of the table have animations, 252 between them, in both releases. Every one of
their files is in the install and plays on its model. They go by eight numbers:

| Number | The prop |
|---|---|
| 100 | is off: a chest shut, a lever up, a crate whole, a head asleep |
| 101 | turns on |
| 102 | is on |
| 103 | turns off |
| 90, 91, 92 | talks, for a short, a long and a very long while |
| 93 | twitches |

Every model's list starts with 100, and a model with 101 has 102, as one with 103 has 100.
Most chests have 100 to 102 and cannot be shut again; levers and cabinets have all four.

## A new prop

The game makes an object of the model that the prop's record of
[`D6PROP.DAT`](../formats/data-tables.md#d6propdat) names, at the model's scale, and has it
play the first animation that the table lists for the model, or the animation of the
model's own file where the table lists none (`0046f6a0`: looping without end, not eased).
So a new prop is off, and what it shows is the start of animation 100 and not of its own
file's animation. The two differ: the own file of a chest with a head on its lid has it
open.

- A record with a **second model** gets an object of that one too, made at the scale of the
  first model. The prop shows the first.
- A record with flag `0x200000` gets its object without animations: the game neither loads
  those of the table nor plays one, and the model stays in the rest pose of its skeleton.
  They are 11 kinds of large pieces that do not move, 75 of them placed in the levels of
  1.5C. The rest pose of their models is the start of their own animation, to within half
  a hundredth of the model's size for two towers that no level places and exactly for the
  others.
- The one record with flag `0x100000` is made by other routines (`0043a020`, `00473860`).
  Nothing places it.

A switch's record has the position it starts in, and the game plays 102 or 100 on its prop
by it when a level is loaded (`00454750`). Every switch of both releases starts off.

All animations run by one clock, which the game advances by the seconds of each frame
(`0046d070`). Props that are made together are in step.

## Actions

The rest of the game asks a prop for one of eight actions (`0044a830`):

| Action | Plays | Then loops | Eased over |
|---|---|---|---|
| 18 | 100, looping | | 0 |
| 19 | 101, once | 102 | 0 |
| 20 | 102, looping | | 0 |
| 21 | 103, once | 100 | 0 |
| 22 | 90, once | 102 | 0.25 s |
| 23 | 91, once | 102 | 0.25 s |
| 24 | 92, once | 102 | 0.25 s |
| 25 | 93, once | 102 | 0.25 s |

The routine first stops everything the model plays (`0046fc10`), then plays the animation
(`0046f6a0`) and, for one that is played once, queues the other (`00470770`).

- A model without the animation plays nothing: the play routine leaves what it finds, which
  is nothing after the stop.
- The queued animation starts when the one that plays ends. Granny gives the time left of an
  animation that loops without end as infinite (granny `50015550`), so that what is queued
  behind one never starts.
- Four kinds of talking heads, records 122, 460, 502 and 503, are not stopped first. The
  game eases them from what they play to the animation of every action, over half a second
  for the first two and a second for the others.
- What is played once is eased out over the same time at its end, while what follows it is
  not eased in ([creature-animation.md](creature-animation.md#blending) has what that
  shows).
- For ten seconds after an action the game computes the prop's bounds anew in every frame
  (`0045e690`, `0045e730`).

What asks for an action:

| Who | Routine | Action |
|---|---|---|
| A switch that a creature operates and the others of its ring, where the flag `0x01` of the switch is set and its prop has a model | `00454d50`, `00454830`, Steam `004693a0` | 19 when it goes on, 21 when it goes off |
| A switch that an event sets and the others of its ring, likewise | `00454a20`, Steam `00469590` | None: 102 or 100 directly, looping |
| A switch as its level is loaded | `00454750` | None: 102 or 100 directly, looping |
| A container that drops its treasure, a trap that is rolled for | `0053b860`, `0053be80` | 19 |
| A prop that breaks when the player strikes it | `0053b420` | The second model, then 19 |
| An opened or broken prop of a saved game | `0053b3e0` | The second model, then 20 |
| An event | `004575d0` | The action that the trigger names, or the second model and 19 |
| [A device that turns a prop](carried-emitters.md#what-else-sends-a-change), three props of segment 46 | `0045f560` | 19 as it stops on a quarter turn, 21 three seconds later |

[scene-logic.md](scene-logic.md#switches) has the switches and their rings.

So a prop is seen to turn only when a creature operates its switch. Where the trigger of a
switch sets that switch back, the prop is in 100 again within the same frame. The lever of
segment 0 that takes the player down to the sewers does so, in both releases: prop 25 with
switch 2, whose trigger first sets switch 2 off and then asks for the other segment. By
these routines that lever does not move.

## The second model

Showing the second model (`0053b310`) makes it the prop's object and places the prop anew,
so that its bounds are those of the second model. The game leaves the prop with a radius of
0 afterwards. A switch that is set shows the second model of its prop while it is on and
the first again once it is off, unless its flag `0x10` is set (`00454830`). Nothing else
shows the first model again: what is broken stays so.

Nine records of 1.5C and seven of the Steam release have a second model:

- Four break when the player strikes them, by flag `0x4000` of their records: two crates
  and two barrels. Their first model has no animations and their second has 100, 101 and
  102: whole, falling apart, in pieces. 655 props of the levels are of these four, in both
  releases, and they are all the placed props with a second model.
- One is shattered by an event, and its second model has the same three animations.
- The second models of the others have no animations. Two of those records name the same
  model twice. The two others are switches that no level places, whose second model is the
  switch in its other position; the Steam release's records of them have none.

### A prop that breaks

An attack does not look for props. The game takes what the player could
[use](scene-logic.md#using-a-prop), and where that is a prop that breaks, both of these have
the player strike at it:

- the key that uses what is ahead (`00443640`, Steam `00453920`);
- the action button, while the player has nobody to fight ahead (`00443af0`, `00443aa0`), in
  Steam while it has no [target](ui-hud.md#who-is-the-target) (`0044bf70`, `0044bde0`). Else it
  strikes at that one as ever.

A trap on the prop would come first, but no prop that breaks has one in either release. The
player then plays action 10 over what it does and cannot act again for 0.5 seconds
(`0042a640`, Steam `004363b0`). After 0.35 seconds the prop breaks, wherever the player is by
then (`0042a6f0`, `0053b420`, Steam `00436490`, `0056e610`), unless a stagger has broken off
the attack (`0044ad00`). It shows its second model and does action 19, launches [effect
113](effect-launching.md#props-and-places) with sound 585 where the effect goes to, and drops its
[treasure](treasure.md#where-treasure-is-used). Every one breaks at the first hit, whatever
the player holds.

The levels have 655 such props and the overworld 27, the same in both releases.

## Props that move on their own

A prop is not asked for anything to move: it loops the animation it starts in. 22 of the
models with animations move while they are off: a flag in the wind, the flames on an altar.
24 models of 1.5C and 26 of the Steam release have no animations in the table and an own
file that moves: the blades, spikes and guillotines of traps, water wheels, magic wards.
240 props of the levels of 1.5C and 241 of the Steam release are of a model that moves so.

The game registers the traps as devices (`0045e7f0`, for five kinds in 1.5C), and their
update (`0045ea60`) tests who stands near a bone of the model, with a time between two hits.
It does not touch the animation.

## What the code here does

- `odl::model::AnimationSet::of` binds the animations that the table lists for a model, by
  their numbers, and `bind_starting_animation` leaves a `Drawable` in the first of them, so
  that a prop's initial pose, its bounds and the bones of its lights are those of a new
  prop.
- `odl::model::Playback` is what a model plays
  ([creature-animation.md](creature-animation.md#what-the-code-here-does)): an animation and
  the one queued behind it, and while the game eases it, the one before.
  `pose_at` gives the pose at a time. `holds_still` tells when that stays what it is, so that
  it is not computed again.
- `odl::simulation::play_of` is the table of actions with the four eased kinds, and `act` has
  a `Playback` do one. `PlacedProp::second_model` is the second model of a prop's kind.
- `odl::simulation::ActiveProp` is a prop of a level or of the overworld that turns on and
  off or moves by itself. It turns on with action 19 where the model has 101 and with 20 where it has 102
  alone, and back with 21 or 18 likewise. A prop with a second model shows that one while it
  is on, and creatures no longer collide with it then.
- `odl::simulation::Simulation` turns the props that the [scene
  logic](scene-logic.md#what-the-code-here-does) says: switches with their rings, and containers
  once they are opened. A switch that an event sets leaves its prop at rest in the new position
  at once. `use` has the player swing at [one that breaks](#a-prop-that-breaks), and
  `game/play.cpp` has the action button do the same. What is broken stays so while the player is
  away and [in a saved game](../formats/engine-saves.md#what-became-of-a-segment). It drops [the
  treasure](treasure.md#where-treasure-is-used) of what breaks and of a container that opens, of
  one on the overworld too.
- On the overworld `Simulation::add_prop` takes each placed prop that turns or breaks when
  its block is first loaded, as the scene logic and the saved state have left it: on, open or
  in pieces. It keeps the prop when the block is unloaded. The block loader brings the second
  models and the animations of the props with their block.
- `odl::scene::ShownProps` gives a level and the overworld alike the model that each of the
  simulation's props shows now and the pose that it has taken, and `odl::scene::OwnPoses` has
  those poses: one for all that play the same on the same model.
- The [viewer](../viewer.md#levels) loops the animation that each prop starts in, in a level
  and over the overworld, all props of a model in one pose.

71 kinds of 1.5C and 69 of the Steam release can be turned on so, and 1,178 and 1,180 props
of their levels are of them.

It does not do:

- The rest pose of the records with flag `0x200000`.
- A prop of the overworld that both walks and turns: creatures would collide with it where
  it was placed. No prop there does both.
- The rest of what asks for an action: events, the device that turns a prop, and the traps'
  hits. The viewer's keys stand in for them, and it makes whole again what it broke, which the
  game never does.

## Open points

- The routines that make the prop of the record with flag `0x100000`.
- What the game does for the two crates as it shows their second model: it gives them a
  wide and low size for the call of one routine (`00483350`) before the radius of 0.
- The Steam release's routines other than the one that plays an action and the two that set
  the ring of a switch.
- The lever to the sewers has not been watched in the game: that it does not move is read
  from the routines alone.
