# Roadmap

What is done, and what is left. The details are on the pages that are linked.

## Guiding decisions

- **Clean-room.** The engine is new code that loads the user's own game files. No game assets, proprietary
  DLLs or decompiled code from the original enter the repository.
- **Technology.** C++20 and CMake, SDL3 for the window and input, Vulkan for rendering (through MoltenVK on macOS),
  and miniaudio for sound.
- **Established libraries** do the low-level work, such as the Vulkan Memory Allocator for GPU memory.
  Dear ImGui draws the developers' tools.
- **Platforms.** Windows, macOS and Linux are equally important. Consoles and other unofficial ports can
  follow once everything else is complete.
- **Layers.** Data, rules and rendering are separate, so the rules of the Collector's Edition and of Steam can be swapped
  without touching the renderer.
- **Import once.** Some of the game's data is inside its executable. It is imported into the engine's own files on
  the first run, and the running engine never opens the executable.
- **No loading pauses.** Whatever the game needs often or at once is loaded at the start and stays in memory.
- **Saved games** have [a format of their own](formats/engine-saves.md). The engine can load those of the
  original, but the original cannot load the engine's.
- **Ghidra** is a tool for developers in every phase, and what they find is written up in `docs/`. Players
  never need it.

## Phase 0: groundwork (done)

The repository, the build, the tests, [an inventory of both versions](inventory.md) and the [tools for reverse
engineering](reverse-engineering.md).

## Phase 1: read every format and show it in a viewer (done)

- **File formats:** all that the game uses, listed in [their index](formats/README.md): models, textures, levels, terrain,
  fonts, scripts, tables and settings.
- **Data inside the executables:** items, models, body types, actions, effects, lights, segments and more, all
  imported on the first run.
- **Drawing:** [models](systems/model-drawing.md), [levels](systems/level-drawing.md), [the
  overworld](systems/terrain-drawing.md), [the sky](systems/sky-drawing.md), [effects](systems/effects/README.md) and [the
  camera](systems/camera.md).
- **Creatures:** how they [animate](systems/creature-animation.md), [wander, notice the player and find their
  way](systems/creature-behaviour.md), and [what they wear](systems/monsters-and-items.md).
- **[The viewer](viewer/README.md)** shows all of this.

## Phase 2: understand the game logic (one point left)

Read and written up: [NPC scripts](systems/npc-scripts.md), [treasure and shops](systems/treasure.md), [areas, switches and
traps](systems/scene-logic.md), [events](systems/event-instructions.md), [random
encounters](systems/random-encounters.md), [levelling](systems/character-growth.md), [combat](systems/combat/README.md),
[spells](systems/spells.md), [statuses](systems/statuses.md) and [saved games](formats/saved-games.md).

- [ ] Compare all of it with the original running under Wine

## Phase 3: the playable engine (under way)

At the end of this phase the whole game can be played in either version.

### What works

- **The world:** levels and a seamless overworld, [doors, switches, locks and traps](systems/scene-logic.md), events that
  move doors, lifts and props, and [random encounters](systems/random-encounters.md).
- **The player:** [walking, jumping, swimming, climbing and ladders](systems/player-movement.md), with the moves of
  Athletics and the numbers of either version.
- **Fighting:** [melee with combos, parries and shields](systems/combat/engine.md), bows and thrown weapons,
  [spells](systems/spells.md), [statuses](systems/statuses.md), drowning and healing.
- **Creatures:** they fight, leap, fly, swim, fall, steal, and [follow or fight other
  creatures](systems/creature-behaviour.md) when a script asks for it.
- **Items:** [treasure](systems/treasure.md), [the pack and worn gear](systems/inventory.md), item wear, potions, scrolls, crystals,
  runes and reagents.
- **Conversations:** [questions, replies and topics](systems/npc-scripts.md), and items, gold, quests and experience given by
  scripts. The story can be played from the messenger at the start to the sewer under Fargrove.
