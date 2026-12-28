# Saved games of this engine

The engine saves in a format of its own. The [original's saved games](saved-games.md) can be
loaded into it, and the original cannot read what it writes: that is not a goal.

`odl::data::Save` reads and writes the file, which is JSON as `settings.json` is:

```json
{
  "version": 2,
  "release": "collectors",
  "segment": 7,
  "level": 2,
  "hour": 21.25,
  "members": [
    {
      "position": { "x": 3584.0, "y": -300.0, "z": 1024.0 },
      "heading": 256.0,
      "character": {
        "name": "Adventurer",
        "race": 0,
        "woman": false,
        "classes": [1, 0, 0, 0, 0],
        "heraldries": [0],
        "attributes": [15, 12, 13, 12, 14, 10],
        "skills": [{ "skill": 2, "level": 1 }],
        "level": 1,
        "experience": 0,
        "points": 10000,
        "attribute_points": 0,
        "hit_points": 48,
        "mana": 0,
        "gold": 0,
        "carried": [{ "item": 120, "amount": 1, "worn": false }],
        "quests": [{ "quest": 83, "value": 1 }],
        "acquaintances": [
          { "script": 37, "flags": 2, "topics": [{ "word": "Letter", "asked": true }] }
        ]
      }
    }
  ],
  "flags": [
    { "segment": 7, "number": 12, "value": 1 }
  ]
}
```

| Key | Meaning |
|---|---|
| `version` | 2. Version 1 is read as well: it has no `character`. A file of any other version is refused |
| `release` | `collectors` or `steam`: a game goes on with the files of the release it was begun with |
| `segment`, `level` | Where the party is. Levels count from 1, and 0 is the overworld |
| `hour` | Time of the day, 0 to 24 |
| `members` | The party, the one that is played first. `position` is in world units from the origin of the level, or on the overworld from its corner; `heading` is 1024 to a full turn |
| `character` | [What the member is, has and knows](#the-character-of-a-member). One without it gets the character that a new game starts with |
| `flags` | The [state flags](../systems/scene-logic.md) that are not 0 |

## The character of a member

`odl::data::Character`. How the numbers come about is on
[the page of a character's growth](../systems/character-growth.md).

| Key | Meaning |
|---|---|
| `name` | In UTF-8, as every text of the file |
| `race`, `woman` | The race, 0 to 7, and the sex |
| `classes` | The five places for a class, in the order taken: 0 for none, and below 0 while the quest for the class is open |
| `heraldries` | The numbers of those that it has |
| `attributes` | Strength, intellect, dexterity, agility, vitality and honor, without what gear adds |
| `skills` | The level of each skill that it has |
| `level`, `experience` | |
| `points` | To spend: on anything in the Collector's Edition, on skills in the Steam release |
| `attribute_points`, `mana` | Of the Steam release, 0 in the Collector's Edition |
| `hit_points`, `gold` | |
| `carried` | Each item by its [number](item-table.md), how many of it, and whether it is worn |
| `quests` | The values that are not 0, of 256 |
| `acquaintances` | For the characters of each [script](../systems/npc-scripts.md) that had to do with the member: the 32 bits that the script keeps of it (`pflag`), and what the member can ask them about, in the order learned, with whether it has asked |

A race, a heraldry, a skill or a quest that the game has no number for is refused.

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
[whose footprint](segment-table.md) holds the position.

Of the member's sheet it takes the name, the race and the sex, the classes, the attributes
without gear, the level, the experience, the points, the hit points, the mana, the gold and
what it carries. Its skills, heraldries and quests, and what the characters know of it, are
left out: [the reader](saved-games.md) does not give them yet, so a game of the original does
not go on with its quests where they were. The other members and what became of the segments
are left out too.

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
game's files have them. On the overworld the member is put on the ground, or on the prop
that is under its saved height and no more than 4,096 units below it: the floor of a
building that stands over the ground.
