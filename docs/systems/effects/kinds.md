# Effects that give no light

Part of [effects](README.md), which lists the other pages on the subject.

112 kinds of effect give no light. They are known by the game's numbers only, while [the kinds that do give
light](lights.md#the-kinds-that-are-lit) also have names:

- 34 are made of the same parts as the ones that give light;
- 3 are [lightning](beams.md#lightning), and 16 are [streams and clouds](beams.md#streams-and-clouds);
- 45 are [models](#models);
- 6 are [rings over a creature](#rings-that-rise), and 1 is [bubbles](#bubbles);
- 7 are emitters that [go for a creature](#emitters-that-go-for-a-creature) or [sit on one](#emitters-on-a-creature).

## Missiles

| Kind | Units a second | Glow | Sprite | Emitters with it | Emitters where it stops | Leaves |
|---|---|---|---|---|---|---|
| 23 | 8,192 | 10, half size 420 | 9, by alpha | 75 with 11, 10; 76 with 10 | 77 with 11, 10; 78 with 9, 10 | |
| 36 | 6,144 | | 30, half size 160 | 51 with 30; 42 with 30, at 0.65 | 52 and 53 with 30, at 0.65 | |
| 98 | 8,192 | | 95, with the trail of sparks | | | A burst |
| 99 | 8,192 | | 96 | | | A burst |
| 100 | 8,192 | | 97 | | | A burst |
| 128 | 4,096 | 114 | 128 | 71 with 131 | | |
| 129 | 4,096 | 118 | 134 | 71 with 108 | | |
| 130 | 4,096 | 106 | 133 | 71 with 120 | | |
| 131 | 4,096 | 135 | 127 | 71 with 132 | | |
| 97 | 16,384 | | A row of 94 | | 32 with 94 | A burst |
| 101 | 16,384 | | A row of 98 | | 32 with 98 | A burst |

A missile flies until the world or [a creature](#when-an-effect-applies-its-spell) stops it, as [the lit
missiles](lights.md#how-the-lit-kinds-behave) do. Only a missile that leaves something is moved 256 units nearer the
camera before it ends. A missile that leaves nothing makes the emitters of its end where it was stopped.

**Kinds 128 to 131** are a glow of half size 3,072 and a sprite of half size 768, both drawn 1,024 units behind the
missile on its path. They fade in over the first second of the flight:

- the opacity of the glow goes from nothing to 32 of 255 in whole steps,
- the opacity of the sprite is twice the glow's,
- neither is drawn before the glow's opacity is 1.

The sprite goes one frame further every 333 ms.

**Kinds 97 and 101** are twelve sprites of half size 64 in a row, on the missile's path. The first sprite is at the
missile, and each of the others is 28 units behind the one before. They are added to what is behind them, and each shows
a frame of the texture picked at random every time it is drawn. Where the missile is stopped it leaves its burst and its
emitter at that place, not nearer the camera.

## Effects that are only emitters

| Kind | Emitters | At a scale of |
|---|---|---|
| 21, 114 | 43 and 45 with texture 95 | 0.75 |
| 95 | 43 and 45 with 30 | 0.75 |
| 96 | 43 and 45 with 115 | 0.75 |
| 118 | 43 and 45 with 116 | 0.75 |
| 122 | 43 and 45 with 110 | 0.75 |
| 125 | 43 and 45 with 126 | 0.75 |
| 68 | 77 with 11, 10; 78 with 9, 10 | 0.75 |
| 109 | 39 with 108; 44 with 109 | 1 |
| 110 | 40 with 107 | 1 |
| 113 | 49 with 109 | 2.5 |
| 132 | 72 with 137 | 2.5 |
| 123 | 66 with 128 | 2.5 |

Such a kind makes its emitters where the effect is put, with the directions of their kinds, and is over at once: the
emitters emit for the time that their kinds give them. Kind 123 lasts three seconds and then tells its emitter to emit
no more. The emitter's kind emits for 0.4 seconds in both versions, so that changes nothing. The pairs 43 with 45 and 77
with 78 are the emitters that the fire missile and kind 23 leave where they stop.

## A second burst and a wide sprite

**Kind 103** is the burst with texture 100 in place of 99: a frame every 62 ms, and over with the last frame.

**Kind 120** is one billboard of half width 1,024 and half height 512 with texture 125, drawn by its alpha. It shows the
frames 0, 1, 0, 2, 3, 2 over and over, one every 62.5 ms. It stays for 30 seconds and then fades for two more seconds.
While it fades, its opacity is the share of the two seconds that is left, in steps of 1 of 255 and never less than one
step.

## Rings

**Kinds 26 to 29** are three [flat quads](README.md#billboards) with texture 4, 5, 6 or 7, drawn by their alpha. The
rings of kind 26 are put at the target, and those of the other three kinds where the effect was launched from. The first
ring is there at once, the second after 75 ms and the third after 150.

- A ring starts with a half size of 512 and widens by 32,768 units a second. This speed falls by three times itself
  every second: after a second the half size is about 10,900, and it ends near 11,435.
- A ring is whole for its first second, fades evenly over the next two and is gone.
- The first ring lies 512 units under the effect's place, the second 256 under it and the third at it. Each ring is
  turned a third of a turn more than the one below.

The effect is over after 3,150 ms, with its last ring. The game also turns the rings by the effect's direction, read as
three angles of 1,024 to a turn. That is a third of a degree at the most, which the code here leaves out.

## When an effect applies its spell

An effect that carries a spell applies it in one of two ways.

**Once, where it ends.** The game applies the spell of an effect as soon as the effect says that it is over
(`0044f740`).

- **A missile** meets a creature as it flies (`0051e240`, Steam `00542210`). The game takes the way that the missile
  flies in a frame, made 256 units longer. It tests that way against the posed model of every creature near the missile,
  widened by 256 units, and stops the missile 256 units short of where they touch (`0050d4f0`, Steam `0052ff40`).
  The missile passes its caster, the dead and [the
  bystanders](../../formats/tables/data-tables.md#the-flags-of-a-creature). A prop that has a radius stops it as well. A
  missile that the world stopped still has the target it was launched at.
- **Kinds 98 to 100, 111, 115 and 126** apply it at the place that is moved 256 units nearer the camera, where they
  leave their burst.
- **The rings**, 26 to 29, apply it after 250 ms, and **the models of kinds 60 to 65** after the first of their two
  seconds.
- **The kinds that are emitters and nothing else** apply it at once.

**As damage over time, for as long as it lasts.** The game adds the damage to what the creature [has taken of that
spell](../spells.md#streams-beams-and-clouds) (`0041f1d0`, Steam `00421ed0`). Such a spell has no other result: nothing
is applied when its effect ends.

| Kinds | Whom | When |
|---|---|---|
| 88, 89, 105 | The creature that cuts the beam | Every frame |
| 92, 93, 137 | The creature that cuts the bolt, or its target | Every frame, after 350 ms |
| The streams | The creature that a sprite lands on | Once for each sprite |
| 22, 33 | All within 2,457.6 | Every frame |
| 32, 42 | All within 1,024 | Every frame, after 250 ms |
| 34 | All within 1,536 | Every frame, after 250 ms |
| 117 | All within 3,072 | Every frame, after 1 s, and for the 400 ms after it stopped |
| 133 | All within 5,120 | Every frame, after 600 ms |

**Within reach** is measured to the creature's body (`00527bb0`, Steam `00549f00`). The distance is the greater of two
values: the level distance less the body's radius, and the distance over or under the body less half its radius. The one
that cast the spell is spared, and players spare each other.

Steam does the same with the same numbers, in `00545900` (missiles), `0054b5d0` (kind 117), `0054be30` and `0054ce00`
(beams and lightning), `0054ca00`, `00549880` and `00549550` (streams), `0054c8b0` (clouds), `0054aed0`, `0054b140` and
`0054bb00`. Steam also spares the creatures that are bound to a player from the spells of players.

## Guarding against missiles and streams

A creature guards against a missile or a sprite of a stream when all of this holds (`004187f0`, Steam `004269e0`):

- it does its action 5,
- it has something to guard with, a shield or a status,
- it faces where the missile or sprite comes from: within 160 of the 1,024 parts of a turn to either side for a missile,
  and within 280 for the sprite of a stream. [The attack of a weapon](../combat/README.md) has an arc of 128.

The creature sends the missile or sprite back (`00418690`) if it holds an item with [the flag for
it](../../formats/tables/item-table.md#flags), has status 29, or is of body type 63, 149 or 150. Statuses 27 and 28 only
stop it.

- **What is sent back** counts from then on as cast by the creature that guards, and has no target. It flies at a point
  up to 128 units off, on every axis, from the position of the creature that sent it, or back the way it came if that
  creature is gone.
- **A missile that is only stopped** has met the creature and applies its spell to it as if the creature had no guard. A
  sprite that is stopped lands and gives nothing.

## Models

Some kinds show one of the 30 models of the [effect
table](../../formats/tables/effect-table.md#the-models), at a scale of the kind:

| Kinds | Models | Scale | How long |
|---|---|---|---|
| 1 to 9 | 1 to 9 | 20 | 1 and 6 with the status, the others fade out over 2 s |
| 10 to 18 | 1 to 9 | 5 | 11 fades out over 2 s, the others with the status or the damage |
| 44 to 49 | 16 to 21 | 8 | 45 fades out over 2 s, the others with the status |
| 70 to 78 | 1 to 9 | 4 | 77 with the status, the others fade out over 2 s |
| 60 to 65 | 10 to 15 | 4 | 2 s, fading over the last 0.5 s |
| 106 | 0 | 10 | It flies |
| 37 to 40 | 25 to 28 | The body's | 39 fades out over 2 s, the others with the status |
| 30 | 22 | The radius of the creature's kind × 0.01953125 | With the damage: it plays animation 101 as it starts and 103 as it ends |

All but kind 106 are on a creature and go with it every frame (`005205e0`, `005209c0`). The effect has the creature. It
also has one of the [sockets](../../formats/tables/attachment-table.md#sockets) of the creature's body if [what launched
it](launching.md#statuses-and-conditions) names one. The model is at the socket, or at the creature's position without
one, and is turned about the vertical as the creature is.

Where a socket is (`0051f1b0`):

- A socket is at the bone of the body that the attachment table names for it. A body without that bone gives the
  creature's position.
- Socket 10, where a helm goes, is 256 units above its bone. A body without that bone uses its bone `Bip01 Head`, and a
  body without either bone uses the creature's position raised by the creature's height and 256.

**How long.** Every frame the game gives the effect ten seconds more while all of this holds:

- the creature is there,
- the creature is [not dead](../creature-behaviour.md#the-modes-of-a-creature) (its condition, at 0x388 of the creature,
  is under 3),
- the creature has the thing that the kind goes with.

Once that fails, the effect has two seconds left at the most, and fades out evenly over them.

- A status is a bit of one word of the creature (at 0x350), bit 9 for status 9. Each of these kinds asks for the bit of
  the status that [launches it](launching.md#statuses-and-conditions). Kind 77 asks for either of statuses 3 and 4, and
  kind 38 for status 29 only. Status 28 launches kind 38 as well and does not give status 29, so under status 28 alone
  that model fades out from the start.
- Kinds 10, 12, 16, 18 and 30 go with a [condition](../statuses.md#the-conditions): 2, 0, 1, 8 and 13. The creature
  keeps a number for each of sixteen types, four bytes each from 0x394. The kind stays while the number of its type is
  above zero. For these five types the number is the time that the damage has left, in milliseconds.
- The game looks for nothing for the other kinds, so they fade out from the start.

The routine that gives a creature damage of a type adds the amount of the damage to the number of that type (`0041dae0`,
Steam `00429c70`). Types 0, 3 and 13 also hold the creature for that long: they put it in mode 12 with its timers at the
amount (`0041d8d0`). These things end a number:

- Each frame counts the numbers of types 1, 2, 7 and 8 down by the frame's time (`00496db0`).
- The numbers of types 0, 3 and 13 are set to 0 when the timer of the hold has run out. The number of type 12 is set to
  0 then too, unless the creature is dead (`00497f80`, `0049a4a0`).
- A hit ends types 0 and 8, unless type 3, 12 or 13 holds the creature (`0041ba50`).
- A cure sets the numbers to 0, a group of types at a time (`00419c70`).

So kinds 12 and 30 end with the hold, and kinds 10, 16 and 18 when their time is up. Not every number is a time. The
number of type 6 is a level of 16 at the most, which takes a hit point at intervals and drops by a roll (`00497090`).
The numbers of types 9 and 10 are sets of bits (`0041d990`). While the number of type 12 or 13 is above zero on a
creature that lives, the creature's animation stands still (`0041d9e0`).

**Steam** runs these models differently (`005442c0`), but draws them the same (`00544890`):

| Kind | Collector's Edition | Steam |
|---|---|---|
| 1 | With status 1 | Fades out from the start |
| 11 | Fades out from the start | With the damage of type 3 |
| 13 | With status 10 | With the damage of type 6 |
| 14 | With status 5 | With the number that follows those of the sixteen types |
| 45 | Fades out from the start | With status 6, and 180 units above the creature's position as 44 and 46 to 49 are |
| 77 | With status 3 or 4 | With status 3 alone |

Steam's kind 6 is never more than half opaque: where the Collector's Edition draws it at an opacity `o`, Steam draws it
at `o` × 127 ÷ 255. Steam's kinds 44 to 49 pulse: their opacity is that times a share that goes up to 79 of 255 and back
down to 23 over two seconds, by 67.2 of 255 a second. It is not known what gives Steam's statuses and damage their
kinds, so it is not known which of these a player sees.

Kinds 44 and 46 to 49 use only the socket's position across the ground, and stand 180 units above the creature's
position. Kinds 60 to 65 are at the creature's position, turned as the creature is, and are drawn 320 units nearer the
camera than they stand (`00520d70`, `00520e70`).

**Kinds 37 to 40** are drawn by their socket, the shield's: at its place and with its own axes, not upright
(`0052db40`). Those axes have the scale of the body, and the scale of 7.5 that the kind is given is never used.

**Kind 30** stands where its socket is across the ground, 64 units under the creature's position and turned as the
creature is (`00520b30`, `00520d00`). Its scale is the radius of the creature's kind, as given in its
[record](../../formats/tables/data-tables.md#monsters-d6monsdat), times 0.01953125. The model is animated as a prop that is
switched on. The game starts animation 101 as it makes the model, and 103 once the creature is let go. The model then
fades out over the two seconds that follow.

**Kind 106** is a missile of 10,000 units a second, with model 0 pointing where it flies (`00520330`, `00520500`). Its
trail of smoke and the particles of an emitter of kind 35 with texture 98 come from the point 256 units behind it. Where
it is stopped it leaves a burst, at that place and not nearer the camera, and an emitter of kind 32 with texture 98. It
is not known what launches it.

A model is drawn as [any other](../model-drawing.md), except for this:

- Outdoors the sun gives it no light. Only the special lights and the lights of the level or the props do.
- It casts no shadow.
- It is left out once it has faded out. A fading model is blended by the opacity it has left, as [any object that
  fades](../model-drawing.md#drawing-transparent-groups) is.

Models 1 to 21 and 23 to 28 are alpha-blended and unlit, 22 is alpha-tested and 0 is opaque.

## Rings that rise

**Kinds 50 to 55** are [flat quads](README.md#billboards) of half size 768 with texture 1, 2, 16, 17,
18 or 19, drawn by their alpha and not moved nearer the camera (`00521470`, `00521800`).
They are on a creature: at the socket's position across the ground, starting 128 units above the creature's position.

- A ring appears every second and rises 256 units a second. Three are drawn, so a ring is
  gone after three seconds.
- With `t` its age in seconds, a ring is transparent by 255 − 1,020 × `t` of 255 in its first quarter of a second, by
  106.25 × `t` − 21.25 for the rest of its first second, and by 85 × `t` from then on.
- All rings turn together about the vertical, by 64 of the 1,024 parts of a turn a second.
- The texture goes one frame further every 62.5 ms, and each ring shows the frame after the
  one of the ring under it.

The rings stay and fade out as [the models of a status](#models) do: kind 50 with status 9, the others for as long as
the creature is there with a state under 3. Over the two seconds that the effect has left then, every ring gets more
transparent, evenly, until none is seen.

## Bubbles

**Kind 43** is 32 bubbles that rise through water (`0051ecd0`, `0051ede0`, `0051f030`):
billboards with frame 0 of texture 136, drawn by their alpha at an opacity of 80 of 255. The
game holds 32 such effects.

- **Where they start.** 128 units under the effect's place. For an effect that a creature made, that place is socket 10
  of a player character, and for any other creature its position raised by its height.
- **How many.** Three at once, then 32 a second, until 32 were sent.
- **A bubble** starts up to 64 units off on every axis, with a half size between 14 and 33: 24 and a fifth of a number
  from −50 to 49, cut to a whole number (`0051eaa0`). The game gives each bubble the water over it: in a level it looks
  for the surface of the liquid up to 16,384 units above, and over the overworld it takes the height of the terrain's
  water (`00533d50`). No bubble is made with a unit of water over it or less.
- **It rises** 1,024 units a second until it has risen that far, and is gone. The game also moves it sideways, by a
  number worked out in whole milliseconds that comes to nothing at more than some eleven frames a second.

The effect is over with its last bubble.

## Emitters that go for a creature

Three kinds are an emitter that flies at a creature and turns to it on the way.

| Kind | Emitters | Units a second | Flies for | Gives its spell within |
|---|---|---|---|---|
| 32 | 82 with 13, 14, 15, at 2 | 2,048 | 10 s | 1,024 |
| 42 | 82 with 20, 21, 22, at 2 | 2,048 | 10 s | 1,024 |
| 34 | 86 with 124, 109; 25 with 124, 109, at 5 | 1,024, and 1,536 in Steam | 30 s | 1,536 |

**It turns** to a point three quarters of the way up its target, each frame, for as long as the cosine of the angle it
has to turn by is 0.83 or more (`0051df20`). Once the target is farther round than that, the emitter flies straight on
for good.

**It flies** until the world stops it or it [meets a creature](#when-an-effect-applies-its-spell), as a missile does
(`0051e240`), and [a guard](#guarding-against-missiles-and-streams) can send it back. The creature it meets is its target from then on, unless that
creature is farther off than the radius of its kind and 1,536 units, 2,048 for kind 34. An emitter that the world
stopped has no target any more.

**Kinds 32 and 42** move their emitter with them and do not aim it: the particles of kind 82 circle it (`00520f50`). An
emitter that is stopped stays where it is, for what is left of its ten seconds and two seconds at the least. An emitter
that flew for all ten seconds has two more. They play a sound that loops (`0051deb0`).

**Kind 34** aims its two emitters where it flies (`005211c0`). Every frame it is also moved toward the height 128 units
under the ground. It moves by as many units a second as it is from that height, and upward by 512 a second at the most.
The ground is where the game would set an object down (`00445d80`). Nothing ends its flight: when it is stopped, it
presses on. After its thirty seconds it stays for two more.

From 250 ms on each of the three gives its spell every frame to the creatures within reach
of it (`00527bb0`).

## Emitters on a creature

**Kind 133** is one emitter of kind 54 with texture 108, at the creature that made it: at its position, raised by 0.9 of
its height (`005231d0`). For 3.5 seconds it is aimed level and turned one and a half times a second, from an angle
picked at random, as [an orb's are](README.md#what-each-kind-shows). From 600 ms on it gives its spell to the creatures
within 5,120 units.

**Kinds 107, 108 and 112** are two emitters, of kinds 11 and 47 with texture 102, 130 or 113, at the place where a
creature was hurt (`00523640`). They stay as far from the creature's position as they were made, for as long as the
creature lives, and the effect is over when both are gone. The first emitter sprays back against the launch direction.
With `d` that direction reversed and `r(n)` a random whole number under `n`, the game writes these into the definition
of kind 11 itself, before it makes the emitter:

- the direction `(d.x + r(200) / 100 − 1, d.y / 10 + r(25) / 100 − 0.125, d.z + r(200) / 100 − 1)`,
  made of unit length,
- a speed of 768 + `r(768)`,
- and 0.2 + `r(30)` / 100 seconds of emitting.

So the next emitter of kind 11 that anything makes has those numbers too. Kind 133 writes
the direction it starts with into the definition of kind 54 the same way.
