## AI usage disclaimer

I have extensively used AI assistance (Specifically, Claude Fable 5.2 and Claude Opus 5.6) to decompile and analyse the original games and write the engine code.
If knowing this makes you uncomfortable, feel free to ignore this project.
This is a hobby project of mine about a somewhat obscure game from two decades ago that I wanted to understand and enhance. I try to keep the code tidy and readable, although I didn't review every single line of code and 
validated functionality with manual testing and comparing with the original game instead.

# open-dlords

An open-source reimplementation of the engine behind *Dungeon Lords* (Heuristic Park, 2005),
covering both the Collector's Edition (version 1.5C) of the original release and the 2015
Steam Edition.

The goals are better performance, native Windows, macOS and Linux builds, the ability to mix
parts of the two releases (rules, UI, content), and eventually better graphics and modding.

**Status: early.** One player character can walk about in the game's world, fight its
creatures, cast spells and talk with its NPCs, with sound effects, speech and music. There is
no main menu, no trade and no multiplayer yet. See [docs/roadmap.md](docs/roadmap.md).

## You need your own copy of the game

This repository contains only original code and format notes. It ships no game assets, no
proprietary runtimes (Granny, Bink, Miles, Steamworks) and no code copied from the original
executables. Every tool here reads the files of a game install you own.

## Building

Requirements: a C++20 compiler, CMake 3.24 or newer, and Ninja. The game and the viewer also
need the Vulkan headers and loader, `glslc`, SDL 3.2.12 or newer and GLM; without them everything
else is built. CMake fetches Dear ImGui for those two, and unless they are installed the Vulkan Memory
Allocator for them, JSON for Modern C++ for the engine's settings and doctest for the tests.
It always fetches stb_truetype and two files of the Alegreya font, for the letters that the
fonts of the game lack. `ccache` and `mold` are used when they are installed, and make later
builds faster.

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

Each test case is a test of its own to ctest, which runs one per core with CMake 3.29 or
newer; with an older CMake, pass `-j` and the number of tests to run at a time.

The `debug` preset builds with AddressSanitizer and UBSan, lightly optimised.

Tests that read real game data run only when these variables point at your installs, and count
as skipped otherwise. So do the tests that draw, on a machine without a GPU:

```sh
export DLORDS_COLLECTORS_DIR="/path/to/Dungeon Lords"   # Collector's Edition
export DLORDS_STEAM_DIR="/path/to/steamapps/common/Dungeon Lords"
```

ctest imports each install once for those tests, into the build directory, and removes the
import when they are done.

## Playing

```sh
build/dev/game/open-dlords "/path/to/Dungeon Lords"
```

