# Roadmap

## Guiding decisions

- **Clean-room.** The engine is new code that loads the user's own game files. No game assets,
  proprietary DLLs or decompiled original code enter the repository.
- **C++20**, CMake, SDL3 for windowing and input, Vulkan for rendering (MoltenVK on macOS),
  OpenAL Soft or miniaudio for sound.
- **Platforms.** Windows, macOS and Linux are first-class. Console homebrew and other
  unofficial ports are bonuses once everything else is complete.
- **Layering.** Data, rules and rendering stay separate, so a ruleset (DVD or Steam) can be
  swapped without touching the renderer.
- **Ghidra** is a first-class tool in every phase. Findings are written up in `docs/`.

## Phase 0: tooling and groundwork

- [x] Repository layout, CMake build, test harness
- [x] DVD vs Steam inventory ([inventory.md](inventory.md))
- [x] Ghidra project and helper scripts ([reverse-engineering.md](reverse-engineering.md))
- [x] Format documentation index ([formats/README.md](formats/README.md))

## Phase 1: read every format, then view it

- [x] String tables, text paks, NPC script paks, script listings
- [x] AL8/AL4 textures
- [x] NPC script bytecode: instruction encoding and disassembler
- [ ] Fonts (FNT + P16)
- [x] Data tables: NPCs, monsters, treasure, treasure lists, monster sounds
      ([formats/data-tables.md](formats/data-tables.md))
- [ ] Item table, which the executables build in code: layout mapped, most field meanings
      still to confirm ([formats/item-table.md](formats/item-table.md))
- [ ] Extract the item table from the player's executable without Ghidra
- [ ] Remaining fields of the monster and prop tables
- [ ] Per-level scene tables
- [ ] Configuration and key bindings
- [ ] Level files: BSP/BOL, TWD, NVS, LF/LS, LGT, INT, L2N, RGB
- [ ] Overworld terrain (`TERRDATA.*`, `TREELIST.DAT`)
- [ ] Granny GR2 models and animations
- [ ] Standalone viewer: a level, an animated model, a texture

## Phase 2: reverse-engineer the logic

- [x] NPC script VM, first pass: execution model, state, and what each used instruction
      and function does ([systems/npc-scripts.md](systems/npc-scripts.md))
- [x] Compare the Steam script interpreter with the DVD one
- [ ] NPC script VM, second pass: behaviour modes and the helper routines still unread
- [x] Treasure rolls and shop stock ([systems/treasure.md](systems/treasure.md))
- [ ] Combat, spell, skill and levelling formulas of both releases, as two rulesets
- [ ] Save game format
- [ ] Behaviour comparison against the original running under Wine

## Phase 3: playable engine

- [ ] Terrain and BSP rendering, animation, collision, pathfinding
- [ ] Seamless overworld: stream terrain segments on a background thread, so crossing a
      segment boundary never pauses play the way the original's "Loading" stall does
- [ ] Script VM, dialogue, quests, inventory, saves
- [ ] UI layer with swappable skins (DVD, Steam, widescreen-safe)
- [ ] Audio and video playback
- [ ] Multiplayer between copies of this engine only: direct IP and LAN first, then an
      optional Steamworks backend. Interoperating with the original clients is a non-goal.

## Phase 4: beyond parity

- [ ] Per-feature switches between DVD and Steam rules, UI, levelling and content
- [ ] Modern renderer: better lighting, shadows, high-resolution textures, any aspect ratio
- [ ] Mod support: loose-file overrides, documented script format, data-driven rules
- [ ] Script compiler for mods, including the 31 opcodes and 17 expression functions that
      no shipped script uses
- [ ] First test mod: a corrected French translation of the Steam release's added text,
      which is poorly translated in the original
