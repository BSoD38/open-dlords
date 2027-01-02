# Prop animation

This page explains which animation a prop plays, and when: a chest opens, a lever goes down, a crate falls apart, a
blade swings. Every model has [a numbered list of animations](../formats/tables/model-table.md#animations). How a single
animation moves the model is explained in [model drawing](model-drawing.md#playing-an-animation).

**Source:** the code of the Collector's Edition (1.5C). The routine that plays an action is the same in Steam.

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

In both versions, 68 models of the table have animations, 252 animations between them. Every one of their files is in
the install and plays on its model. The animations go by eight numbers:

| Number | The prop |
|---|---|
| 100 | is off: a chest shut, a lever up, a crate whole, a head asleep |
| 101 | turns on |
| 102 | is on |
| 103 | turns off |
| 90, 91, 92 | talks, for a short, a long and a very long while |
| 93 | twitches |

Every model's list starts with 100. A model with 101 also has 102, and a model with 103 also has 100. Most chests have
100 to 102 and cannot be shut again. Levers and cabinets have all four of 100 to 103.

## How a prop starts

A prop's record in [`D6PROP.DAT`](../formats/tables/data-tables.md#props-d6propdat) names a model. The game makes an object of
that model, at the model's scale. The object plays the first animation that the table lists for the model. Where the
table lists none, it plays the animation of the model's own file. The animation loops without end and is not eased
(`0046f6a0`).

So a new prop is off, and it shows the start of animation 100, not of the animation in its own file. The two differ: in
its own file's animation, a chest with a head on its lid is open.

Some records are made differently:

- A record with a **second model** gets an object of that model too, made at the scale of the first model. The prop
  shows the first model.
- A record with flag `0x200000` gets its object without animations. The game neither loads the animations of the table
  nor plays one, and the model stays in the rest pose of its skeleton. These records are 11 kinds of large pieces that
  do not move, and 75 of them are placed in the levels of 1.5C. The rest pose of their models is the start of their own
  animation. For two towers that no level places, the two match to within half a hundredth of the model's size. For the
  others they match exactly.
- The one record with flag `0x100000` is made by other routines (`0043a020`, `00473860`). Nothing places it.

A switch's record has the position that the switch starts in. When a level is loaded, the game plays 102 or 100 on the
switch's prop according to that position (`00454750`). Every switch of both versions starts off.

All animations run by one clock, which the game advances by the seconds of each frame (`0046d070`). So props that are
made together stay in step.

## Actions

The rest of the game asks a prop to do one of eight actions (`0044a830`):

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

The routine first stops everything that the model plays (`0046fc10`), then plays the animation (`0046f6a0`). For an
animation that plays once, it also queues the looping one (`00470770`).

- A model without the animation plays nothing. The play routine leaves what it finds, and after the stop that is
  nothing.
- The queued animation starts when the playing animation ends. For an animation that loops without end, Granny reports
  an infinite time left (granny `50015550`). So an animation queued behind such a loop never starts.
- Four kinds of talking heads, records 122, 460, 502 and 503, are not stopped first. For every action, the game eases
  them from what they play to the new animation. The easing takes half a second for the first two and a second for the
  others.
- An animation that plays once is eased out over the same time at its end. The animation that follows it is not eased
  in. [Blending](creature-animation.md#blending) shows what this looks like.
- For ten seconds after an action, the game computes the prop's bounds again in every frame (`0045e690`, `0045e730`).

These ask for an action:

| Who | Routine | Action |
|---|---|---|
| A switch that a creature operates, and the other switches of its ring, where the flag `0x01` of the switch is set and its prop has a model | `00454d50`, `00454830`, Steam `004693a0` | 19 when it goes on, 21 when it goes off |
| A switch that an event sets, and the other switches of its ring, on the same conditions | `00454a20`, Steam `00469590` | None: 102 or 100 directly, looping |
| A switch as its level is loaded | `00454750` | None: 102 or 100 directly, looping |
| A container that drops its treasure, a trap that is rolled for | `0053b860`, `0053be80` | 19 |
| A prop that breaks when the player strikes it | `0053b420` | The second model, then 19 |
| An opened or broken prop of a saved game | `0053b3e0` | The second model, then 20 |
| An event | `004575d0` | The action that the trigger names, or the second model and 19 |
| [The script of an NPC](npc-scripts.md#the-npc-itself), for the talking heads | `0053c930`, Steam `0056fb50` | The action that `propanimate` names |
| [A prop that spins](effects/carried-emitters.md#a-prop-that-spins), three props of segment 46 | `0045f560`, Steam `0046e790` | 19 as it stops before a quarter turn, 21 three seconds later |

[Switches](scene-logic.md#switches) and their rings are explained on the scene logic page.

So a prop is only seen turning when a creature operates its switch. Where a switch's trigger sets that switch back, the
prop is in 100 again within the same frame. The lever of segment 0 that takes the player down to the sewers does this,
in both versions. It is prop 25 with switch 2. The trigger of switch 2 first sets the switch off and then asks for the
other segment. According to these routines, that lever does not move.

## The second model

Showing the second model (`0053b310`) makes it the prop's object and places the prop again, so that the prop's bounds
are those of the second model. The game leaves the prop with a radius of 0 afterwards. A switch shows the second model
of its prop while it is on, and the first model again once it is off, unless the switch has flag `0x10` set
(`00454830`). Nothing else shows the first model again: what is broken stays broken.

Nine records of 1.5C and seven of the Steam version have a second model:

- Four break when the player strikes them, because their records have flag `0x4000`: two crates and two barrels. Their
  first model has no animations. Their second model has 100, 101 and 102: whole, falling apart, in pieces. In both
  versions, 655 props of the levels are of these four, and they are all the placed props with a second model.
- One is shattered by an event, and its second model has the same three animations.
- The second models of the others have no animations. Two of those records name the same model twice. The two others are
  switches that no level places, whose second model is the switch in its other position. The Steam version's records of
  these two switches have no second model.

### A prop that breaks

An attack does not look for props. Instead, the game takes the prop that the player could
[use](scene-logic.md#using-a-prop). Where that is a prop that breaks, both of these make the player strike at it:

- the key that uses what is ahead (`00443640`, Steam `00453920`);
- the action button, while the player has nobody to fight ahead (`00443af0`, `00443aa0`), or in Steam while the player
  has no [target](ui/hud.md#who-is-the-target) (`0044bf70`, `0044bde0`). Otherwise the player attacks that creature as
  usual.

A trap on the prop would come first, but no prop that breaks has a trap in either version. The player then plays action
10 over what the player does and cannot act again for 0.5 seconds (`0042a640`, Steam `004363b0`). After 0.35 seconds the
prop breaks, wherever the player is by then (`0042a6f0`, `0053b420`, Steam `00436490`, `0056e610`), unless a stagger has
broken off the attack (`0044ad00`). When the prop breaks, it:

- shows its second model and does action 19,
- launches [effect 113](effects/launching.md#props-and-places) with sound 585 where the effect goes to,
- drops its [treasure](treasure.md#where-treasure-is-used).

Every such prop breaks at the first hit, whatever the player holds.

The levels have 655 such props and the overworld 27, the same in both versions.

**An attack often leaves the prop whole**, because the game chooses the prop when the button is pressed, and only if the
use key would take it. In these cases the player makes an ordinary swing, which breaks nothing, and the next clicks do
nothing until the attack delay is over:

- Something else is nearer: the loot of the last crate, a corpse, an NPC or a chest. The use key seems more reliable
  only because it picks up the loot, and then breaks the prop at the next press.
- A foe is in sight ahead, however far from the weapon's reach, or in Steam the player has a target.
- The button was pressed a step too far from the prop.

#### With the fix

With the setting [`attacks_break_props`](../formats/configuration.md), a melee hit of the player that meets no creature
breaks the prop in front (`Simulation::breakable_within`). The prop has to be where the hit would meet a creature:
[within the reach of the weapon and 144 units of angle](combat/swings.md) to either side. Of several props, the hit
breaks the one that is nearest and most nearly ahead. The sweeping hits of some finishing moves break nothing, and
neither do missiles and spells.

## Props that move on their own

A prop does not need an action to move: it loops the animation that it starts in. 22 of the models with animations move
while they are off, such as a flag in the wind or the flames on an altar. 24 models of 1.5C and 26 of the Steam version
have no animations in the table, but their own file moves: the blades, spikes and guillotines of traps, water wheels and
magic wards. 240 props of the levels of 1.5C and 241 of the Steam version are of a model that moves like this.

The game registers the traps as devices (`0045e7f0`, for five kinds in 1.5C). The update of these devices (`0045ea60`)
tests who stands near a bone of the model, with a time between two hits. It does not touch the animation.

## What this engine does

- `odl::model::AnimationSet::of` binds the animations that the table lists for a model, by their numbers.
  `bind_starting_animation` leaves a `Drawable` in the first of them, so that a prop's initial pose, its bounds and the
  bones of its lights are those of a new prop.
- `odl::model::Playback` is what a model plays ([creature-animation.md](creature-animation.md#what-this-engine-does)):
  an animation, the one queued behind it, and the previous one while the game eases from it. `pose_at` gives the pose at
  a time. `is_pose_constant` tells when the pose no longer changes, so that it is not computed again.
- `odl::simulation::play_of` is the table of actions with the four eased kinds, and `act` makes a `Playback` do an
  action. `PlacedProp::second_model` is the second model of a prop's kind.
- `odl::simulation::ActiveProp` is a prop of a level or of the overworld that turns on and off or moves by itself. It
  turns on with action 19 where the model has 101, and with 20 where it has 102 alone. It turns off with 21 or 18
  likewise. A prop with a second model shows that model while it is on, and creatures then no longer collide with the
  prop.
- `ActiveProp::act` has such a prop do any of the eight actions. The [script of an NPC](npc-scripts.md#the-npc-itself)
  asks for it with `propanimate`: the simulation finds the prop by its object number.
- `odl::simulation::Simulation` turns the props that the [scene logic](scene-logic.md#what-this-engine-does) says:
  switches with their rings, and containers once they are opened. A switch that an event sets leaves its prop at rest in
  the new position at once. `use` makes the player swing at [a prop that breaks](#a-prop-that-breaks), and
  `game/play.cpp` makes the action button do the same. What is broken stays broken while the player is away and
  [in a saved game](../formats/engine-saves.md#what-became-of-a-segment). The simulation drops
  [the treasure](treasure.md#where-treasure-is-used) of a prop that breaks and of a container that opens, also on the
  overworld.
- On the overworld, `Simulation::add_prop` takes each placed prop that turns or breaks when its block is first loaded,
  in the state that the scene logic and the saved state have left it: on, open or in pieces. It keeps the prop when the
  block is unloaded. The block loader brings the second models and the animations of the props along with their block.
- `odl::scene::ShownProps` gives, for a level and the overworld alike, the model that each of the simulation's props
  shows now and the pose that it has taken. `odl::scene::OwnPoses` has those poses: one for all props that play the same
  animation on the same model.
- The [viewer](../viewer/levels.md) loops the animation that each prop starts in, in a level and over the overworld,
  with all props of a model in one pose.

71 kinds of 1.5C and 69 of the Steam version can be turned on like this, and 1,178 and 1,180 props of their levels are
of them.

The code here does not do these things:

- The rest pose of the records with flag `0x200000`.
- A prop of the overworld that both walks and turns: creatures would collide with it where it was placed. No prop there
  does both.
- `propanimate` for a prop that cannot be turned on: the game stops what that prop plays, and here it is left as it
  is. No script names such a prop.
- The rest of what asks for an action: events, the device that turns a prop, and the hits of traps. The viewer's keys
  stand in for them. The viewer also makes whole again what it broke, which the game never does.

## Open points

- The routines that make the prop of the record with flag `0x100000`.
- What happens to the two crates when the game shows their second model: for the call of one routine (`00483350`) it
  gives them a wide and low size, before it sets the radius to 0.
- The Steam version's routines other than the one that plays an action and the two that set the ring of a switch.
- The lever to the sewers has not been watched in the game. That it does not move is read from the routines alone.
