# File formats

All multi-byte values are little-endian. Text is in a single-byte Windows code page that
depends on the language of the file; nothing is UTF-8.

The engine is Heuristic Park's "Deep 6" engine (`D6` prefixes, `DEEP6 Config File` in the key
binding files), first used for *Wizards & Warriors* (2000).

"Verified" means a reader exists in `libs/formats` and parses every such file of both
installs under test.

## Decoded

| Files | Purpose | Document | Reader |
|---|---|---|---|
| `D6STRING.DAT`, `iname.dat`, `mname.dat`, `pname.dat` | UI, item, monster and prop names | [text-and-scripts.md](text-and-scripts.md#string-table) | `StringTable` |
| `TEXTPAK.000`, `QUESTTEXT.PAK` | Books, letters, quest log text | [text-and-scripts.md](text-and-scripts.md#text-pak) | `TextPak` |
| `NPCDATA.PAK` | Compiled NPC scripts and dialogue | [text-and-scripts.md](text-and-scripts.md#npc-pak) | `NpcPak` |
| `npccode/CODEFILE.NNN` | Script source listings with bytecode offsets | [text-and-scripts.md](text-and-scripts.md#code-file) | `CodeFile` |
| `*.al8`, `*.al4` | Effect, sprite and sky textures | [al-texture.md](al-texture.md) | `AlTexture` |

Language variants carry a one-letter prefix (`f` French, `g` German, and `j`, `m`, `r` in the
Steam release), for example `fnpcdata.pak` or `gd6string.dat`.

## Surveyed, not yet decoded

| Files | Document |
|---|---|
| `*.gr2` | [gr2.md](gr2.md) |
| Everything else | [survey.md](survey.md) |