The keys and the options are in
[docs/systems/player-movement.md](docs/systems/player-movement.md#the-game-program).

## Layout

| Path | Contents |
|---|---|
| `engine/formats` | Readers for the game's file formats (`odl::formats`) |
| `engine/data` | The engine's own data files (`odl::data`) |
| `engine/importer` | One-time import of the data that the original executables build in code (`odl::importer`) |
| `engine/rules` | The rules of growth, combat and spells that are written so far, a set for each release (`odl::rules`) |
| `engine/model` | What the game draws of a model file, and the rules it draws by (`odl::model`) |
| `engine/level` | What the game draws of a level's files, with the props, items and monsters placed in it, its lights, its floors and its doors (`odl::level`) |
| `engine/simulation` | What goes on in a level or on the overworld: the player and the creatures, how they move and collide, the props that turn, the scripts of characters and the scene logic (`odl::simulation`) |
| `engine/terrain` | What the game draws of the overworld's files, and its ground for those that walk on it (`odl::terrain`) |
| `engine/sky` | The stars, the moon and the clouds as the game makes them, and the rules of the Steam release's sky of models (`odl::sky`) |
| `engine/audio` | Decoding sounds, and mixing them on the audio device (`odl::audio`) |
| `engine/assets` | Loading an installed game: its files, tables, models with their animations, levels as its segments place them, textures, sounds and scene logic (`odl::assets`) |
| `engine/camera` | The game's camera: its field of view, and how it follows the player (`odl::camera`) |
| `engine/ui` | What the UI draws, before a graphics device: the art of the interface and its sprites (`odl::ui`) |
| `engine/render` | Drawing with Vulkan (`odl::render`) |
| `engine/platform` | The window that is drawn in, by SDL (`odl::platform`) |
| `engine/scene` | A level or the overworld as it goes on and as it is drawn: its lights, the poses of what moves, its effects and its sky, and the overworld's blocks as the camera nears them (`odl::scene`) |
| `game` | The game itself, `open-dlords`: its keys, its options and what it plays |
| `tools/dltool` | Command-line inspector and extractor built on the readers |
| `tools/dlview` | Viewer that shows a model the way the game draws it and plays its animations, those of a creature's body included, or a level with its walls, their lightmaps, its props, monsters with what they wear and hold and the texture swaps on their bodies, and items in the level's light and the light the props paint on the walls, to fly through, or the ground, the water, the scenery, the towns, the monsters and the items of the overworld |
| `tools/inventory.py` | Compares a Collector's Edition and a Steam install file by file |
| `tools/ghidra` | Scripts for studying the original executables with Ghidra |
| `tests` | Unit tests, plus checks against real game data when available |
| `cmake` | Scripts of the build |
| `docs/formats` | File format documentation |
| `local/` | Git-ignored: your paths, Ghidra project, scratch output |

A folder of `engine/` is a module: its headers lie beside its sources, and it is built as a
library of its own that names the modules it uses. Code names an engine header by its path
from the root, as in `#include "engine/render/device.h"`. The test `odl_layers` fails when a
module includes a header of a module it does not use.

## Documentation

- [Roadmap](docs/roadmap.md)
- [File formats](docs/formats/README.md)
- [The viewer](docs/viewer.md)
- [How the game draws a model](docs/systems/model-drawing.md)
- [How the game draws a level](docs/systems/level-drawing.md)
- [How the game draws the overworld](docs/systems/terrain-drawing.md)
- [How the game draws the sky](docs/systems/sky-drawing.md)
- [How the player gets about, and how to play](docs/systems/player-movement.md)
- [The rules of either version, and how to mix them](docs/systems/rulesets.md)
- [The UI: its parts and their skins](docs/systems/ui.md)
- [The pages of the pack, the worn gear and the character](docs/systems/ui-pages.md)
- [The notices and the combat text](docs/systems/ui-notices.md)
- [The quick slots, the action bar and the cast bar](docs/systems/ui-quick-slots.md)
- [The target, the compass and the mouse pointer](docs/systems/ui-hud.md)
- [The message box, the menu in play, and saving and loading](docs/systems/ui-menus.md)
- [The quest log, and the text of a letter or a book](docs/systems/ui-quests.md)
- [The conversation, and what an NPC says in passing](docs/systems/ui-conversation.md)
- [How the game's camera sees, and how it follows the player](docs/systems/camera.md)
- [How the game animates a creature](docs/systems/creature-animation.md)
- [What a creature does by itself](docs/systems/creature-behaviour.md)
- [How the game animates a prop](docs/systems/prop-animation.md)
- [How the game's effects light what is around them](docs/systems/effect-lights.md)
- [How the game draws its effects](docs/systems/effect-drawing.md)
- [What launches an effect](docs/systems/effect-launching.md)
- [The emitters that items and creatures carry, and the changes to a prop](docs/systems/carried-emitters.md)
- [Monsters and items: where the game puts them, and what a monster wears](docs/systems/monsters-and-items.md)
- [NPC script behaviour](docs/systems/npc-scripts.md)
- [Treasure and shop stock](docs/systems/treasure.md)
- [What a player wears, holds and uses](docs/systems/inventory.md)
- [How a character grows: attributes, skills, classes, heraldries and levels](docs/systems/character-growth.md)
- [Combat: who hits, and what an attack does](docs/systems/combat.md)
- [Spells](docs/systems/spells.md)
- [Statuses, poison, healing, falls, death, and the strength of monsters](docs/systems/statuses.md)
- [What the instructions of an event do](docs/systems/event-instructions.md)
- [Random encounters: which creatures the game spawns around the player, how many and
  where](docs/systems/random-encounters.md)
- [Collector's Edition vs Steam inventory](docs/inventory.md)
- [Reverse-engineering guide](docs/reverse-engineering.md)

## Licence

MIT, see [LICENSE](LICENSE). *Dungeon Lords* is a trademark of its respective owners; this
project is not affiliated with or endorsed by them.

The open work that the reader of Granny files builds on is named in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
