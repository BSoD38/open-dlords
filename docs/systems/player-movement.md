# Player movement

This page explains how a player walks, runs, jumps, falls and swims, what a player bumps into, and what a door does to
whoever is in its way. To just play the game, see [how to play](../playing.md).

Steam uses [other numbers](#the-steam-version), and the engine moves the player by the rules of the version that is
played. `odl::simulation::PlayerMovement` and [`collision.h`](../../engine/simulation/collision.h) implement this page.
The camera has [its own page](camera.md#following-the-player).

Lengths are in world units, and there are 16 to each unit of a level's files. Angles are in units of 1,024 to the full
turn. A player faces along (sin heading, 0, cos heading).

**Source:** the code of the Collector's Edition (1.5C), and the addresses belong to it.

## The commands

A key does what the game's console has it [bound to](../formats/configuration.md#commands). These are the commands that
move a player, with the keys that the game ships with:

| Command | Keys |
|---|---|
| Forward, back | W and S, Up and Down |
| Left, right | A and D, Left and Right |
| Turn to the left, to the right | Numpad 4 and 6 |
| Look up, down | Page Up and Page Down |
| Jump | Space, Numpad 0 |
| Use what is ahead, or speak to who is there | Either Shift (`00415810`, `00443640`) |
| Action: attacks whoever is ahead, or a [prop that breaks](prop-animation.md#a-prop-that-breaks) | Numpad 1 |
| Block | Numpad 3 |
| Change between the melee and the ranged weapon ([inventory.md](inventory.md#the-melee-and-the-ranged-weapon)) | Q |
| Camera nearer, farther | Delete, End; or the wheel |
| Swing the camera round the player | The mouse with Control held |

No key makes a player walk. Each press of forward sets a flag that makes the player run (`004152f0`, `00697b57`), and no
command clears the flag. So a player that goes forward runs (`00491be0`). The command of the Shift keys is named after a
run toggle, but it uses what is ahead.

Forward and back cancel each other when they are held together, and so do left and right. Two presses of forward, left
or right within 300 ms, counted from press to press, make the player [roll](#hops-flips-and-rolls) that way
(`004152f0`, `00415410`, `004154a0`).

The mouse turns the player by 0.34 units for each count to the side. It changes the player's pitch by 0.17 units for
each count up or down. These values are for the sensitivities that the game ships with
([the options](../formats/configuration.md#the-mouse), `0049d6a0`). The game spreads a count over seven frames, and each
frame gets half as much as the one before. The keys turn the player by 192 units a second and change the pitch by 128
units a second. The pitch goes from 192 units up to 224 down. A player that jumps does not turn until landing.

## Walking and running

The speeds in this table are for a player without Athletics, in units a second. Four routines work out the speeds from
the keys (`00403e70`, `00403f30`, `00404050`, `00404200`, called by `00404830`). The routine that steers a player makes
the player run and slows the player in water (`00490760`).

| | Speed |
|---|---|
| Forward | 2688 |
| Forward, running | 4704 |
| Back | 1056 |
| Sideways | 1650 |
| Sideways while going forward or back | 750 |

The speeds back and sideways alone are 960 and 1500 times a factor from the player's skill. The factor is 1.1, plus 0.1
for each level of Athletics and for the heraldry of The Acrobat, and 1.5 at the most.

A speed eases towards the speed that the keys ask for: the difference shrinks by a factor of e in a fifth of a second.
The speed starts at 480 at least, so that a player sets off at once.

With forward and sideways held together, a player goes forward at full speed and ends up some 16 degrees off straight
ahead at a walk and 9 at a run. The player's body turns a little to the side (`00404050`, `00404200`):

- by 48 units of angle while the player also goes forward,
- by 64 units the other way while the player also goes back,
- not at all while the player goes sideways alone.

The turn changes by 256 units a second (`00404830`). The turn is not part of the heading. The routine that draws a
player adds it (`0048e030`), so the camera and the direction in which the player goes stay as they are. The Steam
version [runs at 45 degrees](#the-steam-version) instead.

Going up a slope, the player covers less distance over the ground, shorter by the cosine of the slope. Going down a
slope does the same in a level, but not on the overworld. A player cannot stand on ground that is steeper than 45
degrees. The player slides down it, faster and faster over half a second, at up to 5,800 a second.

A player takes a step up of 768 or less without slowing. The player is on top of the step at once, but is drawn up to
192 lower and then catches up, so that stairs do not jolt the view.

## Idle actions

A player that stands at ease and does nothing passes the time with an action. The first one starts after two seconds,
and each further one after two to four seconds (`00490760`). The actions come from a table of two rows, `32 37 33 39`
and `38 33 32 39`. The game goes through the first row, and after each row it goes through either of the two rows at
random. It skips 37 and 38 while the player has nothing in hand. The Steam version has the same table.

Each of the five actions in these rows takes the whole body, so the action of a player who sets off replaces it at once.
Action 34, which the [action table](../formats/tables/action-table.md) plays over the body, is not in the rows.

## Jumps and falls

A jump from a walk or from standing rises by 2560 a second and goes forward at 2688, even if the player stood still. A
jump from a run rises by 3200 a second and goes forward at 6350. The drop starts together with the jump:

```
drop after t seconds = C × 4/3 × t³
```

`C` is 3277 for a jump, 2662 for a jump from a run, and 12288 for a fall without a jump. A jump is therefore 750 units
high, or 1170 from a run. While the player rises, the speed eases towards the speed of the jump. After that it eases
towards nothing. If the head hits something, the jump ends and a fall begins.

With the status Levitation a fall without a jump has a `C` of 5325, so it is less than half as fast (`005419f0`). A jump
keeps its own `C`. [Force areas](force-areas.md) carry a player, throw a player and change how a player falls in them.

A player can jump from the ground and from up to 256 above it. In the air the player steps up onto anything that is no
more than 384 above their feet.

A player shows that they are falling, with action 158, once the fall is deeper than 1536, also out of a jump. The depth
counts from the highest point. A landing plays an action of its own, a harder one after a fall of more than 2048. A fall
of 4096 or more [costs hit points](statuses.md#falls).

## Hops, flips and rolls

A jump goes ahead while forward is held, and also while no key is held. With another key held, the jump is a different
move, which takes a level of Athletics. A player without that level does not jump at all (`004043b0`, `005419f0`):

| Held | Level | Move | Rises by | `C` | Speed that it eases towards while it rises | Action |
|---|---|---|---|---|---|---|
| Left or right | 1 | Hops to that side | 512 a second | 1638 | 9000 | 128, 129 |
| Back | 4 | Flips backwards | 5120 a second | 4096 | 3840 | 133 |

A hop is some 95 units high and 1,400 long, and a flip is 1,900 high. The speed of a hop eases by a factor of e in 0.29
seconds while the player rises, and in a tenth of a second after that. The speed of a flip eases as in any jump. A hop
ends without the action of a landing.

**A roll** takes two quick presses of a key. Forward needs Athletics 2 (action 130), and a side needs Athletics 3 (131
to the left, 132 to the right; `00404830`). A roll lasts a second. It ends at once when the player gets slower than 150
a second, as at a wall (`00490760`). A roll forward goes at the speed of a walk, or of a run while forward is held. A
roll to a side goes at 2250. The speed eases by a factor of e in a tenth of a second, and keeps easing like this for a
fifth of a second after the roll. The player can turn during a roll, but cannot jump.

A player cannot raise a guard in a jump, in a roll or on a ledge (`00443a40`). A player cannot start an attack in a roll
or on a ledge, but can start one [in a jump](combat/swings.md#the-combos-of-a-player) (`00443af0`). A player who rolls
or hangs on a ledge is not pushed and does not stagger, but can be hit as usual.

## Ledges

In a level, a player climbs a ledge by jumping at it (`00541140`). When a wall stops a jump ahead, the game looks for a
ledge. It looks up to 256 above the player's head, or as high as the ceiling allows. From that height the way ahead has
to be free for 768 units, and the ground under the end of that way is the ledge. The player will stand 192 beyond the
edge. A player does not climb to a place that is no more than 1280 above the ground under the player. No skill is
needed.

Then the climb goes like this (`0048ffa0`):

1. While the hands are below the ledge, the player rises by 3200 a second, less the pull of a drop with a `C` of 1434
   that counts from the start of the jump. When the pull wins, the player lets go.
2. Action 29 plays, for 1.87 seconds. The body is drawn where the player will stand, but lower by the height of a bone
   in its pose, so that this bone stays at the ledge. The bone is the left hand for 1.2 seconds, then the right shin
   until 1.4 seconds, and then the toes of the left foot.
3. The feet, which the camera follows, move up from 0.53 seconds on.

The player can neither turn nor steer during the climb. A player that dies falls.

A swimmer at the surface climbs onto a bank the same way, by swimming at it and jumping.

## Ladders

A ladder is one prop, or two with one above the other. The props have flag `0x1000` in the
[table of props](../formats/tables/data-tables.md). There are 22 of them, and
[a table](../formats/tables/scene-tables.md) in the executable says for each where a player's feet are at its bottom, at
its top, and beside the top, where the player leaves it. A prop that has the flag but no row in that table cannot be
climbed.

A player gets onto a ladder with the key that uses what is ahead (`00439500`, Steam `00445e70`). The player has to be
close to the line of the ladder, or to the place beside the top when the player is that high. Close means within the
radius of the player's body, that of the prop and 128. The player may be up to 512 above the top, and up to the player's
height plus 512 below the bottom. The player goes down when their head is above the top, and up otherwise.

Then the climb goes like this (`0048fb00`, Steam `004aeeb0`). It plays action 80 both up and down.

1. The player goes to the line of the ladder at the speed of a walk, 2688, or 3072 in the Steam version, and turns to
   the ladder.
2. The player climbs at 2560 a second.
3. At the top the player goes on to the place beside it at the speed of a walk.

The key turns the player round on the way. Back, left or right lets go of the ladder wherever the body has room, and the
player falls. A player on a ladder cannot raise a guard, but can start attacks as on the ground, and a stagger does not
stop the climb. The height of a later fall does not count the part that the player climbed.

## In water

Nobody runs in water. With their feet in water, a player goes forward at 2688, the speed of a walk, and plays action 100
of the [action table](../formats/tables/action-table.md) while moving. The player jumps as from a walk (`00490760`,
`0048f570`). Going back and to the side works as on land.

A player swims where the water comes up to 0.8 of the player's height (`005419f0`, Steam `00575b10`):

- The speeds are 0.66 of the speeds of a player that does not run.
- The player goes up or down with the pitch: by the forward speed times the pitch over 256.
- While the top of the player is above the surface, the player also rises by 1500 a second until 0.8 of the player is
  under water. So the player stays at the surface while looking ahead, and dives only when looking more than 143 units
  down, which is 50 degrees.
- A player that is completely under water does not float up, and sinks by 500 a second only while not moving.
- A jump lifts the player by 3072 a second, and this speed shrinks by a factor of e in half a second.

**Under water the body leans towards where the player looks** (`00490760`, Steam `004af370`). It does so only while
forward is held, the whole body is under the surface, and the player neither attacks, shoots nor casts. The body leans
forward by the pitch plus 64 units, from 0 to 256 units (248 in the Steam version), because the swimming animation
climbs by itself. The lean changes by 256 units a second. An attack, a shot or a cast ends the lean, and during one the
lean changes by 768 units a second. The body turns about its feet, which would move the head. So the body is also drawn
farther back and higher, each by its height times the lean over 256, and the head stays in place.

For the game, lava is a leaf of contents −5, and [no level has one](../formats/level.md#leaf). Lava holds a player up:
the player stands 16 above the surface. The routines that check for such a leaf do these things, and none of them hurts:

- hold the body up and stop its fall (`005419f0`),
- mark the body as being in a liquid (`0048f570`),
- give the player a sound of its own (`00490760`).

A creature that lava holds up is drawn lower by half of its height, and it eases down to that depth (`00497f80`,
`0049a4a0`; the draw routine `0048e030` adds the number to the creature's height).

The lava of `dungc193` and `KhadsChamber34` is water to the game. The first has two pools that are 384 and 768 units
deep, and the second has two of 1,024 and 1,536. A player wades or swims in this lava and hears the sound of water.
Nothing was found that hurts a player for being in it:

- no area of the segment lies over a pool,
- no object is placed in or near a pool,
- no trigger of the segment runs an event that does damage.

So this lava does only what any water does. A player whose head is under and who has no breath left loses hit points
every four seconds (`00496ac0`).

In the Steam version this lava is water too. The level files are the same byte for byte as in the Collector's Edition,
and so are the five scene tables of segment 50, which has both levels. The Steam routines check for a leaf of lava in
the same places and do the same things there:

- `00575b10` holds the body up,
- `004a6940` and `004a6b20` say what liquid a creature is in,
- `004af370` picks the player's sound,
- `004b1470` and `004b3ab0` ease the creature lower,
- `004ac530` handles the breath under water.

The numbers are the same but one, in the last of these routines: the position of the head goes by the lean of the
player's body over 248, not over 256, as [the pitch](#the-steam-version) reaches 248 there.

## Collisions

Each frame the game moves every body by its speed and then checks where the body is allowed to be (`00542dd0`):

- **Walls.** In a level the game checks two lines along the way, one from the feet and one from the top of the head
  (`00416170`, `00406e90`). Where the first of them meets a wall, the body slides along the wall, against up to six
  planes in one step. So something that sticks out between the feet and the head, or is narrower than the body, does not
  stop the body. A shoulder also goes into a wall when the middle of the body walks along it.
- **Props and creatures.** They have the solid shapes that [creatures](creature-behaviour.md#collisions) collide with. A
  body that is inside one is pushed out to the side: the body that moves is the one that gives way.
- **The overworld** has the ground instead of walls, and the player stays 256 away from its edge.

## Doors

An event moves a door a little each frame (`0045ae10`). Before each move, the game checks who would be inside the door
(`00452400`, `0050be50`):

- A door that **slides** carries along whoever stands on it, like a lift. Somebody stands on a door when the door is no
  more than 4 level units below their feet. The door also pushes whoever is in its way. When there is no room to push
  somebody into, the door does not move: it has crushed them. It goes all the way back, and then comes again, for as
  long as they stand there.
- A door that **rotates** waits until its way is clear.

Being crushed costs hit points, at most once in half a second (`00497f80`). The damage is a roll of one die of five
sides, plus 1. Six doors of one level do more: three dice of six sides, plus 12. These are doors 36 to 41 of `dungc193`,
which three triggers drive while a creature is in one area. The queue marks these doors (`0045ae10`), and `004523b0`
reads the mark. A creature that was placed with another option of its record loses 1000. It was not settled which
records have this option. Crushing applies to creatures and the player alike.

For what a creature does when it is hurt, and when it dies, see [creature behaviour](creature-behaviour.md#damage-and-death).

## What this engine does

`odl::simulation::PlayerMovement` moves the player character according to what the player asks for, which is a
`Steering`. `odl::simulation::PlayerCharacter` is a player character together with the animations it plays.
`odl::simulation::Simulation` has one of these characters as the lead: it steers that character, moves the doors
according to who is in the way, and makes creatures notice the character. A level and the overworld work the same way.

The movement works by elapsed time, not by frames, in steps of a sixtieth of a second at most. So a jump goes equally
far at any frame rate, and the mouse turns the player at once. As in the game, a frame counts for 100 ms at most, so
that a pause of the program does not move anybody far.

On the overworld only a prop can be in the way of a head. A jump ends under a prop that is over the middle of the
player, within the height that the player would rise in that step. A push out of a prop does not take a player across a
wall, unless the player was inside that wall by more than half their radius, as under a gate that came down on them. So
a jump under a vault does not put the player behind the wall that the vault stands on.

Not as in the game:

- A roll begins only on the ground. In the game one also begins in the air and in the water.
- A roll to a side goes at 2250 whatever else is held. In the game it goes at 750 while forward or back is held, because
  the factor for a step to the side applies to it.
- A roll or a hop that sets off against the direction in which the player was going loses the old speed at once. In the
  game the two speeds add up, and the roll is over when they cancel each other.
- In the Collector's Edition no roll starts behind a raised guard, just as no jump does. In the game the player slides
  along in this case and still looks as if in the guard.
- The end of a flip backwards does not look like a fall. In the game it does for the last 370 units, because the way
  down is that deep.
- The player loses hit points to [the attacks of creatures](combat/engine.md), to [water](statuses.md#under-water)
  without breath, to a [fall](statuses.md#falls) and to a door that crushes the player. A player that is hit staggers
  for as long as a creature would, and stands still meanwhile. A player without hit points dies and stays where they
  fell, and no creature pays attention to them any more. An attack [pushes](combat/damage.md#knockback) the player, on
  top of the player's own movement.
- The player [swings](combat/engine.md) the weapon of their kit, or their fists, at what is ahead, and the swing plays
  over what the legs do. The player holds the [guard](combat/swings.md#the-guard) up and stands as in a fight by the
  rule of each version.
- The player stands and swings in the weapon stance of the weapon that they have when the scene is made, and is
  [dressed](monsters-and-items.md#what-a-player-wears-and-holds) in what they wear then. A player with empty hands never
  passes the time with actions 37 and 38.
- On a [ladder](#ladders) going down, the player stops at the first floor. The player climbs on down to a floor that is
  below the lower end of the ladder, if it is within the player's height. Without this, the player would fall 800 units
  from some ladders of the overworld. At the top the player steps off onto the floor that is there.
- Forward lets go of a ladder only beside its top. In the game forward also lets go on the way to the ladder, so a
  player who still holds the key does not get on.
- A status that holds the player stops the player on a ladder until the status ends. A ceiling or a closed hatch stops
  the player as well.
- A game saved on a ladder starts with the player in the air there, and the player falls.
- The way to a ledge is checked with the collision hull alone, where the game uses lines without a width for a part of
  the way. The player does not climb where the ceiling over the ledge is too low to stand, where the ledge is steeper
  than 45 degrees, or where a creature or a prop is in the place where the player would stand.
- A player that stands before a ledge that is less than some 1,430 above the ground climbs it. The game waits until the
  hands have come down to the ledge, and in this case the player lands before that happens.
- The feet go up first and then onto the ledge, by elapsed time and not by frames, so that they are never in the wall. A
  player that lets go falls from where their feet are.
- On the overworld, where nobody climbs, a jump in the water takes the player straight onto a bank that is no higher
  than the jump goes.
- Somebody that a door pushes does not push others.
- With the setting `run_diagonally` of [`settings.json`](../formats/configuration.md#what-this-engine-does), forward
  and a sideways key together run at 45 degrees, as in [the Steam version](#the-steam-version):
  - Each of the two speeds is 0.7071 × 0.9 of the forward speed, so a run is at 4234 in place of 4704.
  - The body turns by 128 units, at 8 times the remaining turn a second and at 256 at the least.

  Nothing else changes with this setting. A player that only steps to the side, one that goes back, with or without a
  sideways key, and one that jumps move as in the Collector's Edition and turn their bodies as it does. The setting is
  off unless the player turns it on. A player of the Steam version moves at 45 degrees without it.
- Under water the shift back and up follows the lean, where the game eases each of the two by itself. The lean ends at
  256 units a second in every case, and the camera does not look at the shifted body but at the place where the body
  would be if it were upright.
- With the setting `tilt_under_water` of `settings.json` the body also leans towards where the player looks while it
  hovers, attacks, shoots or casts under water: by the pitch itself, up as well as down. This does not change whom an
  attack reaches. The setting is off unless the player turns it on, and applies to whichever version is played.
- The option `--doors-give-up` makes a door that crushed somebody go back and stay there. Without the option, whoever is
  stuck in a doorway is crushed until they die, as in the game.

A player that falls out of a level, through a crack between two of its walls, is put back where they last stood after
65,536 units.

A player with the status Levitation falls by the `C` of the [movement rules](rulesets.md) that are played. The
[force areas](force-areas.md#what-this-engine-does) act on the player in every update, before the player moves.

## Going from level to level

The [events](scene-logic.md#moving-to-another-place) take the player from level to level, into another segment, and to the
overworld and back. The event starts when the player uses the door of an inn, or walks into an area. The player arrives
where the event says, on the ground there, and faces the same way as before.

The game loads all levels of a segment together. This program loads a level when the player first comes to it, and keeps
it until the player leaves the segment. Not as in the game:

- Nothing happens in the levels of the segment that the player is not on.
- When an event leads to a level that cannot be loaded, the program reports it, and the player stays.

The program keeps [what became of a segment](../formats/engine-saves.md#what-became-of-a-segment) when the player leaves
it, and restores it when the player comes back: who is dead, which doors, gates and containers are open, and which
triggers have fired. No time passes there in between. The game keeps the same state
[in a file](../formats/saved-games.md#the-state-of-a-segment).

## The Steam version

These Steam routines were compared with the routines of this page:

- the one that works out the speeds from the keys (`00406ba0`, with `00405b90`, `00405d50`, `00405f00`, `004061c0`,
  `004069b0`, `00406a50`),
- the one that steers a player (`004af370`),
- the one that moves a body (`00576cb0`),
- the one of the falls and the jumps (`00575b10`),
- the slide on steep ground (`00574da0`).

They are built the same way. The slide on steep ground and the move of a body also do the same. The numbers differ:

| | Collector's Edition | Steam |
|---|---|---|
| Forward | 2688 | 3072, plus 2.5% for each level of Athletics and 10% for The Acrobat, 35% at the most. With a sideways key held, 0.7071 × 0.9 of it |
| Running | 1.75 times that, 4704 | 1.685 times, 5176 |
| Back | 1056 | 1600 × 0.9 times the [factor of the skill](#walking-and-running), which is 1584, and 0.7071 of that with a sideways key held |
| Sideways | 1650, and 750 while going forward or back | 3072 times the factor of the skill, which is 3379. While going forward, 0.7071 × 0.9 of the forward speed, which is 1955; while going back, 1700 × 0.7071 × 0.9, which is 1082 |
| The body turns towards the side | By 48 units while going forward, by 64 the other way while going back, not at all when going sideways alone; 256 units a second | By 128 units while going forward, by 128 the other way while going back, by 256 when going sideways alone; at 8 times the remaining turn a second, and 256 a second at the least |
| A speed eases by a factor of e in | A fifth of a second | An eighth of a second while the key is held, a sixteenth once it is let go |
| Turning by the keys | Eases towards 192 a second | 400 a second, at once |
| The pitch | From 192 up to 224 down | 248 either way |
| The pitch on arriving | 60 | 45. When a player that stands sets off ahead (`0041ac10`), the pitch eases back to this value for half a second. A command of its own does the same (`0041aed0`). One setting of the camera is the exception |
| In water | 0.66 of the speeds | 0.85 |
| `C` of a jump | 3277 | 3072 |
| `C` of a jump from a run | 2662 | 2662 |
| `C` of a jump back | 4096 | 3481 |
| `C` of a fall | 12288 | 8192 in a level, and 2048 on the overworld |
| `C` of a fall with Levitation | 5325 | 2662 in a level and on the overworld alike, which on the overworld is faster than a fall without the spell |
| A jump without a key | Goes ahead at 2688 | Goes straight up |
| A jump to the side | A hop that rises by 512 a second and takes Athletics 1 | A jump like one from a run: it rises by 3200, goes to the side at 2765, or 4659 at a run, and takes no skill. The body is turned to that side as it is on foot |
| A flip backwards | Goes at 3840 and takes Athletics 4 | Goes at 5760 and takes Athletics 5 (`004064b0`) |
| Jumping from above the ground | Up to 256 | Up to 384 |
| A roll ahead takes | Athletics 2 | Athletics 3 |
| A roll to the side | Goes at 2250 and takes Athletics 3 | Goes at 2550 and takes Athletics 2 |
| The speed of a roll eases by a factor of e in | A tenth of a second | An eighth |
| `C` of the pull while the hands rise to a ledge | 1434 | 358 (`004a6ee0`) |
| How far the hands may be over a ledge before it is climbed | 128 | 64 |

Nobody runs in water in the Steam version either (`004af370`, `004a6940`). A player that goes sideways in shallow water
plays action 100 there too, where the Collector's Edition has the player step as on land.

These things are the same in both versions:

- the rises of 2560, 3200 and 5120 a second,
- the speed of a jump from a run, 1.35 times the speed of the run,
- the sinking of 500,
- the 512, 1536 and 2048 of a fall,
- the times of the climb onto a ledge,
- the heights of a step,
- the test of the walls and the slide down steep ground.

The Steam version counts the time in the air in seconds, where the Collector's Edition counts it twice as fast. So the
Steam routine holds other numbers for the same `C`. In the routine of the speeds, the Steam version also takes a player
up to a creature that the player is told to go to, and eases the camera.

**The Steam version runs to the side, where the Collector's Edition steps.** With forward and a sideways key held, a
Steam player goes forward and sideways at the same speed, 1955 each. That is 45 degrees off straight ahead at 0.9 of the
forward speed, and the body is turned by those 45 degrees (`00405b90`, `00405f00`, `004061c0`). With a sideways key
alone, the player goes sideways faster than forward, with the body turned a quarter of a turn. As in the Collector's
Edition, the turn is not part of the heading: the routine that draws a player adds it (`004a5710`), and `00406ba0` eases
it. The legs play the action of a run when going to the side too, also with a sideways key alone (`004af370`).

In the Steam version the leg animations have rates of their own: a run plays 1.35 times as fast, 0.9 of that at 45
degrees, and a step back 1.65 times as fast.

**In the Steam version, what a player wears changes the player's pace** (`0041e760`). This applies on foot, in a jump
and in a roll, and the rate of the leg animations changes with it. The pace is

```
1 − 0.1 × max(weight − Strength / 40, 0) + 0.1 × skill
```

and at least 0.75 and at most 1.35.

- `weight` is the average over the pieces of armour. A piece counts 0.5, plus 0 for cloth up to 4 for plate, by the
  skill that it asks for.
- `skill` is the average, over the pieces, of the player's level in the skill of the piece, or in the skill of a heavier
  kind of armour when that level is higher, less the grade of the piece. The grade counts as 1 at the least.

The pace of the status Quickened replaces this pace.

In the engine, a player that goes at 45 degrees gets the Athletics bonus in both speeds. In the game the bonus is in the
forward speed alone, so a skilled player goes a little further ahead than to the side. In the engine the pitch also does
not ease back when a player sets off.

## Open points

- Whether the Steam version has the same slope of the overworld, and the same depth of water where a
  player starts to swim.
- Which creatures lose 1000 to a door.
- What else Levitation does. In water a levitating player rises by 500 a second until their feet are just under the
  surface, unless the player dives, and on foot the player hovers with other actions than those of walking (`00490760`,
  `005419f0`). The engine has the slower fall, takes the cost of the fall away, and does nothing else.
