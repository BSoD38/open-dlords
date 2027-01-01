# Effects in this engine

This page says what is built so far, and what does not yet look or work as it does in the game.

Part of [effects](README.md), which lists the other pages on the subject.

`odl::effects::Emitters` holds the emitters and their particles. `odl::effects::EffectSystem` holds the effects with
what they show:

- it launches an effect of an `EffectKind`, which is the game's number,
- it runs the effect with the emitters that follow it, and makes the emitters of its end,
- it gives the billboards of a frame in the order to draw them, its bolts of lightning and its models.

It launches the 120 kinds of [the table](README.md#every-kind-of-effect) and refuses the other numbers. The beam that
lasts has no end of its own and ends when it is told to, at once. `EffectSystem` ends a stream or a cloud itself, with
the last of its sprites.

A `Billboard` with two axes is a flat quad or a quad of a beam. An `EffectModel` has the number of a model, where it is,
how it is turned, its scale and its opacity, and `odl::render::ModelRenderer` draws it as an instance.

An effect is launched with a `Bound`: the creature that made it, the creature that it is on or goes for, and the socket.
A creature goes by the number that the game gives it. Every frame the effects ask a `Surroundings` for what they need of
the world:

- the `Body` of a creature, which is its position, its heading, its height, the radius of its kind and whether it is
  alive,
- the transform of a socket of that body,
- the surface of the water over a place and the ground under one,
- the creature that something flying meets, and how it guards,
- whom a creature fights.

`odl::simulation::Simulation::surroundings` answers for the creatures, and `odl::scene::LevelScene` and `OverworldScene`
add the rest, once the creatures have moved and have their poses for the frame. `scene::socket_transform` is where a
socket of a posed body is, which [the emitters of a creature](carried-emitters.md#the-emitters-of-a-creature) need as
well. An `EffectModel` at a socket has the socket's transform. The model of kind 30 says since when it is switched on or
off, which `odl::scene::Effects` plays with the model's animations as it does for a prop.

A kind that the game holds on a creature, the model or the rings of a status, stays until `EffectSystem::end` is called
for it or its creature is dead or gone, and then fades out over its two seconds. `odl::scene::EffectsOfStatuses`
launches and ends those of a list of `odl::simulation::StatusVisual`.

**What carries a spell flies in the simulation.** `odl::simulation::SpellFlights` launches the effect of a spell, moves
it with each step of the simulation, and says where its spell arrives and whom it touches with what share of the damage.
It draws nothing. An `effects::ActiveEffects` moves its missiles, beams and emitters and an `effects::Flow` its sprites,
the same two that move a drawn effect.

The simulation asks for the drawn effect of each launch among its `effect_launches`, with the number of the flight in
`Bound::flight`. Such an effect is not moved by itself. It goes where its flight is and shows the sprites of that
flight, so both end at the same place.

`odl::render::BillboardRenderer` draws billboards. It draws a `Lightning` from the two ends and the two tangents of its
curve: the vertex shader places the strip, and the pixel shader adds the core and the glow in one draw.

[The viewer](../../viewer/effects.md) launches any of those kinds from its camera, and the kinds of a creature on the
creature that it looks at. The viewer's `--emit` makes an emitter of any kind in front of the camera.

An emitter made with `EmitterSetup::lasting` is a prop's. `odl::level::carried_emitter` says which emitter a prop has
and where, and `odl::scene::Effects` makes those of the props of a level and of the overworld.
`odl::effects::ParticleLighting` is what lights the particles of a lit kind, which `odl::scene` gives by the lights of a
level or the hour over the overworld.

This is what differs from the game:

- **A fixed step for the particles.** The game runs its particles once for every frame that it draws, and what flags
  0x8000 and 0x10000 and the gravity do depends on how many frames that is. Here the emitters take 60 steps a second
  whatever the frame rate, which shows what the game shows at 60 frames a second. Between two steps a particle is drawn
  where its speed takes it, so that it moves with every frame drawn.
- **Every light that reaches the emitter lights its particles**, not only two of them, so that nothing changes at once
  when another light becomes the brighter. A particle is still as bright as the brightest of them.
- **Effects, sprites and trails move with the frame**, in slices of a sixtieth of a second at the most, so that a long
  frame leaves its puffs and its particles all along the path.
- **No limits.** There are as many emitters, particles and puffs as are made, where the game holds 128 emitters, 4,096
  particles and 47 puffs for an effect. The same goes for streams, where the game holds 32 of 128 sprites, which no kind
  fills.
- **A creature is a cylinder** to a missile and a beam, as wide as it is to a creature that walks into it, where the
  game tests the triangles of the posed model.
- **A sprite's damage does not depend on the frame rate.** The game multiplies the damage
  of a spell that is counted by the second by the length of the frame in which the sprite
  lands. Here that is a sixtieth of a second.
- **A stream sways and a cloud travels by the clock.** The game moves both only in a frame that sends a sprite, so how
  fast they move depends on how many frames it draws. Here they move all the time, by what that comes to at 60 frames a
  second: 1,024 units a second for the kind that sends a sprite every 15 ms, and that times a sixtieth of a second over
  its interval for a kind that sends them farther apart.
- **A sprite that keeps one frame** has its frame picked at random, where the game takes it from the sprite's place in
  its record.
- **Textures at their full size.** The two textures that the game makes at a quarter of their size are not made smaller.
- **Drawn last.** The billboards are drawn after everything else of the frame, water included, after the models of the
  effects and after the lightning, all of which the game draws among them. The effects come effect by effect in the
  order they were launched: the glow, the sprite, then the puffs of the trail. The sprites of the streams and the clouds
  come next and the particles of all the emitters last, which is the game's order of the three.
- **Which direction a surface faces** is worked out from where the surface stops two more lines beside the particle's
  path. This is needed because the thing that stops a flying effect here only says where.
- **A blend mode is a blend state**, and the added mode is an addition outright. The alpha test is done in the pixel
  shader, and the texture coordinates are scaled there to end on the last texel.
- **A model that flies straight up or down** points that way, where the game turns it over.
- **Its own random numbers**, one sequence that starts the same in every run.
- **A ring widens by its age**, not by steps of a frame: its half size is what the game's steps add up to at any frame
  rate, 512 + 10,922.7 × (1 − e^(−3 × seconds)).
- **The beam of a set reach is cut into quads as the other beams are**, where the game draws it as one quad. The beam is
  of one colour, so it looks the same.
- **A quad that does not face the view plane is clipped by the view's frustum**, and so is lightning, where the game
  clips the quad at 256 and at 49,152 units ahead as well.
- **The lights of a lit emitter** are picked as those of an object are, and the first two are kept. That is the game's
  pick too, unless two special lights reach one emitter. The game then leaves out the dimmer one, and this engine ranks
  it with the others.
- **The emitters of props all run**, in view or not, where the game runs one only in a frame that draws its prop. The
  particles of an emitter are left out of the frame when the box around their sprites lies outside the view frustum.
- **The emitters of props are run ahead in steps.** Where the game runs the emitter of a new prop once, for a frame of 3
  seconds, `odl::scene` has it take the 180 steps of that time, including those of the two kinds that the game leaves
  out.
- **What launched an effect says when its status is over.** The game looks at the statuses of the creature every frame.
  Here a kind that goes with a status is held until it is ended, and an effect launched on no creature stays where it is
  put. A creature that is alive stands for one whose state is under 3.
- **A missile that meets nothing** is dropped after 30 seconds.
- **An emitter departs from its kind.** The game writes a direction, a speed and a time into the definitions of kinds 11
  and 54, which every later emitter of those kinds then has. Here `EmitterSetup` gives them to the one emitter, and the
  kinds stay as imported.
- **A bubble rises straight**, as the game's does at more than some eleven frames a second. In a level the water over it
  is looked for 64 units at a time and then to within a unit, where the game traces up to the surface of the liquid.

What is not done:

- Flag 0x100000 changes nothing: the renderer draws without multisample antialiasing.
- The game's own scenes launch what these show: a spell and a magic weapon, a status and a condition, a hit, a door that
  hurts somebody and a player under water. The viewer launches any kind.
- A spell applies where its missile stopped, also for the kinds that the game first moves 256 units nearer the camera.
- Over the overworld a socket is found only on a creature that is animated, within the distance that its poses are
  worked out. Farther off the effect is at the creature's position.
- A model of an effect does not fade with its distance, and over the overworld the lights that props carry do not reach
  it. Of the models that are drawn only model 0 is lit.
- Kind 21 is put where it is launched. The game first places it as it does a beam.
- The emitter that one kind of prop gets one time in two.
- What Steam does differently with [the models of the statuses](kinds.md#models): the engine uses the Collector's
  Edition's behaviour for both versions. Kind 34 flies at Steam's speed only where it carries a spell.