- **Saved games:** [several for each character](formats/engine-saves.md#the-files-of-the-saved-games), with a name, a time and
  a screenshot. They remember what happened in every segment. Saved games of the original can be loaded.
- **Sound:** [footsteps, voices, attacks, spells, doors, props, events, the interface, ambience, speech and
  music](systems/audio.md).
- **The interface:** [see below](#the-interface).

### What is left

- [ ] **Main menu:** a new game, saved games, options and quitting. For now the program opens the window for a new
      character, and making another one needs a restart ([details](systems/ui/README.md#not-there-yet))
- [ ] **Shops:** buying, selling and training, with [the stock of the
      shops](systems/treasure.md#shop-stock) ([details](systems/npc-scripts.md#trade-and-training))
- [ ] **Time:** the clock stands still, so day and night do not change, and the spell Time Warp does nothing
- [ ] **Death and rest:** resting, coming back from death, and the spell Resurrection
- [ ] **The map**, which fills in as the player explores ([details](formats/saved-games.md#the-maps))
- [ ] **NPC scripts:** giving attributes and heraldries, healing the NPC, further classes, the world's flags and timers,
      changing an NPC's gear, turning the NPC at once, moving props, asking whether a player is fighting or in a given
      level, and the riddle of script 84. Unknown instructions are skipped silently, so a quest can go wrong
      unnoticed ([details](systems/npc-scripts.md#instructions))
- [ ] **Melee skills:** Sneak, Backstab, Critical Strike, Inflict Wounds and Crushing Blow
      ([details](systems/combat/engine.md))
- [ ] **Bows and throwing:** the arrow in the player's hand, and missiles that stick in their target
      ([details](systems/combat/engine.md))
- [ ] **Creatures:** the text and the fade when a creature steals, and fighting other creatures without a
      script asking for it ([details](systems/creature-behaviour.md#what-this-engine-does))
- [ ] **Items:** revival, ammunition, repairs, the texts of items, what gear adds to critical hits, power and influence,
      and items that fly to where they fall ([details](systems/treasure.md#what-this-engine-does))
- [ ] **Stealing from NPCs**, and their scripts' answers to it ([details](systems/character-growth.md#the-skills))
- [ ] **Levelling:** further classes, skill experience from deeds other than fighting, and awards and heraldries won in
      play ([details](systems/character-growth.md#what-this-engine-does))
- [ ] **Status effects on the body:** flames, frost and stone. For Steam, also its own numbers for [the
      models](systems/effects/kinds.md#models) and for [the fog](formats/tables/segment-table.md#open-points) after a change of view distance
- [ ] **Events:** the film at the end ([details](systems/event-instructions.md#what-this-engine-does)), and creatures that
      an event sends to a level where the player is not
      ([details](systems/random-encounters.md#what-this-engine-does))
- [ ] **Saved games:** NPCs and what they carry, saving under a name, and an autosave
- [ ] **Sound:** what waits for other systems, such as shops, mounts, the time spell and the main menu
      ([details](systems/audio.md#what-is-done-and-what-is-not))
- [ ] **Video playback**
- [ ] **More than one player character**
- [ ] **[Multiplayer](systems/multiplayer.md)** between copies of this engine

### The interface

Each part of [the interface](systems/ui/README.md) can be shown in the look of either version. Until a part is built, a
[plain window](playing.md#the-windows) stands in for it.

| | In the game | Read, not built yet |
|---|---|---|
| Both versions | [Pack, worn gear, character](systems/ui/pages.md), [lock and trap screen](systems/ui/lock-screen.md), [message box](systems/ui/message-box.md), [mouse pointer](systems/ui/hud.md#the-mouse-pointer), [quest log and letters](systems/ui/quests.md), [conversation, and what an NPC says in passing](systems/ui/conversation.md), [menu in play](systems/ui/menus.md), [new character](systems/ui/new-character.md), [heraldries offered in play](systems/ui/new-character.md#the-heraldry-in-play) | [Main menu](systems/ui/main-menu.md), [options and keys](systems/ui/options.md) |
| Collector's Edition | [Status bar](systems/ui/player-frame.md), [compass](systems/ui/hud.md#the-compass), [message bar](systems/ui/notices.md), [quick keys](systems/ui/quick-slots.md) | [Load screen](systems/ui/menus.md#the-load-screen-of-the-collectors-edition), [page of the mouse, help](systems/ui/options.md) |
| Steam | [Player frame, breath meter](systems/ui/player-frame.md), [target](systems/ui/hud.md#the-target-frame-here), [notices, combat text](systems/ui/notices.md), [action bar, cast bar](systems/ui/quick-slots.md), [loot, spellbook](systems/ui/loot-and-spells.md), [saving by itself](systems/ui/menus.md#when-steam-saves-by-itself) | |

- [ ] Build the parts that were read
- [ ] Read and build the rest: the map and the shop

## Phase 4: beyond the original

- [ ] **Mix the versions freely.** Movement, random encounters, locks, loot and music can already follow
      either version's rules ([details](systems/rulesets.md)). Combat, spells and levelling cannot yet
- [ ] **Fix the original's faults**, each with a setting. [The list](original-faults.md) says what is wrong and what is
      fixed so far
- [ ] **See further on the overworld.** The viewer can already draw the ground and the water to any distance. Still to
      do are simpler ground far away (for slower GPUs), and the scenery and creatures in the distance
      ([details](systems/terrain-drawing.md#what-this-engine-does))
- [ ] **A wider view on wide screens** ([details](systems/camera.md))
- [ ] **Light:** a setting for the original's two lights per model ([details](systems/model-drawing.md#what-this-engine-does)),
      a sun in the sky ([details](systems/sky-drawing.md#no-sun)), lamps and fires that light the ground of the overworld
      ([details](systems/terrain-drawing.md#lights)), and towns that look like daytime by day
      ([details](formats/tables/segment-table.md#the-colour-of-the-fog))
- [ ] **Better water**, above and below the surface ([details](systems/level-drawing.md#fog))
- [ ] **A modern renderer:** better lighting, shadows, high-resolution textures and any aspect ratio
- [ ] **Mods:** replacing single files, a documented script format and rules in data files
- [ ] **Mods for the interface**, in Lua or a similar language, so that [the custom breath
      meter](systems/ui/player-frame.md#the-custom-breath-meter) can become one
- [ ] **A script compiler** for mods, including the 31 instructions and 17 functions that no script of the game uses
- [ ] **A first mod:** a corrected French translation of the texts that Steam added
