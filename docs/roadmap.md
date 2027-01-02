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
  a screenshot, and one autosave. They remember what happened in every segment. Saved games of the original can be
  loaded.
- **Sound:** [footsteps, voices, attacks, spells, doors, props, events, the interface, ambience, speech and
  music](systems/audio.md).
- **Main menu:** [a new game, saved games, options and quitting](systems/ui/main-menu.md#what-this-engine-does), in the
  look of either version.
- **Films:** [the logos, the intro, the story, the end, the credits and the tutorial](systems/ui/main-menu.md#the-films).
- **The interface:** [see below](#the-interface).

### What is left

The order is roughly the order of the work.

#### The story can be finished

What stops the story was read in the scripts of the NPCs and in the events, and not seen in play.

- [ ] **Galdryn's Horn** (item 115) does nothing, and the last fight only ends once it is blown. So the end of the game
      cannot be reached
- [ ] **NPC scripts:** giving attributes and heraldries, healing the NPC, the world's flags and timers, changing an
      NPC's gear, turning the NPC at once, moving props, asking whether a player is fighting or in a given level, and
      the riddle of script 84. Unknown instructions are skipped silently, so a quest can go wrong unnoticed
      ([details](systems/npc-scripts.md#instructions))
- [ ] **Bosses:** some can be hurt with one weapon only, and some not at all. Here every weapon hurts them
      ([details](systems/combat/engine.md))
- [ ] **Further classes**, which NPCs give ([details](systems/character-growth.md#the-classes))
- [ ] **Areas** that lift, throw, pull or carry whoever is in them, and Levitation's slower fall
      ([details](systems/player-movement.md#open-points))
- [ ] **Events:** the changes of a prop other than showing and hiding it
      ([details](systems/effects/carried-emitters.md#an-event-changes-a-prop)), the devices that turn a prop
      ([details](systems/prop-animation.md#what-this-engine-does)), and the fixed rules of segment 45
- [ ] **The five relics** that are placed in segment 12, and the awards for them
- [ ] **Several levels at a time:** creatures that an event or a script sends to a level where the player is not
      ([details](systems/random-encounters.md#what-this-engine-does))

#### Missing systems

- [ ] **Shops:** buying, selling, repairing and identifying, with [the stock of the
      shops](systems/treasure.md#shop-stock) and the prices of items ([details](systems/npc-scripts.md#trade-and-training))
- [ ] **Death:** coming back to life, the items and the spell Resurrection that do it, and the count of kills and deaths
      ([details](systems/statuses.md#death-and-coming-back))
- [ ] **Time:** the clock stands still, so day and night do not change, and the spell Time Warp does nothing
- [ ] **Resting** at fireplaces and campfires ([details](systems/statuses.md#resting))
- [ ] **The map**, which fills in as the player explores, with the skill Scout ([details](formats/saved-games.md#the-maps))
- [ ] **The Moon Bridge**, which takes the player from one of six places to another
- [ ] **The Fountain of the Naga**, which changes who drinks from it
      ([details](formats/tables/data-tables.md#the-flags-of-a-prop))
- [ ] **Stealing from NPCs**, their scripts' answers to it, and skill experience from thefts and spells
      ([details](systems/character-growth.md#the-skills))

#### The fight

- [ ] **Skills:** Sneak, Backstab, Critical Strike, Inflict Wounds, Crushing Blow and the killing blow
      ([details](systems/combat/engine.md))
- [ ] **Heraldries and gear:** the heraldries add nothing to attacks and parries yet, and the bonuses of gear to critical
      hits, power and influence count for nothing
- [ ] **Bows and throwing:** the arrow in the player's hand, missiles that stick in their target and stay in a saved
      game, and ammunition ([details](systems/combat/engine.md))
- [ ] **Creatures:** the text when a creature steals, and fighting other creatures without a script asking for it
      ([details](systems/creature-behaviour.md#what-this-engine-does))
- [ ] **Items** that fly to where they fall ([details](systems/treasure.md#what-this-engine-does))

#### Look, sound and options

- [ ] **Fading:** corpses, thieves, summoned creatures and NPCs that fade in or out, and objects in the distance
- [ ] **Status effects on the body:** flames, frost and stone. For Steam, also its own numbers for [the
      models](systems/effects/kinds.md#models) and for [the fog](formats/tables/segment-table.md#open-points) after a change of view distance
- [ ] **Options that do nothing yet:** shadows, gamma, and in Steam the toon shader, the point-and-click mode, the
      shield block mode and the auto-swap of weapons ([details](systems/ui/options.md#what-this-engine-does))
- [ ] **Steam's camera.** A game of Steam uses the camera of the Collector's Edition ([details](systems/camera.md#open-points))
- [ ] **Sound:** what waits for other systems, such as shops and the time spell
      ([details](systems/audio.md#what-is-done-and-what-is-not))

#### Several players

- [ ] **More than one player character**
- [ ] **[Multiplayer](systems/multiplayer.md)** between copies of this engine, with its lobby, its chat and the frames of
      the other players

#### Before it is done

- [ ] **Play both versions from start to end.** Nobody has yet
- [ ] **Windows and macOS.** The build is only set up for Linux so far

### The interface

Each part of [the interface](systems/ui/README.md) can be shown in the look of either version. A [plain
window](playing.md#the-windows) can stand in for most parts.

| | In the game |
|---|---|
| Both versions | [Pack, worn gear, character](systems/ui/pages.md), [lock and trap screen](systems/ui/lock-screen.md), [message box](systems/ui/message-box.md), [mouse pointer](systems/ui/hud.md#the-mouse-pointer), [quest log and letters](systems/ui/quests.md), [conversation, and what an NPC says in passing](systems/ui/conversation.md), [main menu](systems/ui/main-menu.md), [menu in play](systems/ui/menus.md), [new character](systems/ui/new-character.md), [heraldries offered in play](systems/ui/new-character.md#the-heraldry-in-play), [options and keys](systems/ui/options.md) |
| Collector's Edition | [Status bar](systems/ui/player-frame.md), [compass](systems/ui/hud.md#the-compass), [message bar](systems/ui/notices.md), [quick keys](systems/ui/quick-slots.md), [page of the mouse, help](systems/ui/options.md), [load screen](systems/ui/menus.md#the-load-screen-here) |
| Steam | [Player frame, breath meter](systems/ui/player-frame.md), [target](systems/ui/hud.md#the-target-frame-here), [notices, combat text](systems/ui/notices.md), [action bar, cast bar](systems/ui/quick-slots.md), [loot, spellbook](systems/ui/loot-and-spells.md), [saving by itself](systems/ui/menus.md#when-steam-saves-by-itself) |

- [ ] The parts of the missing systems: the shop, the map, the Moon Bridge, resting and the lobby

## Phase 4: beyond the original

- [ ] **Mix the versions freely.** Movement, falls and breath, healing by itself, random encounters, locks, loot,
      conversations and music can already follow either version's rules ([details](systems/rulesets.md)). Combat, spells
      and levelling cannot yet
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
