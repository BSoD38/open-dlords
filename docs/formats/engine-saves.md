# Saved games of this engine

The engine saves in a format of its own. The [original's saved games](saved-games.md) can be
loaded into it, and the original cannot read what it writes: that is not a goal.

`odl::data::Save` reads and writes the file, which is JSON as `settings.json` is:

```json
{
  "version": 1,
  "release": "collectors",
  "segment": 7,
  "level": 2,
  "hour": 21.25,
  "members": [
    {
      "position": { "x": 3584.0, "y": -300.0, "z": 1024.0 },
      "heading": 256.0
    }
  ],
  "flags": [
    { "segment": 7, "number": 12, "value": 1 }
  ]
}
```

| Key | Meaning |
|---|---|
| `version` | 1. A file of another version is refused |
| `release` | `collectors` or `steam`: a game goes on with the files of the release it was begun with |
| `segment`, `level` | Where the party is. Levels count from 1, and 0 is the overworld |
| `hour` | Time of the day, 0 to 24 |
| `members` | The party, the one that is played first. `position` is in world units from the origin of the level, or on the overworld from its corner; `heading` is 1024 to a full turn |
| `flags` | The [state flags](../systems/scene-logic.md) that are not 0 |

## Rules

- **Only what differs.** What the game's own files say is not in it: no name of a file, no
  record of a table, no flag that is 0.
- **What belongs to a member is under that member**, whoever plays it. That goes for what a
  player has seen of the maps and for the quick keys as soon as the engine has them, so that
  the host's file has them for [every player of a network
  game](saved-games.md#what-the-other-players-of-a-network-game-lose).
- **A key that the program does not know is left alone**, so an addition that an older program
  can do without needs no new version. One that it cannot do without does.
- **A file is never half written.** The new one is written beside the old one and takes its
  place once it is whole (`odl::formats::replace_file`).

## A saved game of the original

`Save::from_original` takes the member that is played, with the position and the heading; the
time of the day; and the state flags. The level is the first of the segment
[whose footprint](segment-table.md) holds the position. Everything else of the file is left
out, because the engine has no use for it yet: the other members, what each is and carries,
and what became of the segments.

A game in segments 1 to 3 is refused. They are terrain with coordinates of their own, and the
engine has segment 0 alone.

## What the game program does

F5 saves and F9 loads, or the keys of the actions `quick_save` and `quick_load` in
[`settings.json`](configuration.md#what-the-code-here-does). The file is `quick-collectors.json`
or `quick-steam.json` in the folder `saves` beside that of the import. `--load <file>` starts
from any file of either format. A game that cannot be loaded is reported, and the one that is
going on stays.

A loaded segment begins anew, as [one that the party comes back
to](../systems/party-movement.md#the-game-program) does: doors, props and creatures are as the
game's files have them.
