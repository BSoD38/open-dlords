# Effects

An effect is what a spell or an attack shows on the screen: a sprite that always faces the camera, a glow, a
trail, particles, a beam, a ring or a model. The pages about them:

| Page | What it covers |
|---|---|
| [Effects](README.md) | Billboards, trails, and a table of every kind of effect |
| [Effects that give no light](kinds.md) | Missiles, rings, models, bubbles and effects on a creature |
| [Beams, lightning, streams and clouds](beams.md) | Effects that stretch from one place to another |
| [Particles](particles.md) | Emitters and the particles they send out |
| [Effects in this engine](engine.md) | What is built, and what still differs from the game |
| [Lights of effects](lights.md) | The eight kinds that light their surroundings |
| [Launching effects](launching.md) | What starts each kind |

All of it was read from the code of the Collector's Edition (1.5C). Three things come from the Steam version: the lists
behind the [effect table](../../formats/tables/effect-table.md), the effects on a creature, and [how the effects of
spells fly and whom they meet](kinds.md#when-an-effect-applies-its-spell).

## Billboards

Everything an effect shows is a billboard: a quad on the view plane, with a frame of a texture on it. The game takes the
centre of the billboard into view space and puts the four corners there, at the half width and the half height to each
side of the centre. So the quad faces the plane of the view and not the eye, and it does not roll with the thing it
belongs to. The frame is upright on the quad, with its first row at the top.

- A billboard is drawn only when its centre is between 256 and 49,152 world units ahead of
  the camera.
- The texture coordinates go from the first texel to the last, not to the edges of the
  texture: over 255 texels of a texture 256 wide.
- The states: no fog, no culling, the depth test on and no depth written, linear filtering,
  and a pixel is drawn when its alpha is 1 of 255 or more.

A blend mode sets the alpha of a pixel to the texture's alpha times an opacity. It also sets one of three ways to put
the pixel on what is drawn already:

| Mode | What is drawn |
|---|---|
| By alpha (1, 2, 5) | The colour by its alpha over what is behind it |
| Added (3, 9) | The colour times its alpha, added to what is behind it |
| Multiplied (8) | The colour times what is behind it, plus what is behind it times what the alpha leaves |

For the added modes the game asks Direct3D for the source's alpha and the destination's. It draws to a target without
alpha, and the alpha of that target reads as 1, which makes the mode an addition.

Two kinds of quad do not face the view plane. They are drawn with the same states. The game does not leave them out by
their centre; it clips them to its view.

**A flat quad** lies level, with a half width and a half depth to each side of its centre, and is turned about the
vertical by an angle. The frame's first row is at the side that the angle turns the world's +Z to. Before the game draws
the quad, it moves the centre 320 units nearer the camera, along the line to the camera, so that the quad shows over the
ground it lies on.

**A quad of a beam** runs from one point to another, with a half width to each side of the line between them. It is
turned about that line to face the camera: its width lies along the cross product of the line's direction with the
direction from the line to the camera. Nothing is drawn for a camera on the line. The frame's first row is at the first
point. Each corner has a colour, and the texture is multiplied by it. One mode (4) draws the colour alone, at an
opacity, over what is behind it.

## What each kind shows

The numbers are those of [effect textures](../../formats/tables/effect-table.md#the-textures) and of
[kinds of emitter](../../formats/tables/effect-table.md#the-kinds-of-emitter).

| Kind | Glow | Sprite | Trail | Emitters with it | Emitters where it ends |
|---|---|---|---|---|---|
| Burst | | 99, half size 1,536, by alpha | | | |
| Fire missile | 110, half size 336 | 110 | Of smoke | 41 with texture 108; 42 with 110 | 43 with 108; 45 with 110 |
| Bolt | 118, half size 440, opacity 180 of 255 | 115 | | 51 with 115, 116, 117; 42 with 115, at 0.85 | 52 and 53 with 115, 115, 116 |
| Shadow missile | 126, half size 440, opacity 180 of 255 | 126 | | 51 with 126; 42 with 128, at 0.85 | 52 with 126; 53 with 128 |
| Orb | 118, half width 440 and half height 220 | 108, half width 256 and half height 64 | | Two of 54 with 108, 119, 120 | 53 with 115, 115, 121, at 0.65 |
| Swirl | | | | 36 and 37 with 95 | 62 with 95, at 2; 63 with 95, at 3 |
| Flare, shadow flare | | | | | |

A flare is a light and nothing else.

**A sprite** is added to what is behind it. Its half size is 256 unless the table says otherwise. Its texture goes one
frame further every 33 ms. The burst's texture goes one frame every 62 ms, and the burst ends with the last frame, which
is where [its life](lights.md#how-the-lit-kinds-behave) comes from.

**A glow** is drawn before the sprite, by its alpha. The game picks a random frame of its texture every time it draws
the glow, so the glow flickers.

**A missile** is drawn while it flies. Its two emitters are at the missile, aimed back along its path. When something
stops the missile they emit no more. The two emitters of its end are then made, with the directions of their kinds,
where [what the missile leaves](lights.md#how-the-lit-kinds-behave) is put, 256 units nearer the camera.

**An orb** has its two emitters at its own place, aimed level and away from each other. It turns them one and a half
times a second, from an angle picked at random when the orb is launched. Once the orb is stopped it stays drawn for the
400 ms that its light lasts, with its sprite on the frame it had, and its emitters emit no more. The emitter of its end
is made with the flare, at the flare's place.

**A swirl** carries one emitter round a circle of 1,024 units around its place, one and a half times a second, and a
second emitter 6,144 units above the first. The first emitter sends its particles up and the second sends them down.
When the swirl's three seconds are over they emit no more, and the two emitters of its end are made at its place.

### Trails

A missile with a trail leaves puffs behind it as it flies. It leaves a number of puffs a second, spread along the way it
flew in the frame.

| | Fire | Sparks | Smoke | Shadow |
|---|---|---|---|---|
| Of | The fire missile | Kind 98 | Kind 106 | No kind |
| Texture | 110 | 95 | 109 | 128 |
| Blend | By alpha | By alpha | By alpha | Multiplied |
| A puff every | 20 ms | 15 ms | 20 ms | 10 ms |
| A puff lasts | 0.35 s | 0.1 s | 0.5 s | 0.5 s |
| Half size | 256 | 256 | 64 | 16 |
| Growth | 1 | 1 | 6 | 16 |
| It rises, in units a second | | | Up to 48 | Up to 32 |
| Opacity at first | Full | 0.35 | Full | Full |

Each puff starts on a random frame of the texture. It takes a random share of the rise, and a random share between 0.5
and 0.975 of the growth.

- Its opacity goes from the trail's opacity to nothing over its life.
- Its half size goes from the trail's half size to that times its growth. So a puff of fire shrinks a little, and a puff
  of smoke grows to between 3 and 5.85 times its size.

The game holds 47 puffs for an effect. The trail goes with its missile: the puffs are not drawn once the missile has
ended.

**The shadow missile leaves no puffs**, in either version. The trail of shadow is set up, and the routine that draws a
missile asks for that trail for the shadow missile (`00522600`). But puffs are left and drawn only for an effect that
was given a trail. The routine that runs a missile gives a trail only to kind 98 and to the fire missile (`00521e30`,
Steam `00545900`). The only other call of the routine that gives a trail is kind 106's, and nothing else writes the
effect's trail (Steam `00543770`, with the same two calls).

One more trail is set up, of texture 95 for 0.75 seconds at a half size of 64, but no kind gets it.

## Every kind of effect

The kinds are numbered up to 137. The table says what each one is. The code here runs them all.

| Kinds | What it is | Here |
|---|---|---|
| 102, 111, 115, 116, 117, 121, 126, 127 | [The lit kinds](lights.md#the-kinds-that-are-lit) | Run |
| 23, 36, 97 to 101, 128 to 131 | [Missiles](kinds.md#missiles) | Run |
| 21, 68, 95, 96, 109, 110, 113, 114, 118, 122, 123, 125, 132 | [Emitters](kinds.md#effects-that-are-only-emitters) | Run |
| 103, 120 | [A burst and a wide sprite](kinds.md#a-second-burst-and-a-wide-sprite) | Run |
| 26 to 29 | [Rings](kinds.md#rings) | Run |
| 88, 89, 104, 105 | [Beams](beams.md#beams) | Run |
| 92, 93, 137 | [Lightning](beams.md#lightning) | Run |
| 22, 24, 25, 31, 33, 35, 41, 67, 69, 90, 91, 94, 124, 134 to 136 | [Streams and clouds](beams.md#streams-and-clouds) | Run |
| 106 | [A model that flies](kinds.md#models) | Run |
| 1 to 18, 44 to 49, 60 to 65, 70 to 78 | [A model on a creature](kinds.md#models), for as long as a status lasts or for two seconds | Run |
| 37 to 40 | [A model at a creature's shield](kinds.md#models) | Run |
| 30 | [A model about a creature's feet](kinds.md#models), as wide as the creature | Run |
| 50 to 55 | [Three flat quads that rise over a creature](kinds.md#rings-that-rise) | Run |
| 43 | [Thirty-two bubbles that rise through water](kinds.md#bubbles) | Run |
| 32, 42 | [One emitter that goes for a creature](kinds.md#emitters-that-go-for-a-creature) and stays where it is stopped | Run |
| 34 | [Two emitters that go for a creature](kinds.md#emitters-that-go-for-a-creature) under the ground | Run |
| 107, 108, 112 | [Two emitters that stay with a creature that was hurt](kinds.md#emitters-on-a-creature) | Run |
| 133 | [An emitter that turns at the creature that made it](kinds.md#emitters-on-a-creature) | Run |
| 19, 20, 56 to 59, 66, 79 to 87, 119 | No such kind | |

## Open points

- Where the game draws the puffs of its trails and its water among its effects, its streams and its emitters.
- Whether the added blend mode is an addition on every target the game draws to.
- How the two tests of the world treat a particle that starts inside a solid or under the ground.
- The angle a swirl starts at. Here it starts at 0.
- What flags 0x2 and 0x40000 are for.
- Which of the game's two tables of 1,024 numbers is the sine and which the cosine where the sprites of a ring are
  placed. For the one kind of ring with 16 sprites, a quarter turn only puts each sprite where another one of them was.
- How fast the original ran on the machines of its day, which is the speed that its particles were tuned at.
- What the kinds of effect that [nothing launches](launching.md#the-kinds-that-nothing-launches) are for, kinds 39 and
  51 to 55 among them.
- How Steam draws the missiles, the streams, the clouds, the beams and the lightning, and what gives a status or a type
  of damage its kind there. Neither was compared.

  One difference is known: a routine of Steam's flights (`005420f0`) asks, for the kinds with bit 1 in a table by kind
  (`006e1cb0`), whether the place is in water or lava (`0041c980`). Nothing in the Collector's Edition's effects asks
  what a point is in (`00405470`).

  The effects on a creature were compared. Steam does the same with the same numbers, but for [the models of the
  statuses](kinds.md#models) and the speed of kind 34. The compared parts are:

  - the models (`005442c0`, `00544890`, `00543ca0`, `00543b70`),
  - the sockets (`00542880`, `005427b0`, `0055f890`),
  - kind 30 (`00544a10`, `00544bf0`),
  - kinds 60 to 65 (`00544c50`, `00544d50`),
  - the rings that rise (`00544e30`, `005451e0`),
  - the bubbles (`0054ab50`, `005424a0`, `0054ac70`, `005426f0`),
  - the emitters that go for a creature (`00541eb0`, `00542210`, `0052ff40`, `0054aed0`, `0054b140`),
  - kind 133 (`0054bb00`),
  - the blood (`005467f0`).

  Steam's routines of the other rings (`00545330`, `00545510`) take a kind 20 that the Collector's Edition does not
  have, and widen kind 28 at 16,384 units a second against 32,768. They were read once and not compared with the
  engine's rings.

## Where it is in the code of the game

| | 1.5C |
|---|---|
| Draws a billboard | `0051e020` |
| Sets the render states of the effects | `0040ee40` |
| Sets a blend mode | `0040eb90` |
| Makes an effect of a kind | `0044fc60` |
| Gives a kind its routines, its scale and its life | `00524ad0` |
| Draws a burst | `00523580` |
| Runs and draws a missile | `00521e30`, `00522600` |
| Runs and draws a missile that is a row of sprites | `00521c00`, `00521cc0` |
| Draws an orb | `00523100` |
| Makes the emitters of a kind that is nothing else | `00522a50`, `00523990`, `00523a40`, `00523f90` |
| Runs and draws the wide sprite | `00523ab0`, `00523b60` |
| Draws a flat quad | `0044dab0` |
| Runs and draws the rings | `00521940`, `00521a90` |
| Runs and draws a beam, and draws one quad of it | `00524450`, `005246c0`, `00524320` |
| Runs and draws the beam that lasts, and draws its quad | `00524130`, `00524210`, `00524030` |
| Runs and draws lightning | `00528000`, `00528550` |
| Sets up a bolt, gives it its shape for a frame, and hands out its triangles | `005ab260`, `005ab830`, `005ad1e0` |
| Makes a stream, and a cloud | `00526270`, `00526b90` |
| Places a beam, and a stream or a cloud, by who made it and who it is for | `0051e480`, `0051e740` |
| Runs the streams and the clouds | `00527e20` |
| Sends and moves the sprites of a stream | `00526410`, `00527480` |
| Sends and moves the sprites of a cloud | `00526dd0`, `00527a80` |
| Advances the frames of their sprites, and draws them | `00525500`, `00525970` |
| Draws a glow | `0051f310` |
| Gives a kind of effect its trail | `0051fab0` |
| Leaves, runs and draws the puffs of a trail | `0051f760`, `0051f3c0`, `0051f500` |
| Makes the model of an effect, and draws it | `0051ffe0`, `0051fec0` |
| Says where an effect on a creature is, and gives the axes of a socket | `0051f1b0`, `0052db40` |
| Runs and draws the model of a status | `005205e0`, `005209c0` |
| Runs and draws the model about a creature's feet | `00520b30`, `00520d00` |
| Runs and draws the rings that rise | `00521470`, `00521800` |
| Makes the bubbles, makes one, runs and draws them | `0051ecd0`, `0051eaa0`, `0051ede0`, `0051f030` |
| Turns an effect to its target, and flies it | `0051df20`, `0051e240` |
| Says which creature a flight meets, and which one a sprite of a stream | `0050d4f0`, `00527190` |
| Says whether a creature guards, and whether it sends back | `004187f0`, `00418690` |
| Applies the spell of an effect that has ended, and deals the stream damage of one | `0044f740`, `0041f1d0` |
| Gives the spell of an effect to all within reach | `00527bb0` |
| Runs the emitters that go for a creature | `00520f50`, `005211c0` |
| Runs the emitter that turns at its maker | `005231d0` |
| Runs the emitters of a creature that is hurt | `00523640` |
| Makes an emitter | `00485390` |
| Moves, aims or stops an emitter | `0048a630` |
| Runs an emitter and its particles | `00484290` |
| Fades a particle | `00485250` |
| Draws the particles of an emitter | `00489cd0` |
