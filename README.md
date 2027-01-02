## AI usage disclaimer

I have extensively used AI assistance (Specifically, Claude Fable 5.2 and Claude Opus 5.6) to decompile and analyse the original games and write the engine code.
If knowing this makes you uncomfortable, feel free to ignore this project.
This is a hobby project of mine about a somewhat obscure game from two decades ago that I wanted to understand and enhance. I try to keep the code tidy and readable, although I didn't review every single line of code and 
validated functionality with manual testing and comparing with the original game instead.

# open-dlords

An open-source rebuild of the engine behind *Dungeon Lords* (Heuristic Park, 2005). It plays both the Collector's
Edition (version 1.5C) and the 2015 Steam Edition.

The goals are better performance, native builds for Windows, macOS and Linux, and the freedom to mix parts of the two
versions: their rules, interface and content. Better graphics and modding should follow.

**Status: early.** You can create a character, explore the world, fight, cast spells, talk to NPCs and do quests, with sound
effects, speech and music. There is no trading and no multiplayer yet. [The roadmap](docs/roadmap.md) has the details.

## You need your own copy of the game

This repository contains only original code and notes on the file formats. It has no game assets, no proprietary libraries
(Granny, Bink, Miles, Steamworks) and no code copied from the original. Everything here reads the files of a copy of the
game that you own.

## Building

You need a C++20 compiler, CMake 3.24 or newer, and Ninja. The game and the viewer also need the Vulkan headers and loader,
`glslc`, SDL 3.2.12 or newer, and GLM. Without those, everything else is still built.

```sh
cmake --preset dev
cmake --build --preset dev
```

CMake downloads the other libraries: Dear ImGui, stb_truetype, libbink, two files of the Alegreya font, and, unless they
are installed, the Vulkan Memory Allocator, JSON for Modern C++ and doctest. If `ccache` and `mold` are installed, they
make later builds faster.

## Playing

```sh
build/dev/game/open-dlords
```

The first start asks where your copies of the game are, and which version you want to play.

[How to play](docs/playing.md) lists the keys and the options.

## Testing

```sh
ctest --preset dev
```

With CMake 3.29 or newer the tests run in parallel, one per core. With an older version, pass `-j` and the number of tests
to run at a time. The `debug` preset builds with AddressSanitizer and UBSan.

Some tests read real game data. They are skipped unless these variables point to your copies of the game:

```sh
export DLORDS_COLLECTORS_DIR="/path/to/Dungeon Lords"   # Collector's Edition
export DLORDS_STEAM_DIR="/path/to/steamapps/common/Dungeon Lords"
```

For those tests ctest imports each copy once into the build directory, and removes the import at the end. Tests that draw are
skipped on a machine without a GPU.

## Layout

| Path | Contents |
|---|---|
| `engine/formats` | Readers for the game's file formats (`odl::formats`) |
| `engine/data` | The engine's own data files (`odl::data`) |
| `engine/importer` | The one-time import of the data inside the original executables (`odl::importer`) |
| `engine/rules` | The rules for growth, combat and spells, one set for each version (`odl::rules`) |
| `engine/model` | Models and how they are drawn (`odl::model`) |
| `engine/level` | Levels, with the props, items and monsters in them, their lights, floors and doors (`odl::level`) |
| `engine/terrain` | The ground of the overworld and its scenery (`odl::terrain`) |
| `engine/sky` | The stars, the moon, the clouds and Steam's sky models (`odl::sky`) |
| `engine/simulation` | What happens in the world: players and creatures, movement and collision, props, NPC scripts and events (`odl::simulation`) |
| `engine/assets` | Loading an installed game (`odl::assets`) |
| `engine/scene` | Brings a level or the overworld together for drawing: lights, poses, effects, sky and the streaming of the overworld (`odl::scene`) |
| `engine/camera` | The game's camera (`odl::camera`) |
| `engine/ui` | The art and the layout of the interface (`odl::ui`) |
| `engine/audio` | Decoding and mixing sounds (`odl::audio`) |
| `engine/render` | Drawing with Vulkan (`odl::render`) |
| `engine/platform` | The window, through SDL (`odl::platform`) |
| `game` | The game itself, `open-dlords` |
| `tools/dltool` | Command-line tool to inspect and extract the game's files |
| `tools/dlview` | [Viewer](docs/viewer/README.md) for models, levels and the overworld |
| `tools/inventory.py` | Compares the files of a Collector's Edition and a Steam copy |
| `tools/ghidra` | Scripts for studying the original executables with Ghidra |
| `tests` | Unit tests, and checks against real game data |
| `cmake` | Build scripts |
| `docs` | [Documentation](docs/README.md) |
| `local/` | Ignored by git: your paths, your Ghidra project and scratch files |

Each folder in `engine/` is a module: a library with its headers beside its sources, which names the modules it uses. Include
an engine header by its path from the root, as in `#include "engine/render/device.h"`. The test `odl_layers` fails when a module
includes a header of a module that it does not use.

## Documentation

[The index](docs/README.md) lists every page. Good places to start:

- [Roadmap](docs/roadmap.md): what works and what is left
- [How to play](docs/playing.md)
- [File formats](docs/formats/README.md)
- [The parts of the code](docs/code-parts.md)
- [Reverse-engineering guide](docs/reverse-engineering.md)

## Licence

MIT, see [LICENSE](LICENSE). *Dungeon Lords* is a trademark of its respective owners; this
project is not affiliated with or endorsed by them.

The open work that the reader of Granny files builds on is named in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
