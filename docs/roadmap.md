# Roadmap

## Guiding decisions

- **Clean-room.** The engine is new code that loads the user's own game files. No game
  assets, proprietary DLLs or decompiled original code enter the repository.
- **C++20**, CMake, SDL3 for windowing and input, Vulkan for rendering (MoltenVK on macOS),
  miniaudio for sound.
- **Established libraries** for low-level work, such as the Vulkan Memory Allocator for GPU
  memory, in place of code of our own. Dear ImGui draws the windows of developers' tools.
- **Platforms.** Windows, macOS and Linux are first-class. Console homebrew and other
  unofficial ports are bonuses once everything else is complete.
- **Layering.** Data, rules and rendering stay separate, so a ruleset (Collector's Edition
  or Steam) can be swapped without touching the renderer.
- **Ghidra** is a first-class tool for developers in every phase. Findings are written up
  in `docs/`. Players never need it.
- **Import once.** Data that the original keeps inside its executable is imported into the
  engine's own files at first run. The running engine never opens the executable.
- **Resident memory.** What play needs often or at once is loaded when the game starts and stays in
  memory until it ends (`ModelLibrary::load_resident`).
- **Saved games** have a [format of the engine's own](formats/engine-saves.md). Those of the
  original can be loaded, and the original does not have to read the engine's.

## Phase 0: tooling and groundwork

- [x] Repository layout, CMake build, test harness
- [x] Collector's Edition vs Steam inventory ([inventory.md](inventory.md))
- [x] Ghidra project and helper scripts ([reverse-engineering.md](reverse-engineering.md))
- [x] Format documentation index ([formats/README.md](formats/README.md))

## Phase 1: read every format, then view it

- [x] String tables, text paks, NPC script paks, script listings
- [x] AL8/AL4 textures
- [x] NPC script bytecode: instruction encoding and disassembler
- [x] Fonts: the bitmap fonts and their palettes, and the atlas fonts of the Steam release
      ([formats/fonts.md](formats/fonts.md))
- [x] Data tables: NPCs, monsters, treasure, treasure lists, monster sounds
      ([formats/data-tables.md](formats/data-tables.md))
- [x] Item table, which the executables build in code: imported into the engine's own file
      by a built-in x86 interpreter ([formats/item-table.md](formats/item-table.md))
- [x] Item table: field meanings read from the routines that use them
- [x] Item table: remaining fields and flags, and one record layout in `items.odl` for both
      releases
- [x] Remaining fields of the monster and prop tables: every byte of a record named with
      the routines that read it, or listed as read by nothing
      ([formats/data-tables.md](formats/data-tables.md#d6monsdat))
- [x] Scene tables of each segment and the event scripts they call: layouts and readers
      ([formats/scene-tables.md](formats/scene-tables.md))
- [x] Segment table, which the executables hold as code: the levels of each segment and
      where they are placed, imported by running the segment loader
      ([formats/segment-table.md](formats/segment-table.md))
- [x] Segment settings that the loader passes to routines: water texture, view distance
      and fog of each segment, which differ between the releases, imported with the levels
- [x] Where the player arrives in each segment, and on the overworld by entry number,
      imported by running the game's arrival routine
- [x] The colours of the fog for each colour rule and the daylight of each hour, imported
      by running the game's colour routine
- [x] The settings that the frame routine gives single levels of a segment, imported by
      running it for each level
- [x] Segment settings held elsewhere: the fog and the sky of a camera under water, as
      rules of the engine, and the random encounters that the loader stores straight into
      globals, imported
      ([formats/segment-table.md](formats/segment-table.md#changes-while-a-segment-runs))
- [x] Configuration and key bindings: the options of `gameopt.dat` and `config.dat`, the
      console with its commands and the names of its keys, and the engine's own
      `settings.json`, which the game program makes of them
      ([formats/configuration.md](formats/configuration.md))
- [x] Level files: BSP/BOL, TWD, NVS, LF/LS, LGT, INT, L2N, RGB
      ([formats/level.md](formats/level.md))
- [x] How the game draws the walls of a level: which faces, their texture and lightmap
      coordinates, the mip levels and the render states
      ([systems/level-drawing.md](systems/level-drawing.md))
- [x] Level files: the doors of a level, how the game moves them and draws them moved
      ([formats/level.md](formats/level.md#doors),
      [systems/level-drawing.md](systems/level-drawing.md#doors))
- [x] Level files: the faces of water and lava, and how the game's shaders draw them
      ([systems/level-drawing.md](systems/level-drawing.md#water))
- [x] The moving lights of a level, the light the player carries, and the fog
      ([systems/level-drawing.md](systems/level-drawing.md#moving-lights),
      [systems/level-drawing.md](systems/level-drawing.md#fog))
- [x] The moving lights that the player does not carry. Those of the effects that are lit:
      the eight kinds, the light each gives the walls, the ground and the models, how long
      each lives and what it leaves ([systems/effect-lights.md](systems/effect-lights.md)).
      Those of the objects that events set circling
      ([systems/level-drawing.md](systems/level-drawing.md#the-lights-of-what-circles))
- [x] The effects themselves: the list of their textures and the kinds of particle emitter,
      imported from the executables ([formats/effect-table.md](formats/effect-table.md)),
      and how the game draws their sprites, glows, trails and particles
      ([systems/effect-drawing.md](systems/effect-drawing.md))
- [x] The emitters of props, the flames of torches and fires and the columns of shadow:
      which emitter a kind of prop carries and where, imported from the executables
      ([formats/prop-lights.md](formats/prop-lights.md#the-emitter-of-a-kind))
- [x] The emitters that items and creatures carry, and the events that stop and start the
      emitter of a prop ([systems/carried-emitters.md](systems/carried-emitters.md))
- [x] The particles that circle their emitter, those drawn as rings of sprites, and those
      that are lit or drawn in order of depth
      ([systems/effect-drawing.md](systems/effect-drawing.md#emitters-and-particles))
- [x] The kinds of effect that are sprites and emitters at a place and give no light:
      eleven missiles, thirteen that are emitters and nothing else, a second burst and a
      wide sprite ([systems/effect-drawing.md](systems/effect-drawing.md#the-kinds-that-are-not-lit))
- [x] The kinds of effect that are flat rings and beams, with the quads that do not face
      the camera ([systems/effect-drawing.md](systems/effect-drawing.md#rings))
- [x] The models of the effects: the one that flies, and those of a creature's statuses at a
      place ([systems/effect-drawing.md](systems/effect-drawing.md#models))
- [x] The kinds of effect that are on a creature or follow one, the flat quads on a
      creature among them
      ([systems/effect-drawing.md](systems/effect-drawing.md#rings-that-rise))
- [x] The kinds of effect that are streams and clouds of sprites
      ([systems/effect-drawing.md](systems/effect-drawing.md#streams-and-clouds))
- [x] The kinds of effect that are lightning
      ([systems/effect-drawing.md](systems/effect-drawing.md#lightning))
- [x] What launches each kind of effect: read and written down, not run
      ([systems/effect-launching.md](systems/effect-launching.md))
- [x] Level files: the waypoints' flags for doors, water and lava, the last two of which come
      from the liquid leaves ([systems/creature-behaviour.md](systems/creature-behaviour.md#wandering))
- [x] Level files: waypoint flag `0x08`, which keeps a creature on its way to the waypoint,
      and the leaves of contents −4, which are open space to the game
      ([systems/creature-behaviour.md](systems/creature-behaviour.md#the-way-there),
      [formats/level.md](formats/level.md#leaf))
- [x] Overworld terrain: heights, water, quadtree, textures, scenery and placed objects
      ([formats/terrain.md](formats/terrain.md))
- [x] Sprite kinds, imported from the table in the executables
      ([formats/sprite-kinds.md](formats/sprite-kinds.md))
- [x] Overworld terrain: how the editor computed a node's roughness, flag `0x04` of the
      scenery, which nothing reads, the editor's `TERRDATA.TOB`, and what the Steam release
      does to the scale and the width of some props of the scenery
      ([formats/terrain.md](formats/terrain.md#roughness),
      [systems/terrain-drawing.md](systems/terrain-drawing.md#a-prop))
- [x] How the game draws the overworld's ground, roads and water: a tile's triangles and
      texture coordinates, the colour of a point, the daylight and the fog
      ([systems/terrain-drawing.md](systems/terrain-drawing.md))
- [x] How the game makes and lights the props of the overworld's scenery, and when it
      draws them ([systems/terrain-drawing.md](systems/terrain-drawing.md#the-scenery),
      [systems/model-drawing.md](systems/model-drawing.md#the-sun))
- [x] How the game draws the sprites of the overworld's scenery, its ground cover
      ([systems/terrain-drawing.md](systems/terrain-drawing.md#the-ground-cover))
- [x] How the game makes and lights the props placed on the overworld by hand
      ([systems/terrain-drawing.md](systems/terrain-drawing.md#what-is-placed-by-hand))
- [x] How the game draws the sky: its stars, its moon and its clouds, over the overworld
      and over the levels that have one ([systems/sky-drawing.md](systems/sky-drawing.md))
- [x] How the Steam release draws its models of the sky, with the table of their names
      imported ([systems/sky-drawing.md](systems/sky-drawing.md#the-steam-releases-sky-of-models),
      [formats/sky-model-table.md](formats/sky-model-table.md))
- [x] The weather of the Steam release beyond the model of its sky and the colour of its fog:
      there is none, and the dome's light under water
      ([systems/sky-drawing.md](systems/sky-drawing.md#the-steam-releases-sky-of-models))
- [x] The game's camera: its perspective projection and the zoom of each release
      ([systems/camera.md](systems/camera.md))
- [x] Where the game's camera is placed and how it follows the player
      ([systems/camera.md](systems/camera.md#following-the-player))
- [x] How the game draws the light of light sources on the overworld: on its ground, its
      water, its ground cover and what stands on it, and the light the player carries
      there ([systems/terrain-drawing.md](systems/terrain-drawing.md#lights),
      [systems/model-drawing.md](systems/model-drawing.md#the-sun))
- [x] The table of models inside the executables, imported: the file, scale, animations
      and leaf sprites of each model ([formats/model-table.md](formats/model-table.md))
- [x] The light factors in that table, and from the code the kinds of prop that are lit by
      them and the factors of everything else
      ([formats/prop-lights.md](formats/prop-lights.md#the-light-factors-of-a-kind))
- [x] The lights that the executables give props in code, imported: the position, colour and
      range of each ([formats/prop-lights.md](formats/prop-lights.md))
- [x] The lights that props paint on the walls of a level, imported with those they carry
      ([systems/level-drawing.md](systems/level-drawing.md#the-light-that-props-paint))
- [x] The body types of creatures and NPCs, which the executables set up in code,
      imported: the model, scale and animations of each, and the animations of each weapon
      stance ([formats/body-table.md](formats/body-table.md))
- [x] Granny GR2 models and animations: the container, both compression schemes, meshes,
      skeletons, materials and animation curves ([formats/gr2.md](formats/gr2.md))
- [x] Granny GR2: the textures compressed inside the files
      ([formats/gr2.md](formats/gr2.md#compressed-textures))
- [x] What the name of a model's texture changes in how it is drawn, with the names the
      executables list imported ([formats/texture-rules.md](formats/texture-rules.md))
- [x] Granny GR2: evaluating a curve at a given time, as Granny does
      ([systems/model-drawing.md](systems/model-drawing.md#playing-an-animation))
- [x] Granny GR2: the curves of the Steam release's sky domes
      ([formats/gr2.md](formats/gr2.md#the-curves-of-the-newest-tag))
- [x] How the game draws a model: the pose, the world transform, the two passes and the
      texture of each group ([systems/model-drawing.md](systems/model-drawing.md))
- [x] Standalone viewer: a model as its first animation starts ([viewer.md](viewer.md))
- [x] Standalone viewer: a model playing its animations ([viewer.md](viewer.md#animations))
- [x] Standalone viewer: a body type with the animations the game gives it
      ([viewer.md](viewer.md#body-types))
- [x] When the game plays which animation of a creature, read from the Collector's Edition
      ([systems/creature-animation.md](systems/creature-animation.md))
- [x] The table of actions imported from both releases: the animation of each action, the
      way it is played and its easing ([formats/action-table.md](formats/action-table.md))
- [x] Animations blended as the game blends them: one over another, eased in and out
      ([systems/creature-animation.md](systems/creature-animation.md#blending))
- [x] Standalone viewer: a body doing the game's actions ([viewer.md](viewer.md#actions))
- [x] What the creatures of a level do while nobody is near: they wander by the waypoints,
      and NPCs go where their scripts send them, on the levels of the standalone viewer
      ([systems/creature-behaviour.md](systems/creature-behaviour.md))
- [x] The same for the NPCs of the overworld, on its ground and on the floors of what is
      built there
- [x] Creatures colliding with each other and with the props, and finding their way around
      them on a thread of its own
      ([systems/creature-behaviour.md](systems/creature-behaviour.md#collisions))
- [x] Dormant creatures waking as in the game: by events, out of the ground, by their scripts
      and by being spoken to
      ([systems/creature-behaviour.md](systems/creature-behaviour.md#waking))
- [x] Creatures noticing the player and going after it, with the camera of the standalone
      viewer for the player
      ([systems/creature-behaviour.md](systems/creature-behaviour.md#noticing))
- [x] An NPC with what it wears, each piece a model of its own attached to the body's
      bones ([systems/monsters-and-items.md](systems/monsters-and-items.md#dressing))
- [x] Standalone viewer: the walls of a level with their textures
      ([viewer.md](viewer.md#levels))
- [x] Standalone viewer: a level's lighting, from its lightmaps as the game maps them
- [x] Standalone viewer: the props placed in a level, each where the game places it
- [x] How the game lights a model: the lights it chooses for an object and the sums of
      its shaders ([systems/model-drawing.md](systems/model-drawing.md#the-light))
- [x] Standalone viewer: the lights of a level's files on its props
- [x] Standalone viewer: the lights that props carry
- [x] Standalone viewer: the light factors that some kinds of props have for themselves
- [x] Standalone viewer: the props of a level set down on its floors as the game sets them
      down ([formats/level.md](formats/level.md#props))
- [x] When the game plays which animation of a prop, read from the Collector's Edition
      ([systems/prop-animation.md](systems/prop-animation.md))
- [x] Standalone viewer: the animations and states of props: what loops, what turns on
      and off, and the second model of what breaks ([viewer.md](viewer.md#levels))
- [x] Standalone viewer: the light the player carries and a level's fog
- [x] Standalone viewer: a level's doors, opening and shutting
- [x] Standalone viewer: a level's water and lava
- [x] Standalone viewer: the overworld's ground, roads and water, in the light of the hour
- [x] Standalone viewer: the props of the overworld's scenery, lit by the day
- [x] Standalone viewer: the leaves of trees and bushes, in the wind
- [x] Standalone viewer: the overworld's ground cover, swaying in the wind
- [x] Standalone viewer: the props placed on the overworld by hand: its towns, bridges and
      camps
- [x] Standalone viewer: the sky over the overworld and over the levels under it: stars,
      moon and clouds by the hour ([viewer.md](viewer.md#the-sky))
- [x] Standalone viewer: the Steam release's models of the sky, by the hour and a weather
      to choose, each fading in over the one before ([viewer.md](viewer.md#the-sky))
- [x] Standalone viewer: the game's field of view in a level and over the overworld
      ([viewer.md](viewer.md#the-camera))
- [x] Standalone viewer: the monsters and the items placed in the levels and on the
      overworld, each where the game puts it
      ([systems/monsters-and-items.md](systems/monsters-and-items.md))
- [x] Standalone viewer: what a monster wears and holds, each piece attached to its bone,
      and the mirroring of every second monster
      ([systems/monsters-and-items.md](systems/monsters-and-items.md#what-a-monster-wears-and-holds),
      [formats/attachment-table.md](formats/attachment-table.md))
- [x] Standalone viewer: the texture swaps on a monster's body by what it wears, and the hair
      of a body type that the game dresses as the player
      ([systems/monsters-and-items.md](systems/monsters-and-items.md#texture-swaps-on-a-body),
      [formats/body-texture-table.md](formats/body-texture-table.md))
- [x] Standalone viewer: the light the player carries over the overworld, on the ground,
      the water, the ground cover and what stands there, and the lights that the placed
      props carry ([viewer.md](viewer.md#the-overworld))
- [x] The skins, the faces and the hair that the player picks for their character: the textures
      and the hair of every look imported, the rules of the two, and the viewer's body type view
      with a look
      ([systems/monsters-and-items.md](systems/monsters-and-items.md#the-looks-of-a-player-character),
      [formats/body-texture-table.md](formats/body-texture-table.md#the-textures-of-a-player-character),
      [formats/attachment-table.md](formats/attachment-table.md#the-hair-of-a-look))
- [x] Renderer: skinning in the vertex shader, so that a model's vertices never change and
      lie in GPU memory, where those of the terrain and of a level's walls are, and each
      instance of a model has a pose of its own
- [x] Renderer: the memory of buffers and images sub-allocated from large blocks by the
      Vulkan Memory Allocator
- [x] Renderer: uploads to the GPU recorded and submitted with the next frame, which does
      not wait for them; blocks of terrain read and built on a thread of their own
- [x] Renderer: models outside the view frustum culled, the others drawn front to back, and
      the rigid meshes of a model's instances drawn instanced
- [x] Renderer: reversed depth, from far to near, which stays precise far away
      ([viewer.md](viewer.md#parts))
- [x] Resident memory: the body types of player characters, the models and the textures of effects,
      and the props and body types that five or more levels or blocks of the overworld have, each with
      its animations, loaded when the game starts and kept until it ends
- [x] The model of an item that is dropped in mid-play, and those of what the player puts on, read on
      another thread, so that opening a chest, breaking a crate or changing gear never pauses play

## Phase 2: reverse-engineer the logic

- [x] NPC script VM, first pass: execution model, state, and what each used instruction
      and function does ([systems/npc-scripts.md](systems/npc-scripts.md))
- [x] Compare the Steam script interpreter with the Collector's Edition one
- [x] NPC script VM, second pass: the behaviour modes, the helper routines and what a saved
      game has of a script ([systems/npc-scripts.md](systems/npc-scripts.md))
- [x] Treasure rolls and shop stock ([systems/treasure.md](systems/treasure.md))
- [x] Scene logic, first pass: areas, specials, switches, traps, triggers and how events
      run ([systems/scene-logic.md](systems/scene-logic.md))
- [x] Scene logic, second pass: the locks, the traps and their screen
      ([systems/scene-logic.md](systems/scene-logic.md#traps)), and what every instruction of
      an event does ([systems/event-instructions.md](systems/event-instructions.md))
- [x] Random encounters: the tables of the executable they are spawned from, and the routine
      that spawns them ([systems/random-encounters.md](systems/random-encounters.md),
      [formats/encounter-table.md](formats/encounter-table.md); when the game decides on
      one is in [formats/segment-table.md](formats/segment-table.md#the-random-encounters))
- [x] Combat, spell, skill and levelling formulas of both releases, as two rulesets:
      [systems/character-growth.md](systems/character-growth.md),
      [systems/combat.md](systems/combat.md), [systems/spells.md](systems/spells.md) and
      [systems/statuses.md](systems/statuses.md), with the tables of the races, the skills,
      the classes and the spells imported
      ([formats/character-tables.md](formats/character-tables.md))
- [x] Save game format of both releases ([formats/saved-games.md](formats/saved-games.md))
- [ ] Behaviour comparison against the original running under Wine

## Phase 3: playable engine

At its end the whole game can be played in either release, so every system that the game needs
is built in this phase at the latest.

- [x] Run the import at first start and whenever the game's executable changes, into the
      user's data directory ([viewer.md](viewer.md#the-import))
- [x] One folder per version for the import, so that both can sit side by side
- [x] Terrain and BSP rendering, animation, and the collision and pathfinding of creatures
      ([systems/creature-behaviour.md](systems/creature-behaviour.md#what-the-code-here-does))
- [x] The game's own program, `open-dlords`, in which one plays a single character
      ([systems/player-movement.md](systems/player-movement.md#the-game-program))
- [x] Movement and collision of the player, the camera that follows it, and doors that
      push, crush or wait for who is in their way
      ([systems/player-movement.md](systems/player-movement.md))
- [x] Climbing ledges, and the moves of the player that take a skill
      ([systems/player-movement.md](systems/player-movement.md#the-moves-of-athletics))
- [x] Ladders ([systems/player-movement.md](systems/player-movement.md#ladders))
- [x] The Steam release's own numbers for the player's movement
      ([systems/player-movement.md](systems/player-movement.md#the-steam-release))
- [ ] The Steam release's own numbers for the models of the statuses on a creature
      ([systems/effect-drawing.md](systems/effect-drawing.md#models)) and for the fog after a
      change of its view distance
      ([formats/segment-table.md](formats/segment-table.md#open-points))
- [x] Going from level to level and to the overworld as the events have it, events that
      move doors one by one, and events that send a prop of the overworld on a walk
      ([systems/scene-logic.md](systems/scene-logic.md#doors),
      [systems/scene-logic.md](systems/scene-logic.md#what-the-code-here-does),
      [systems/player-movement.md](systems/player-movement.md#the-game-program))
- [x] Seamless overworld: stream terrain segments on a background thread, so crossing a
      segment boundary never pauses play the way the original's "Loading" stall does
- [x] Saving and loading the place of the player, the hour and the state flags, in the
      engine's own format, and loading a saved game of either release into it
      ([formats/engine-saves.md](formats/engine-saves.md))
- [x] What became of each segment that the player has been in, kept while the player is away and
      in a saved game: who is dead, which doors, gates and containers are open, what is broken,
      which triggers have fired, how far each script has come
      ([formats/engine-saves.md](formats/engine-saves.md#what-became-of-a-segment))
- [ ] The rest of a saved game, as the engine comes to have it: the NPCs and what they
      carry. The player that is played is in it with what it is, has and knows
      ([formats/engine-saves.md](formats/engine-saves.md#the-character-of-a-player)). Each
      character has saved games of its own, with a name, a time and a screenshot
      ([formats/engine-saves.md](formats/engine-saves.md#the-files-of-the-saved-games)). Left:
      saving under a name, which waits for the menu in play, and an autosave
- [ ] Script VM, dialogue, quests, inventory. The NPCs talk with the player that is played:
      messages, questions and their replies, topics, items and gold given and taken, quest values,
      and what a script asks about another creature
      ([systems/npc-scripts.md](systems/npc-scripts.md#what-the-code-here-does)). With that the
      opening runs from the messenger to the sewer under Fargrove. A new character has the kit of
      its class ([systems/character-growth.md](systems/character-growth.md#the-kit)). The goblins on
      the way strike it, less for what it wears of that kit and not at all through the shield that
      it holds up, and it dies of that or strikes them dead with the weapon of it
      ([systems/combat.md](systems/combat.md#what-the-code-here-does)). It is drawn in what it wears
      and holds
      ([systems/monsters-and-items.md](systems/monsters-and-items.md#what-a-player-wears-and-holds))
- [ ] The rest of what the scripts of the NPCs do. An instruction that the engine does not have is
      passed over and a function that it does not have gives 0, both without a word, so a quest can
      take the wrong turn unnoticed. Left: the attributes and the heraldries that a
      script gives, and how it heals its NPC; further classes;
      the flags and the timers of the world; what an NPC puts on, which way it turns at once, and
      the props that it moves; whether a player is in a fight or in a given level; and the riddle of
      script 84. Trade waits for the shop, and the choice of a heraldry for its screen
      ([systems/npc-scripts.md](systems/npc-scripts.md#instructions))
- [ ] The rest of a fight hand to hand: the skills that add to an attack as a status does
      (Sneak, Backstab, Critical Strike, Inflict Wounds, Crushing Blow). A player has its
      combos by the direction it steps in, its attack in a jump, their finishers, its second
      weapon, and the skills of its weapons, Kung Fu, Parry and Iron Will, and every body type
      has its own attacks, with its second weapon and in a leap as well
      ([systems/combat.md](systems/combat.md#the-moves-of-each-body-type)). What is there and
      what is not is in [systems/combat.md](systems/combat.md#what-the-code-here-does)
- [ ] Shooting and throwing, by players and by creatures: the
      [missiles](systems/combat.md#a-missile), [area damage](systems/combat.md#area-damage).
      Creatures and the player character shoot and throw, magic weapons among them, and a
      missile lands on whom it meets. Left: the arrow in a player's hand, a missile that
      stays in whom it hit, and the sounds
      ([systems/combat.md](systems/combat.md#what-the-code-here-does))
- [ ] What creatures do besides striking, holding up a shield and [stepping aside and
      back](systems/creature-behaviour.md#steps-aside-and-back). They
      [leap](systems/creature-behaviour.md#leaping) and strike in the air, [stay
      with](systems/creature-behaviour.md#staying-with-another-creature) the creature or the
      player that a script names, and [steal gold](systems/creature-behaviour.md#stealing) and
      run off with it. They [fall](systems/creature-behaviour.md#falling), also off a ledge
      that a hit pushes them over, [fly](systems/creature-behaviour.md#flying) and
      [swim](systems/creature-behaviour.md#swimming). Left: the steps on their way, the line
      of text and the fade of a theft, and going after and fighting other creatures and not
      the player alone
      ([systems/creature-behaviour.md](systems/creature-behaviour.md#what-the-code-here-does))
- [x] Loot: the [treasure](systems/treasure.md#what-the-code-here-does) that a container, a broken
      prop and the dead hold, and picking up what lies in the world
- [x] Putting on, taking off and changing what is worn, the weapon in the hand and the stance with a
      bow, what worn items add to a fight, and the potions of health and mana
      ([systems/inventory.md](systems/inventory.md#what-the-code-here-does))
- [ ] The rest of using what is carried: revival, ammunition, and a place where the player sees and
      fills the quick slots. Their keys work, and potions, cures, scrolls, crystals, runes, reagents
      and the spells that gear holds do
      ([systems/spells.md](systems/spells.md#what-the-code-here-does),
      [systems/ui-quick-slots.md](systems/ui-quick-slots.md#what-the-code-here-does))
- [ ] What picking an item up brings besides the item: its text, and items that fly to where they fall
      ([systems/treasure.md](systems/treasure.md#what-the-code-here-does))
- [x] The [make of a find](systems/treasure.md#how-a-find-is-made) in the Steam release, and the
      [wear](systems/combat.md#wear) of shields, of the armour of a player and there of weapons,
      with what a worn one still does
- [ ] The rest of the condition and the quality of an item: repairs, and what gear adds to the
      critical hits, the power and the influence
- [ ] Buying, selling and training, with the [stock of the shops](systems/treasure.md#shop-stock)
      ([systems/npc-scripts.md](systems/npc-scripts.md#trade-and-training))
- [ ] Stealing from an NPC, with the skill for it
      ([systems/character-growth.md](systems/character-growth.md#the-skills)), and telling the NPC's
      script of it, as nearly every script has an answer
- [ ] The growth of a player by the rules of each release. The player that is played earns by its
      kills, levels up, spends its points on attributes and skills on a page of its own, and
      gains experience in the skill of its weapon. Left: further classes, skill experience from
      other deeds, the awards and the heraldries got in play
      ([systems/character-growth.md](systems/character-growth.md#what-the-code-here-does))
- [x] Statuses and conditions, those that shield, poison, and what a burn or a frost does among them,
      and drowning ([systems/statuses.md](systems/statuses.md#what-the-code-here-does))
- [x] Healing by itself ([systems/statuses.md](systems/statuses.md#healing-by-itself))
- [ ] What goes with them: resting, coming back from death, and the flames, the
      frost and the stone that show on a body
- [x] Spells, cast by players and by creatures, with what they summon
      ([systems/spells.md](systems/spells.md#what-the-code-here-does))
- [ ] A clock that goes on in play, and with it day and night. The hour stays what it was at the start
      or in the saved game
- [ ] The spells that wait for something else: Time Warp for that clock, and Resurrection for the dead
      that can be brought back
- [x] Props of the overworld that turn, open and break, as those of a level do
      ([systems/prop-animation.md](systems/prop-animation.md#what-the-code-here-does))
- [ ] Random encounters: the overworld and the levels have them, an event or one of two items
      turns them on and off, a talk holds them off, and each creature is made stronger by the
      difficulty and by its encounter. Still to do: the creatures that an event asks for on a
      level where the player is not
      ([systems/random-encounters.md](systems/random-encounters.md#what-the-code-here-does))
- [ ] The rest of what events do: the film at the end
      ([systems/event-instructions.md](systems/event-instructions.md#what-the-code-here-does)),
      and the screen of a lock or a trap for an item that lies in the world
      ([systems/scene-logic.md](systems/scene-logic.md#what-the-code-here-does))
- [ ] More than one player character
- [ ] The map that uncovers itself as the player goes
      ([formats/saved-games.md](formats/saved-games.md#the-maps))
- [ ] UI layer with swappable skins (Collector's Edition, Steam, widescreen-safe), each part
      of it in the skin that the player asks for ([systems/ui.md](systems/ui.md)). The roles,
      the setting, the choice of a part, the reading of the art and the drawing of sprites
      and of text are there. So are these parts:
  - Of both versions: [the pack, the worn gear and the character](systems/ui-pages.md), the screen
    of a lock or a trap, [the message box](systems/ui-menus.md) and
    [the mouse pointer](systems/ui-hud.md#the-mouse-pointer)
  - Of the Collector's Edition: the status bar and the compass
  - Of Steam: the player frame with its portrait and its breath meter, the cast bar and
    [the notices](systems/ui-notices.md)
  - Of this engine's own: a breath meter

  Drawn and tested, and not yet in the game: the message bar and the menu in play of the Collector's
  Edition, and the action bar, the combat text and the menu in play of Steam. Read and not yet
  drawn: [the quest log](systems/ui-quests.md), [the
  conversation](systems/ui-conversation.md) and [the target](systems/ui-hud.md) of Steam. Until the
  parts of the two skins are there, the game program has [plain
  windows](systems/player-movement.md#the-windows) for a new character, the saved games, a
  conversation, the quests, loot and the spells
- [x] The [screen of a lock or a trap](systems/scene-logic.md#the-screen-of-a-lock-or-a-trap), in
      that UI layer: both versions' screens, played with the mouse
      ([systems/ui.md](systems/ui.md#the-lock-screen))
- [ ] A main menu: a new game, the saved games, the options and the way out, shown at the start, on
      leaving a game and after its end. Without one the program opens the window for a new character,
      and it takes a restart to make another, or to load another's saved game once the player has
      a quick save ([systems/ui.md](systems/ui.md#not-there-yet))
- [ ] The rest of the audio: the sounds of animations, attacks, casts and effects, and the voices
      of the creatures and the player. Doors, props, events, the interface, ambience, speech and
      music are heard ([systems/audio.md](systems/audio.md#the-steps))
- [ ] Video playback
- [ ] Multiplayer between copies of this engine only: direct IP and LAN first, then an
      optional Steamworks backend. Interoperating with the original clients is a non-goal.
      The host's saved game has everything of every player, what each has seen of the maps
      and has on its quick keys included, so a player can join from any computer and an older
      saved game takes every player back. The maps must stay cheap to send: one bit a cell,
      packed, once when a player joins or enters a segment, and after that only the cells
      newly uncovered, gathered over a few seconds. The overworld is 1.2 MB as the Steam
      release stores it, 140 KB at a bit a cell as the Collector's Edition does, and less
      than 1 KB packed in the saved games at hand

      The host can load a saved game in the middle of a session, and every player goes into
      it without being asked:
      - Joining and loading are the same step: the host sends the whole state as a saved game
        (`odl::data::Save`), and the player starts from it with `Play::load`. A join does it
        for one player, a load for all of them. A player who is on the map of the saved game
        keeps its walls and models
      - The host checks the file before it tells anyone. If it refuses the file, the session
        goes on as it was
      - Every load gives the session a new number, and every message carries that number.
        Messages with an old number are dropped, so that an attack or a pick-up from before
        the load does nothing in the loaded game
      - The game stands still, with a notice, until every player has loaded. One who takes too
        long does not hold up the others, and comes in when ready, as one who joins does
      - The host alone decides what happens in the world, dice included. The players'
        computers never have to roll the same numbers
      - A player takes the character that has the [`id`](formats/engine-saves.md) of theirs. A
        character whose player is away stays in the file and not in the world. A player whose
        character is not in the file comes in as one who joins for the first time
      - Only the host saves and loads

## Phase 4: beyond parity

- [ ] Per-feature switches between Collector's Edition and Steam rules, UI, levelling and
      content. The movement, the random encounters, the locks and what the dead leave can be of
      either version ([systems/rulesets.md](systems/rulesets.md)). Left: the fight, the spells and
      the levelling, which rest on the character sheet and the tables of the version
- [ ] Fixes for what is broken, janky or awkward to play in the original, each a setting of its own
      that is off unless the player turns it on. Of two kinds. The first is what the Collector's
      Edition has wrong and the Steam release put right: the fix is the Steam release's rule, read
      from its routines, which a player of the Collector's Edition can then turn on by itself. The
      second is what both releases have wrong: the fix is our own, and its page says what the
      original does and what the setting does in its place. A candidate is written down here as the
      reading comes across it. Of the first kind so far, and built: running at 45 degrees with the
      body turned that way while forward and a sideways key are held, where the Collector's Edition
      goes all but straight ahead and slides to the side; the setting is `run_diagonally`
      ([systems/player-movement.md](systems/player-movement.md#what-the-code-here-does)). Of the
      second kind, and built: a body that leans to where the player looks also while it hovers and
      fights under water; the setting is `tilt_under_water`
      ([systems/player-movement.md](systems/player-movement.md#what-the-code-here-does)). And a
      camera that orbits a player who stands still, and one that is not eased; the settings are
      `orbit_camera` and `stiff_camera` ([systems/camera.md](systems/camera.md#the-two-settings)).
      And one for what the Steam release alone has wrong: its players heal on while they drown, burn
      or bleed, and so hardly drown; the setting is `damage_stops_healing`
      ([systems/statuses.md](systems/statuses.md#healing-by-itself)).
      Two more of the Steam release's ways with the sideways keys are kept apart from it, each to be
      a setting of its own if it is wanted: running to the side with the body turned a quarter of a
      turn where the Collector's Edition steps aside, and going back at an angle
      ([systems/player-movement.md](systems/player-movement.md#the-steam-release)). To weigh among
      what else the Steam release does otherwise, as it was not settled which of it is a fix:
      turning by the keys at once and not eased, and a lift that looks for its rider from 1 level
      unit above the feet to 32 below, not 4 below
      ([systems/scene-logic.md](systems/scene-logic.md#the-steam-release)). Another to weigh, read
      from the code and still to be seen in the running game: a random encounter in a level takes
      the width of its cells and its limit on bystanders from the first monster's record only once a
      creature of the kind was spawned, where the Steam release has loaded the monsters of the place
      ahead ([systems/random-encounters.md](systems/random-encounters.md#the-cells)). And one that
      the Steam release put right: a trap that the player opens by the automatic attempt still goes
      off in the Collector's Edition, where the Steam release's forced trap does not
      ([systems/scene-logic.md](systems/scene-logic.md#the-steam-release)). On the same screen, read
      from the code and still to be seen in the running game: an item that is no lockpick, chosen
      after a lockpick, leaves the chance with what the lockpick added, where the Steam release
      takes it off
      ([systems/scene-logic.md](systems/scene-logic.md#the-screen-of-a-lock-or-a-trap)). And
      another: a creature of the Collector's Edition that changes weapons while it throws sends its
      blade flying, where the Steam release lets only ammunition and weapons to throw leave a hand
      ([systems/combat.md](systems/combat.md#oddities-of-the-original)). From the formulas, all read
      from the code and still to be seen in the running game: an attacker much stronger than the
      armour hits less and less often, and one number decides both the parry and the armour, and
      five body types strike with an action that they have no animation for
      ([systems/combat.md](systems/combat.md#oddities-of-the-original)); from the missiles, on the
      same page: one has no weight and sinks at a flat rate once it has missed, an arrow flies on
      through the armour that stopped it, monsters shoot each other, nothing calls a shot off,
      neither a creature nor a player ever runs out of arrows or of weapons to throw, and the goblin
      ballista stands unloaded until its target is in range; a level waits for the character page to
      be opened
      ([systems/character-growth.md](systems/character-growth.md#oddities-of-the-original)); healing
      saves up while nothing is missing, and blindness never ends by itself
      ([systems/statuses.md](systems/statuses.md#oddities-of-the-original)); 33 spells take their
      charge and do nothing, and Unpetrify does not cure stone
      ([systems/spells.md](systems/spells.md#oddities-of-the-original)); a creature leaps lower
      while the player who leads does not hold the key that walks forward
      ([systems/creature-behaviour.md](systems/creature-behaviour.md#leaping)), and a thief that
      takes 501 to 1,000 pieces of gold carries a scroll and not a pile
      ([systems/creature-behaviour.md](systems/creature-behaviour.md#stealing)). One that is no
      setting but simply how this engine does it: in a network game the original loses what the
      other players have seen of the maps, and the Collector's Edition their quick keys as well, at
      each new session
      ([formats/saved-games.md](formats/saved-games.md#what-the-other-players-of-a-network-game-lose)).
      Here the host keeps both for every player. Of the second kind so far: the door that crushes
      again and again, below. To weigh of that kind, read from the code and still to be seen in the
      running game: a blast that pushes less far at a higher frame rate
      ([systems/event-instructions.md](systems/event-instructions.md#a-blast)), and the Totem of the
      Tree, which its event may no longer find once the player was away
      ([systems/event-instructions.md](systems/event-instructions.md#items)). What the Steam release
      alone has wrong goes with these: Divine Aura used up by a single slowness or fire, mana and
      healing that come back faster at a low rate than at a higher one, two bonuses of gear that it
      shows and never reads, and a bonus to the attack delay that slows its wielder down
      ([systems/statuses.md](systems/statuses.md#oddities-of-the-original),
      [systems/combat.md](systems/combat.md#oddities-of-the-original),
      [systems/inventory.md](systems/inventory.md#oddities-of-the-original)); and the
      Sword of Flame, which an NPC takes back for 500 pieces of gold again and again until the
      conversation ends, read from the code and the script and still to be seen in the running game
      ([systems/npc-scripts.md](systems/npc-scripts.md#instructions))
- [ ] Fixes for the faults and the shortcomings of the original's UI, each a setting like those above.
      Until then each stays as its version has it. All are read from the code, and still to be seen in
      the running game:
  - Both releases: closing a conversation at a question answers it for the player, with the last reply
    in the Collector's Edition and with the first in Steam
    ([systems/ui-conversation.md](systems/ui-conversation.md#when-it-opens-and-closes))
  - Both: quests 4, 71 and 73 end only when the player opens the quest log after reaching their goal,
    and what two NPCs say depends on it
    ([systems/ui-quests.md](systems/ui-quests.md#opening-the-log-settles-three-quests))
  - Both: what was said in a conversation cannot be scrolled back
    ([systems/ui-conversation.md](systems/ui-conversation.md#what-was-said))
  - Collector's Edition, put right in Steam: quest 81 is never in the log once its monster is dead
    ([systems/ui-quests.md](systems/ui-quests.md#which-quests-are-listed))
  - Collector's Edition, put right in Steam: the message bar shows one text at a time, and a new one
    drops the one that waits ([systems/ui-notices.md](systems/ui-notices.md))
  - Steam: a marked text has an empty line before every line that follows its first paragraph mark
    ([systems/ui-quests.md](systems/ui-quests.md#how-a-text-is-broken-into-lines))
  - Steam: the thumb beside the topics of a conversation never moves
    ([systems/ui-conversation.md](systems/ui-conversation.md#the-window-of-steam))
- [ ] Shortcomings of the original's UI that this engine does not copy, in either version and with no
      setting. To check once their windows are built:
  - The quest log of the Collector's Edition drops what comes after line 28. Here the mouse wheel
    scrolls it ([systems/ui-quests.md](systems/ui-quests.md#the-quest-log-of-the-collectors-edition))
  - The quest log of Steam has an empty second page with exactly 16 quests. Here it has none
    ([systems/ui-quests.md](systems/ui-quests.md#what-a-click-does))
  - Escape does not close the quest popup of Steam, nor the text of an item by itself. Here it does
    ([systems/ui-quests.md](systems/ui-quests.md#the-popup-of-steam))
  - The mouse wheel does nothing on the topics of a conversation. Here it scrolls them
    ([systems/ui-conversation.md](systems/ui-conversation.md#the-window-of-the-collectors-edition))
  - The menu of the Collector's Edition overwrites a saved game and leaves the game without asking.
    Here it asks ([systems/ui-menus.md](systems/ui-menus.md#what-a-click-does))
  - All characters of the Collector's Edition share ten saved games. Here each has ten of its own
    ([systems/ui-menus.md](systems/ui-menus.md#the-menu-in-play-of-the-collectors-edition))
  - Steam deletes a saved game before it writes the new one over it, and so can lose both. Here the
    new file is whole before the old one goes
    ([systems/ui-menus.md](systems/ui-menus.md#every-use-of-it))
  - The mouse pointer stays 32 pixels wide on every screen. Here it grows with the height of the
    screen ([systems/ui-hud.md](systems/ui-hud.md#the-mouse-pointer))
- [ ] A view distance on the overworld longer than the game's, off unless the player asks
      for it: the viewer can already draw the ground and the water to any distance, with the
      fog stretched as far
      ([systems/terrain-drawing.md](systems/terrain-drawing.md#what-the-code-here-does)).
      Still to do for it: far ground at a lower level of detail for the GPUs that need it,
      and scenery, objects and monsters for the ground the game would not have held
- [ ] Settings that put right what the original draws wrongly, each off unless the player
      turns it on. The first: alpha-blended triangles sorted back to front instead of front
      to back ([systems/model-drawing.md](systems/model-drawing.md#the-second-pass)), which
      the renderer and the viewer can already do. The second: a level's lightmaps shifted by
      the quarter of a sample between where the game draws them and where they were computed
      ([systems/level-drawing.md](systems/level-drawing.md#coordinates)), which they can do
      too. A third to weigh: the light a prop paints on walls kept from the far side of a
      wall, and painted where the samples are drawn, not half a step from there
      ([systems/level-drawing.md](systems/level-drawing.md#the-light-that-props-paint)). A
      fourth: the moon and the stars over the levels under the sky, and their clouds in the
      light of the day, which the Collector's Edition takes away by a rule meant for the
      overworld ([systems/sky-drawing.md](systems/sky-drawing.md#where-there-is-a-sky)). A
      fifth: what follows an animation that is eased out eased in over the same time, where
      13 actions of creatures and the talk of props ask for no easing and the model sinks
      towards its skeleton's own pose just before the change
      ([systems/creature-animation.md](systems/creature-animation.md#blending)). That was
      read from the code and is still to be seen in the running game
- [ ] A setting that has a door that crushed somebody go back and stay there. In the original
      it comes again and again, so a creature that is stuck in a doorway can be crushed to
      death. The game's program can already do it, with the option `--doors-give-up`
      ([systems/player-movement.md](systems/player-movement.md#doors))
- [ ] A setting that has a model or a particle lit by the two strongest lights alone, chosen
      anew each frame, as the original does. Here every light in reach lights it
      ([systems/model-drawing.md](systems/model-drawing.md#what-the-code-here-does))
- [ ] A sun in the sky by day, off unless the player turns it on. Neither release draws
      one, though both come with the textures of one that their code never names
      ([systems/sky-drawing.md](systems/sky-drawing.md#no-sun)). To weigh: where it goes,
      the moon's circle half a day apart being the plain choice, and whether the light of
      the day should then come from it, where the game's comes from the same side at every
      hour ([systems/model-drawing.md](systems/model-drawing.md#the-sun))
- [ ] The lights of props on the ground of the overworld, off unless the player turns it
      on. Neither release lights the ground with them: a camp fire or a lantern lights the
      props and the creatures beside it and not the ground it stands on, which takes the
      player's light and the light of effects alone
      ([systems/terrain-drawing.md](systems/terrain-drawing.md#lights)). To weigh: how far
      such a light reaches on the ground and how bright it is there, which the game has no
      numbers for, and how many the ground takes in a frame, where the game takes 16
- [ ] The towns' levels by day in the Collector's Edition, which look as they do at night,
      in the original game as well: the lamps burn, the windows are lit and the streets are
      dark. A level's lighting is computed once, and only the colour of the fog and the sky
      go by the hour
      ([formats/segment-table.md](formats/segment-table.md#the-colour-of-the-fog)). To
      weigh: daylight on what lies under the sky, and lamps and windows that go out by day.
      Whether the Steam release does better is still to be looked at
- [ ] A wider field of view on a wide screen, off unless the player turns it on: the game's
      horizontal field of view is the same on every screen and so the vertical one smaller
      on a wide one ([systems/camera.md](systems/camera.md)); the setting keeps the vertical
      field of view of a 4:3 screen and shows more at the sides
- [ ] Better water, and a better view from under it, off unless the player turns it on.
      Under water the game has no more than a nearer fog of one dark green, which is what
      the engine shows ([systems/level-drawing.md](systems/level-drawing.md#fog),
      [systems/terrain-drawing.md](systems/terrain-drawing.md#fog))
- [ ] Modern renderer: better lighting, shadows, high-resolution textures, any aspect ratio
- [ ] Mod support: loose-file overrides, documented script format, data-driven rules
- [ ] An API for mods that draw parts of the UI, in Lua or the like, so that a custom part
      such as [the breath meter](systems/ui.md#the-custom-breath-meter) is a mod by itself
      and not code of the engine
- [ ] Script compiler for mods, including the 31 opcodes and 17 expression functions that
      no shipped script uses
- [ ] First test mod: a corrected French translation of the Steam release's added text,
      which is poorly translated in the original
