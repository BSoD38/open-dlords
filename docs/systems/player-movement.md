# How the player gets about

How a player character walks, runs, jumps, falls and swims, what it collides with, and what
a door does to those in its way. Read in the executable of the Collector's Edition (1.5C);
addresses are its own. The Steam release moves a player by [other
numbers](#the-steam-release), and the engine has a player go by those of the release that is played.

Lengths are in world units, 16 to a unit of a level's files, and angles in units of 1024 to
the full turn. A player faces along (sin heading, 0, cos heading).

- `odl::simulation::PlayerMovement` and [`collision.h`](../../engine/simulation/collision.h)
  follow this page, and the [game](#the-game-program) is played with them.
- [The camera](camera.md#following-the-player) has a page of its own.

## The commands

A key does what the game's console has it [bound to](../formats/configuration.md#commands).
These are the commands that move a player, with the keys the game ships with:

| Command | Keys |
|---|---|
| Forward, back | W and S, Up and Down |
| Left, right | A and D, Left and Right |
| Turn to the left, to the right | Numpad 4 and 6 |
| Look up, down | Page Up and Page Down |
| Jump | Space, Numpad 0 |
| Use what is ahead, or speak to who is there | Either Shift (`00415810`, `00443640`) |
| Action: strikes at who is ahead, or at a [prop that breaks](prop-animation.md#a-prop-that-breaks) | Numpad 1 |
| Block | Numpad 3 |
| Change between the melee and the ranged weapon ([inventory.md](inventory.md#the-melee-and-the-ranged-weapon)) | Q |
| Camera nearer, farther | Delete, End; or the wheel |
| Swing the camera round the player | The mouse with Control held |

No key has a player walk. Each press of forward sets the flag that has it run (`004152f0`,
`00697b57`) and no command clears it, so a player that goes forward runs (`00491be0`). The
command of the Shift keys is named after a run toggle and uses what is ahead.

Forward and back held together cancel each other, and so do left and right. Two presses of
forward, left or right within 300 ms, from press to press, have the player
[roll](#the-moves-of-athletics) that way (`004152f0`, `00415410`, `004154a0`).

The mouse turns the player by 0.34 units for each count to the side, and its pitch by 0.17 for each
count up or down, at the sensitivities the game ships with ([the
options](../formats/configuration.md#the-mouse), `0049d6a0`). The game spreads a count over seven
frames, half as much in each as in the one before. The keys turn it by 192 units a second, and its
pitch by 128. The pitch goes from 192 units up to 224 down. A player that jumps does not turn until
it lands.

## On foot

The speeds are of one without Athletics, in units a second. Four routines make them
of the keys (`00403e70`, `00403f30`, `00404050`, `00404200`, called by `00404830`), and the
routine that steers a player has it run and slows it in water (`00490760`):

| | Speed |
|---|---|
| Forward | 2688 |
| Forward, running | 4704 |
| Back | 1056 |
| Sideways | 1650 |
| Sideways while going forward or back | 750 |

Back, and sideways alone, are 960 and 1500 times a factor of the player's skill: 1.1, and 0.1 more
for each level of Athletics and for the heraldry of The Acrobat, 1.5 at the most.

A speed eases towards the one that is asked for: the difference shrinks by a factor of e in a
fifth of a second. It starts at 480 at least, so that a player sets off at once.

Forward and sideways together take a player some 16 degrees off straight ahead at a walk and
9 at a run, as it goes forward at its whole speed. Its body turns a little that way: by 48
units of angle while it also goes forward, by 64 the other way while it also goes back, and
not at all while it goes sideways alone (`00404050`, `00404200`). The turn changes by 256
units a second (`00404830`). It is not in the heading: the routine that draws a player adds
it there (`0048e030`), and the camera and the way that the player goes stay as they are. The
Steam release [runs at 45 degrees](#the-steam-release) instead.

Going up a slope the way over the ground is shorter by the cosine of the slope. Going down it
is so in a level, and not on the overworld. Ground steeper than 45 degrees does not hold a
player, who slides down it, faster and faster over half a second, up to 5,800 a second.

A step up of 768 or less is taken without slowing. The player is there at once, and is drawn
up to 192 lower and catches up, so that stairs do not jolt it.

## At rest

A player that stands at ease and does nothing passes the time with an action, the first after
two seconds and each further one after two to four (`00490760`). The actions come from a table
of two rows, `32 37 33 39` and `38 33 32 39`: it goes through the first row, and after each
row through either of the two at random. It passes over 37 and 38 while it has nothing in its
hand. The Steam release has the same table.

Each of the five takes the whole body, so the action that the player sets off with takes its
place at once. Action 34, which the [action table](../formats/action-table.md) plays over the
body, is not among them.

## Jumps and falls

A player that walks or stands rises by 2560 a second and goes forward at 2688, even one that
stood. One that runs rises by 3200 and goes forward at 6350. The drop sets in with the jump:

```
drop after t seconds = C × 4/3 × t³
```

with `C` 3277 for a jump, 2662 for one from a run, and 12288 for a fall without a jump. A
jump is therefore 750 units high, or 1170 from a run. While it rises, the player's speed
eases towards that of the jump; after that, towards nothing. A head that meets something ends
the jump, and a fall begins.

A player can jump from the ground and from up to 256 above it. In the air it steps up onto
what is no more than 384 over its feet.

A fall looks like one, action 158's, once it is deeper than 1536, also out of a jump. It counts from
the highest point. A landing plays an action of its own, a harder one after more than 2048, and
from 4096 on it [costs hit points](statuses.md#falls).

## The moves of Athletics

A jump goes ahead while forward is held, and also while no key is. With another key held it is
another move, which takes a level of Athletics. Without that level the player does not jump at all
(`004043b0`, `005419f0`):

| Held | Level | Move | Rises by | `C` | Speed that it eases towards while it rises | Action |
|---|---|---|---|---|---|---|
| Left or right | 1 | Hops to that side | 512 a second | 1638 | 9000 | 128, 129 |
| Back | 4 | Flips backwards | 5120 a second | 4096 | 3840 | 133 |

A hop is some 95 units high and 1,400 long, and a flip 1,900 high. The speed of a hop eases by a
factor of e in 0.29 seconds while it rises and in a tenth after that; that of a flip is eased as in
any jump. A hop ends without the action of a landing.

**A roll** takes two quick presses of a key and Athletics 2 for forward (action 130), or 3 for a side
(131 to the left, 132 to the right; `00404830`). It lasts a second, and is over at once when the
player gets slower than 150 a second, as at a wall (`00490760`). Forward it goes at the speed of a
walk, or of a run while forward is held, and to a side at 2250. The speed eases by a factor of e in a
tenth of a second, and goes on so for a fifth after the roll. The player can turn meanwhile, but not
jump.

No guard goes up in a jump, in a roll or on a ledge (`00443a40`). No attack starts in a roll or on a
ledge, but one does [in a jump](combat.md#an-attack) (`00443af0`). Who rolls or hangs on a ledge is
not pushed and does not stagger, but is hit as ever.

## Ledges

In a level a player climbs a ledge that it jumps at (`00541140`). In a jump ahead that a wall
stops the game looks for the ledge up to 256 over the player's head, or as high as the ceiling lets
it: from there the way ahead has to be free for 768 units, and the ground under the end of it is the
ledge. The player will stand 192 beyond the edge. A place that is no more than 1280 over the ground
under the player is not climbed. No skill is asked for.

Then the climb (`0048ffa0`):

1. While the hands are under the ledge the player rises by 3200 a second, less the pull of a drop
   with a `C` of 1434 that counts from the start of the jump. When that wins, the player lets go.
2. Action 29 plays, for 1.87 seconds. The body is drawn where the player will stand, lower by the
   height of a bone in its pose, so that this bone stays at the ledge: the left hand for 1.2 seconds,
   the right shin until 1.4, and then the toes of the left foot.
3. The feet, which the camera follows, come after from 0.53 seconds on.

It neither turns nor steers meanwhile. One that dies falls.

A swimmer at the surface climbs onto a bank the same way, when it swims at it and jumps.

## Ladders

A ladder is one prop or two, one over the other, with flag `0x1000` in the [table of
props](../formats/data-tables.md). [A table](../formats/scene-tables.md) in the executable says for
each of the 22 where a player's feet are at its bottom, at its top, and beside the top, where the
player leaves it. A prop with the flag and without a row there cannot be climbed.

The key that uses what is ahead gets the player onto it (`00439500`, Steam `00445e70`). The player has
to be within the radius of its body, that of the prop and 128 of the line of the ladder, or of the
place beside the top when it is that high. It may be up to 512 over the top, and 512 more than its
height under the bottom. It goes down when its head is over the top, and up otherwise.

Then the climb (`0048fb00`, Steam `004aeeb0`), which plays action 80 both ways:

1. The player goes to the line of the ladder at the speed of a walk, 2688, or 3072 in the Steam
   release, and turns to the ladder.
2. It climbs at 2560 a second.
3. At the top it goes on to the place beside it at the speed of a walk.

The key turns it round on the way. Back, left or right lets go wherever the body has room, and the
player falls. No guard goes up on a ladder, but attacks start there as on the ground, and a stagger
does not stop the climb. A fall does not count from it while the player climbs.

## In water

Nobody runs in water. With its feet in it a player goes forward at 2688, the speed of a walk,
plays action 100 of the [action table](../formats/action-table.md) while it does, and jumps as
from a walk (`00490760`, `0048f570`). Back and to the side it goes as on land.

A player swims where the water comes up to 0.8 of its height, at 0.66 of the speeds of one that
does not run, and goes up or down with its pitch: by its speed forward times the pitch over
256. As long as its top is over the surface it also rises by 1500 a second until 0.8 of it is
under (`005419f0`, Steam `00575b10`). So it stays at the surface while it looks ahead, and goes
under only when it looks more than 143 units down, which is 50 degrees. With all of it under
water nothing lifts it, and it sinks by 500 a second only while it does not move. A jump lifts
it by 3072 a second, which shrinks by a factor of e in half a second.

**Under water the body leans to where the player looks** (`00490760`, Steam `004af370`), but only
while forward is held, all of it is under the surface, and it neither strikes, shoots nor casts.
It leans forward by its pitch and 64 more, from 0 to 256 units (248 in the Steam release), as the
animation of swimming climbs by itself. The lean changes by 256 units a second, and by 768 during
an attack, a shot or a cast, which end it. The body turns about its feet, so it is drawn farther
back and higher, each by its height times the lean over 256, which keeps its head in place.

Lava holds a player up: it stands 16 over the surface. Lava is a leaf of contents −5 for the
game, and [no level has one](../formats/level.md#leaf). The routines that ask for such a
leaf hold the body up and stop its fall (`005419f0`), mark it as in a liquid (`0048f570`)
and give the player a sound of its own (`00490760`); none of them hurts. A creature that
lava holds up is drawn lower by half of its height, which it eases down to (`00497f80`,
`0049a4a0`; the draw routine `0048e030` adds the number to its height).

The lava of `dungc193` and `KhadsChamber34` is water to the game: two pools 384 and 768
units deep in the first, and two of 1,024 and 1,536 in the second. A player wades or swims in it and hears the sound of water. Nothing was found that hurts a player for
being in it: no area of the segment lies over a pool, no object is placed in or near one,
and no trigger of the segment runs an event that does damage. What is left is what any
water does. A player whose head is under and whose breath is gone loses hit points every
four seconds (`00496ac0`).

In the Steam release that lava is water too. Its level files are those of the Collector's Edition
byte for byte, and so are the five scene tables of segment 50, which has both levels. Its routines
ask for a leaf of lava in the same places and do the same there, with the same numbers but one:
`00575b10` holds the body up, `004a6940` and `004a6b20` say what liquid a creature is in, `004af370`
picks the player's sound, `004b1470` and `004b3ab0` ease the creature lower, and `004ac530` is the
breath under water. The last differs in one number: where the head is goes by the lean of the
player's body over 248, not over 256, as [its pitch](#the-steam-release) reaches 248.

## Collisions

Each frame the game moves every body by its speed and then sees where it may be
(`00542dd0`):

- **Walls.** In a level two lines go along the way, one from the feet and one from the top of
  the head (`00416170`, `00406e90`). Where the first of them meets a wall the body slides on
  along it, up to six planes to a step. So what sticks out between the feet and the head, or
  is narrower than the body, does not stop it, and a shoulder goes into a wall that the
  middle walks along.
- **Props and creatures.** They have the solids that
  [creatures](creature-behaviour.md#collisions) collide with. A body that is in one is pushed
  out to the side: it is the one that moves that gives way.
- **The overworld** has the ground instead of walls, and the player stays 256 from its edge.

## Doors

An event moves a door a little each frame (`0045ae10`), and before each move the game looks
who would be in it (`00452400`, `0050be50`):

- A door that **slides** takes along who stands on it, as a lift, which is one with the door
  no more than 4 level units under the feet, and pushes who is in its way. When there is no room to push somebody into, the door does not move: it has crushed
  them. It goes all the way back, and then comes again, for as long as they stand there.
- A door that **rotates** waits until its way is clear.

Being crushed costs hit points, once in half a second at most (`00497f80`): a roll of one die of
five sides, plus 1. Six doors of one level take three dice of six sides, plus 12: doors 36 to 41 of
`dungc193`, which three triggers drive while a creature is in one area (the queue marks them,
`0045ae10`, and `004523b0` reads the mark). A creature that was placed with another option of its
record loses 1000; which records have it was not settled. It goes for creatures and the player
alike.

What a creature does when it is hurt, and dies, is in
[creature-behaviour.md](creature-behaviour.md#hurt).

## What the code here does

`odl::simulation::PlayerMovement` moves the player character by what the player asks for,
which is a `Steering`. `odl::simulation::PlayerCharacter` is one with the animations it plays,
and `odl::simulation::Simulation` has one of them lead: it steers it, moves the doors with
regard to who is in the way, and has creatures notice it. The same goes for a level and the
overworld.

It goes by the time, not by the frame, in steps of a sixtieth of a second at most. So a jump
goes equally far at any frame rate, and the mouse turns the player at once. A frame counts
for 100 ms at most, as in the game, so that a pause of the program moves nobody far.

On the overworld a prop is all that a head can meet: a jump ends under one that is over the
middle of the player, within what it would rise in that step. A push out of a prop does not
take a player across a wall, unless it was inside that wall by more than half its radius, as
under a gate that came down on it. So a jump under a vault does not put it behind the wall
that the vault stands on.

Not as in the game:

- A roll begins only on the ground. In the game one also begins in the air and in the water.
- A roll to a side goes at 2250 whatever else is held. In the game it goes at 750 while forward or
  back is held, as the factor of a step aside counts for it.
- A roll or a hop that sets off against the way that the player went loses the old speed at once. In
  the game the two speeds add up, and the roll is over when they cancel each other.
- In the Collector's Edition no roll starts behind a raised guard, as no jump does. In the game the
  player slides along there and still looks as in its guard.
- The end of a flip backwards does not look like a fall. In the game it does for the last 370 units,
  as the way down is that deep.
- It loses hit points to [the attacks of creatures](combat.md#what-the-code-here-does), to
  [water](statuses.md#under-water) without breath, to a [fall](statuses.md#falls) and to a door
  that crushes it. One that is struck staggers for as long as a creature would, and stands
  meanwhile. Without hit points it dies and stays where it fell, and no creature minds it any more.
  An attack [pushes](combat.md#the-push) it, on top of where it goes.
- It [swings](combat.md#what-the-code-here-does) the weapon of its kit, or its fists, at what
  is ahead, and plays that over what its legs do. It holds its [guard](combat.md#an-attack)
  up and stands as in a fight by the rule of each release.
- It stands and swings in the weapon stance of the weapon that it has when the scene is
  made, and is [dressed](monsters-and-items.md#what-a-player-wears-and-holds) in what it
  wears then. One with empty hands never passes the time with actions 37 and 38.
- On a [ladder](#ladders) going down, the player stops at the first floor, and climbs on down to
  one that is within its height under the lower end. From some ladders of the overworld it would fall
  800 units otherwise. At the top it steps off onto the floor that is there.
- Forward lets go of a ladder only beside its top. In the game it does so on the way to the ladder too,
  so that a player who still holds the key does not get on.
- A status that holds the player stops it on a ladder until the status ends. A ceiling or a closed
  hatch stops it as well.
- A game saved on a ladder starts with the player in the air there, and it falls.
- The way to a ledge is looked for with the collision hull alone, where the game has lines without a
  width for a part of it. The player does not climb where the ceiling over the ledge is too low to
  stand, where the ledge is steeper than 45 degrees, or where a creature or a prop is in its place.
- A ledge that is less than some 1,430 over the ground is climbed by a player that stands before it.
  The game waits until the hands have come down to the ledge, and there the player lands before.
- The feet go up first and then onto the ledge, by the time and not by the frame, so that they are
  never in the wall. One that lets go falls from where they are.
- On the overworld, where nobody climbs, a jump in the water takes the player straight onto a bank
  that is no higher than the jump goes.
- Somebody whom a door pushes does not push others.
- With the setting `run_diagonally` of
  [`settings.json`](../formats/configuration.md#what-the-code-here-does) forward and a sideways key
  together run at 45 degrees, as in [the Steam release](#the-steam-release): each of the two speeds
  is 0.7071 × 0.9 of the forward speed, so 4234 at a run in place of 4704, and the body turns by 128
  units, by 8 times what is left a second and 256 at the least. Nothing else changes with it. A
  player that only steps aside, one that goes back, with or without a sideways key, and one that
  jumps go as in the Collector's Edition, and turn their bodies as it has them. It is off unless the
  player turns it on. A player of the Steam release goes so without it.
- Under water the shift back and up goes along with the lean, where the game eases each by itself.
  The lean ends at 256 units a second in every case, and the camera does not look at the shifted
  body but at where it would be upright.
- With the setting `tilt_under_water` of `settings.json` the body leans to where the player looks
  also while it hovers, strikes, shoots or casts under water: by the pitch itself, up as well as
  down. Whom an attack reaches does not change. It is off unless the player turns it on, and goes
  for whichever release is played.
- The option `--doors-give-up` has a door that crushed somebody go back and stay there.
  Without it whoever is stuck in a doorway is crushed until they die, as in the game.

One that falls out of a level, through a crack between two of its walls, is put back where it
last stood after 65,536 units.

## The game program

`open-dlords` plays the game that is installed in a folder. So far one player character
walks about, on the overworld or in a level, with creatures, doors, scene logic and effects
going on around it, and goes from one to another where the game's events take it.

```sh
open-dlords "/path/to/Dungeon Lords"
open-dlords "/path/to/Dungeon Lords" --level Inn21
open-dlords "/path/to/Dungeon Lords" "/path/to/the other version"
```

The second folder is for [the rules that need both versions](rulesets.md#the-folders-of-both-versions).

Without `--level` it starts on the overworld, at the first of its
[arrivals](../formats/segment-table.md). CMake builds it with
[the viewer](../viewer.md#building), and it reads the same [import](../viewer.md#the-import).

| Option | Does |
|---|---|
| `--load <file>` | Goes on from [a saved game](../formats/engine-saves.md), of this program or of the original, whatever `--level` and `--hour` say |
| `--level <name>` | Starts in a level of the game, by the name of its file without `.bsp` |
| `--hour <0-24>` | The time of the day |
| `--doors-give-up` | A door that somebody blocks goes back and stays there |
| `--no-encounters` | No [random encounters](random-encounters.md#what-the-code-here-does) |
| `--size <W>x<H>` | Plays in a window of that size, whatever `display` in `settings.json` says |
| `--import-dir <dir>` | Where the data imported from the executable in the first folder is kept |
| `--device <name>` | Part of the name of the GPU to use |
| `--validate` | Has Vulkan's validation layer check every call |
| `--frames <n>` | Exits after n frames |

The keys are those of `settings.json`, which the game program makes of
[the game's own](../formats/configuration.md#what-the-code-here-does): those of
[the table](#the-commands) unless the player has others, by where they are on a QWERTY
keyboard. The same file has the fixes that the player turns on, so far
[`run_diagonally` and `tilt_under_water`](#what-the-code-here-does), and
[`orbit_camera` and `stiff_camera`](camera.md#the-two-settings). The action button is `attack` there, the
block button `block`, and the change of weapons `swap_weapon`. It has these besides:

| Key | Does |
|---|---|
| Left button | Swings at what is ahead, as the action button does |
| Right button | Raises the guard, as the block button does |
| F | Opens or shuts the doors of the level, all of them |
| Insert, Home | [Saves, and loads](../formats/engine-saves.md#what-the-game-program-does) what the player has saved |
| L, I, B | Open and shut the list of quests, of what the character carries, and of [its spells](#the-windows) |
| R | Casts the spell that it cast last (`cast` in the settings) |
| Tab | Makes the next foe ahead [the target](ui-hud.md#who-is-the-target) in Steam (`cycle_target` in the settings) |
| 1 to 8; with Steam's 1 to 9, 0, - and =, F1 to F12 | Use or cast what is on [the quick slot](ui-quick-slots.md#what-the-code-here-does) |
| Pause | Opens and shuts [the window of the settings](#the-windows) |
| Escape | Shuts a window or ends a conversation, clears [the target](ui-hud.md#who-is-the-target) in Steam, and leaves when there is none |

### The windows

The game's own interface is not made yet. In its place the program has plain windows, in
English, that take nothing from it. Each is the plain part of a [role of the UI](ui.md):

- **A new character.** A game that is not loaded begins with the choice of a name, a race,
  a sex where the race has two, one of the first four classes and one of the first five
  heraldries, or of the human Fighter that is there already, or of a saved game of another
  NPC. The world goes on behind it, [but for the
  creatures](ui-menus.md#what-stands-still-meanwhile).
- **The saved games** of all NPCs, with the level of each and when it was saved, for a player that
  Home finds no saved game of.
- **A conversation** opens when an NPC has something to say to the player: what it has
  said, then *Continue* (Space or Enter) after a message outside a conversation, the replies to a
  question, or the topics that the player can ask about, those asked before in grey, and
  *Goodbye*.
- **The quests** that [the log of the version lists](ui-quests.md#which-quests-are-listed), with
  the text that the Steam release has for each. A script that shows a quest opens the list.
- **What the player carries**, with what is left of each thing, how it is made, and its gold. Each
  has the buttons that [apply to it](inventory.md): *Put on*, *Second hand*, *Take off* and *Use*,
  or the seconds until it can be used again. While the player is at a lock or a trap and has not
  started, each thing has *For the lock* or *For the trap*, which shuts the window, and the one
  that was chosen has *Put back*. This window is for who asks for the plain part in the settings.
  Unasked, a game has [the pack or the bags](ui-pages.md#what-the-code-here-does) of its version.
- **The spells** that the player can [cast](spells.md#what-a-cast-takes): from its book, its
  scrolls, crystals and runes, and the gear that holds one. Each has *Cast* with what it takes, or
  why it cannot be cast now. In the Collector's Edition the potions that its reagents make are under
  them, with *Mix*. A page that teaches the Steam release's player a spell has *Learn* in the plain
  list of what it carries.
- **The text of a letter** in Steam's bags.
- **A body** that the player searches, with [what is on it](treasure.md#what-the-dead-leave): a
  click takes one thing, and using the body again takes all. The keys stay with the player, and
  walking away shuts the window.
- **A lock or a trap** that the player is at since it used the prop, with its
  [attempt](scene-logic.md#the-screen-of-a-lock-or-a-trap): the kind, the level and the chance,
  the symbols of the ring by their numbers, the one under the pointer in brackets, and a button
  for each symbol to find. *Pick the lock* or *Disarm* starts the countdown, *Bash* is the button
  BASH, *Inventory* opens what the player carries, and *Leave* or Esc gives up. The world goes on
  behind it, [but for the creatures](ui-menus.md#what-stands-still-meanwhile), and the player
  [bends over the prop](scene-logic.md#the-screen-of-a-lock-or-a-trap) meanwhile. This window is
  for who asks for the plain part in the settings: unasked, a game has [the lock
  screen](ui.md#the-lock-screen) of its version.
- **A message box** with what is asked or told, and YES and NO or OK. Unasked, a game has [the box of
  its version](ui-menus.md#what-the-code-here-does-with-a-box).
- **The settings**, with Pause: fullscreen and the resolution, the volumes, a button that plays a
  [sound](audio.md) by its number, a box for each of the fixes, the version
  that each [group of rules](rulesets.md) is of, the
  skin of each [part of the UI](ui.md#which-part-shows-a-role) that has more than one, and a box for
  [the compass](ui.md#the-compass) where its skin has one. A change
  shows at once and goes to [`settings.json`](../formats/configuration.md#what-the-code-here-does).
  The keys stay with the player. It is a debug window and no part of the UI.
- What the player [is told of](inventory.md#what-the-code-here-does), in the texts of the game, is
  at the upper left for 5 seconds. A game of Steam has [its own notices](ui.md#the-notices-of-steam)
  unless the settings ask for the plain ones. The player picks up what lies at its feet, or ahead of
  it, with the key that uses things.
- **The hit points** of the player, at the lower left, and its breath once it has spent some. Once
  it is dead that says so: Home goes back to the saved game, and Insert saves none. With [the status
  bar](ui.md#the-status-bar) or [the player frame](ui.md#the-player-frame), one of which a game
  has unless the settings ask for the plain vitals, the line has the breath alone, and that only
  in a game of Steam that has no player frame, which shows the breath itself.
- What an NPC says over its head stays there [until it is over](audio.md#speech).

While any other window is open it has the mouse and the keys, and the player stands. They are drawn
with Dear ImGui by `odl::platform::Overlay`, which the debug windows of the programs are to share.

The [events](scene-logic.md#going-elsewhere) take the player from level to level, into
another segment and to the overworld and back: through the door of an inn that it uses, or
an area that it walks into. It arrives where the event says, on the ground there, and faces
the way it did.

The game loads all levels of a segment together. The program loads a level when the player
first comes to it, and keeps it until the player leaves the segment. Not as in the game:

- Nothing goes on in the levels of the segment that the player is not on.
- An event that leads to a level that cannot be loaded is reported, and the player stays.

What [became of a segment](../formats/engine-saves.md#what-became-of-a-segment) is kept when the
player leaves it, and is there again when the player comes back: who is dead, which doors, gates
and containers are open, and which triggers have fired. No time passes there in between. The
game keeps the same [in a file](../formats/saved-games.md#the-state-of-a-segment).

## The Steam release

The Steam routines were set beside those of this page: the one that makes the speeds of the
keys (`00406ba0`, with `00405b90`, `00405d50`, `00405f00`, `004061c0`, `004069b0`,
`00406a50`), the one that steers a player (`004af370`), the one that moves a body
(`00576cb0`), the one of the falls and the jumps (`00575b10`) and the slide on steep ground
(`00574da0`). They are built the same, and the last and the move of a body do the same. The
numbers differ:

| | Collector's Edition | Steam release |
|---|---|---|
| Forward | 2688 | 3072, and 2.5% more for each level of Athletics and 10% for The Acrobat, 35% at the most. With a sideways key held, 0.7071 × 0.9 of it |
| Running | 1.75 times that, 4704 | 1.685 times, 5176 |
| Back | 1056 | 1600 × 0.9 times the [factor of the skill](#on-foot), which is 1584, and 0.7071 of that with a sideways key held |
| Sideways | 1650, and 750 while going forward or back | 3072 times the factor of the skill, which is 3379. While going forward 0.7071 × 0.9 of the forward speed, which is 1955; while going back 1700 × 0.7071 × 0.9, which is 1082 |
| The body turns towards the side | By 48 units while going forward, by 64 the other way while going back, not at all alone; 256 units a second | By 128 units while going forward, by 128 the other way while going back, by 256 alone; by 8 times what is left a second, and 256 a second at the least |
| A speed eases by a factor of e in | A fifth of a second | An eighth while the key is held, a sixteenth once it is let go |
| Turning by the keys | Eases towards 192 a second | 400 a second, at once |
| The pitch | From 192 up to 224 down | 248 either way |
| The pitch on arriving | 60 | 45. It eases back to that for half a second when a player that stands sets off ahead (`0041ac10`), or by a command of its own (`0041aed0`), but for one setting of the camera |
| In water | 0.66 of the speeds | 0.85 |
| `C` of a jump | 3277 | 3072 |
| `C` of a jump from a run | 2662 | 2662 |
| `C` of a jump back | 4096 | 3481 |
| `C` of a fall | 12288 | 8192 in a level, and 2048 on the overworld |
| A jump without a key | Goes ahead at 2688 | Goes straight up |
| A jump to the side | A hop that rises by 512 a second and takes Athletics 1 | A jump like one from a run: it rises by 3200, goes to the side at 2765, or 4659 at a run, and takes no skill. The body is turned to that side as it is on foot |
| A flip backwards | Goes at 3840 and takes Athletics 4 | Goes at 5760 and takes Athletics 5 (`004064b0`) |
| Jumping from above the ground | Up to 256 | Up to 384 |
| A roll ahead takes | Athletics 2 | Athletics 3 |
| A roll to the side | Goes at 2250 and takes Athletics 3 | Goes at 2550 and takes Athletics 2 |
| The speed of a roll eases by a factor of e in | A tenth of a second | An eighth |
| `C` of the pull while the hands rise to a ledge | 1434 | 358 (`004a6ee0`) |
| How far the hands may be over a ledge before it is climbed | 128 | 64 |

Nobody runs in water there either (`004af370`, `004a6940`), and a player that goes sideways in
shallow water plays action 100 too, where the Collector's Edition has it step as on land.

The rises of 2560, 3200 and 5120 a second, the speed of a jump from a run, 1.35 times that of the
run, the sinking of 500, the 512, 1536 and 2048 of a fall, the times of the climb onto a ledge, the
heights of a step, the test of the walls and the slide down steep ground are the same. The Steam
release counts the time in the air in
seconds where the Collector's Edition counts it twice as fast, so its routine holds other
numbers for the same `C`. It also takes a player up to a creature that it is told to go to,
and eases the camera, in the routine of the speeds.

**The Steam release runs to the side, where the Collector's Edition steps.** With forward
and a sideways key held it goes forward and sideways at the same speed, 1955 each, which is
45 degrees off straight ahead at 0.9 of its forward speed, and its body is turned those 45
degrees (`00405b90`, `00405f00`, `004061c0`). With a sideways key alone it goes that way
faster than it goes forward, with its body turned a quarter of a turn. As in the
Collector's Edition the turn is not in the heading: the routine that draws a player adds it
(`004a5710`), and `00406ba0` eases it. To the side it plays the action of a run too, with a
sideways key alone as well (`004af370`).

What the legs play goes at a rate of its own there: a run 1.35 times as fast, 0.9 of that at 45
degrees, and a step back 1.65 times.

**What a player wears changes its pace there** (`0041e760`), on foot, in a jump and in a roll, and
the rate of the legs with it. The pace is

```
1 − 0.1 × max(weight − Strength / 40, 0) + 0.1 × skill
```

and 0.75 at the least and 1.35 at the most. `weight` is the average over the pieces of armour: 0.5
for each, and 0 for cloth up to 4 for plate by the skill that it asks for. `skill` is the average of
the player's level in the skill of a piece, or in that of a heavier kind of armour when it is higher,
less the grade of the piece, which counts as 1 at the least. The pace of the status Quickened takes
its place.

In the engine a player that goes at 45 degrees has what Athletics adds in both of its speeds. In the
game it is in the forward speed alone, so a skilled player goes a little further ahead than aside.
The pitch does not ease back there when a player sets off.

## Open points

- Whether the Steam release has the same slope of the overworld, and the same depth of water where a
  player starts to swim.
- Which creatures lose 1000 to a door.
- Levitation, which makes a fall less than half as fast (a `C` of 5325). The engine only takes the cost
  of the fall away.
- The areas that move whoever is in them (`0045d520`, Steam `0046c640`). A table of 19 rows of 68
  bytes (`00611948`, Steam `00755df8`) has them for the segments 44, 45 and 47 and the overworld:
  some lift, some throw, some pull towards their middle or carry along. The engine has none of them.
