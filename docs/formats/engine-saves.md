# Saved games of this engine

The engine saves in a format of its own. The [original's saved games](saved-games.md) can be
loaded into it, and the original cannot read what it writes: that is not a goal.

`odl::data::Save` reads and writes the file, which is JSON as `settings.json` is:

```json
{
  "version": 3,
  "release": "collectors",
  "name": "By the gate",
  "saved_at": 1798761600,
  "segment": 7,
  "level": 2,
  "day": 3,
  "hour": 21.25,
  "players": [
    {
      "position": { "x": 3584.0, "y": -300.0, "z": 1024.0 },
      "heading": 256.0,
      "character": {
        "id": "0b9e6c1a-5f27-4d38-9a64-e1c07d52b8f3",
        "name": "Adventurer",
        "race": 0,
        "is_female": false,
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
        "under_water_for": 0.0,
        "carried": [{ "item": 120, "amount": 1, "worn": false }],
        "quests": [{ "quest": 83, "value": 1 }],
        "dialogue_states": [
          { "script": 37, "flags": 2, "topics": [{ "word": "Letter", "asked": true }] }
        ]
      }
    }
  ],
  "flags": [
    { "segment": 7, "number": 12, "value": 1 }
  ],
  "segments": [
    {
      "number": 7,
      "triggers": [{ "number": 3, "active": true, "last_seen": 1, "arguments": [] }],
      "switches": [{ "number": 1, "on": true, "enabled": true }],
      "levels": [
        {
          "number": 2,
          "doors": [{ "door": 4, "position": 320.0, "left": null }],
          "creatures": [
            {
              "object": 9,
              "position": { "x": 100.0, "y": 0.0, "z": -200.0 },
              "heading": 256.0,
              "lies_for": 0.0
            }
          ]
        }
      ]
    }
  ]
}
```

| Key | Meaning |
|---|---|
| `version` | 3. Versions 1 and 2 are read as well. Version 1 has no `character`, and up to version 2 the `amount` of a crystal and of a rune stone is the number of its charges. A key that had another name in an older file is read by that name too. A file of any other version is refused |
| `release` | `collectors` or `steam`: a game goes on with the files of the release it was begun with |
| `name` | What the player typed as the name of the saved game, or the tag in the Steam release. Empty for a quick save and in a file without the key |
| `saved_at` | When it was saved, in seconds since the start of 1970 in UTC. In a file without the key it is not known, and a list shows the time of the file |
| `segment`, `level` | Where the player is. Levels count from 1, and 0 is the overworld |
| `day` | The day of the game, from 1. 1 in a file without the key |
| `hour` | Time of the day, 0 to 24 |
| `players` | The player, the one that is played first. `position` is in world units from the origin of the level, or on the overworld from its corner; `heading` is 1024 to a full turn |
| `character` | [What the player is, has and knows](#the-character-of-a-player). One without it gets the character that a new game starts with |
| `flags` | The [state flags](../systems/scene-logic.md) that are not 0 |
| `segments` | [What became of each segment](#what-became-of-a-segment) that the player has been in. Any other, and all of them in a file without the key, are as the game's files have them |

## The character of a player

`odl::data::Character`. How the numbers come about is on
[the page of a character's growth](../systems/character-growth.md).

| Key | Meaning |
|---|---|
| `id` | A random UUID in lower case, which the character gets the first time that it is saved and keeps. [Its saved games](#the-files-of-the-saved-games) are kept by it. A file without the key is of a character that has none yet |
| `name` | In UTF-8, as every text of the file |
| `race`, `is_female` | The race, 0 to 7, and the sex |
| `classes` | The five places for a class, in the order taken: 0 for none, and below 0 while the quest for the class is open |
| `heraldries` | The numbers of those that it has |
| `attributes` | Strength, intellect, dexterity, agility, vitality and honor, without what gear adds |
| `skills` | The level of each skill that it has |
| `skill_experience` | The experience that it has towards the next level of a skill, for each skill with any. None in a file without the key |
| `level`, `experience` | |
| `points` | To spend: on anything in the Collector's Edition, on skills in the Steam release |
| `attribute_points`, `mana` | Of the Steam release, 0 in the Collector's Edition |
| `mana_clock` | The seconds that count towards [the next point of mana](../systems/spells.md#learning-mana-and-cooldowns). 0 in a file without the key |
| `bank` | The experience of the Steam release that has bought no skill point yet. 0 in a file without the key |
| `hit_points`, `gold` | |
| `under_water_for` | The seconds for which it has [held its breath](../systems/statuses.md#under-water). 0 in a file without the key |
| `carried` | Each item by its [number](tables/item-table.md), how many of it, and whether it is worn. One that has worn has `condition`, what is left of its durability, and one that is not made as its record says has `make`: its `quality`, its `grade` and its `bonuses`, each with its [kind](tables/item-table.md#item-instances) and its amount. One that was [used](../systems/inventory.md#using-an-item) has `cooldown`, the seconds until it can be used again. One that has lost [charges](../systems/spells.md#what-a-cast-takes) has `spent`, how many of them, and one that gets charges back has `recharging`, the seconds that count towards the next. `learned` is `true` for a spell or an ability in the book of a player of the Steam release, `identified` is `false` for one that has yet to be [identified](../systems/inventory.md#identifying), `duplicate` is `true` for one that a player of the Collector's Edition [has already](../systems/inventory.md#a-second-one-of-an-item), and `slot` is its [slot in the pack](../systems/inventory.md#the-slots-of-steams-pack) there. An item without one, as in an older file, or with one that it cannot have, gets that of a new item once the game goes on |
| `quick_slots` | What is on the quick slots: the `slot`, counted from 0, and the number of the `item`, which the player need not carry any more. Steam has 24 of them, in two rows of twelve, and the Collector's Edition the first 8, its quick keys. Nothing for an empty one, and no `quick_slots` in an older file |
| `identify_fatigue`, `repair_fatigue` | How tired [identifying](../systems/inventory.md#identifying) and [mending](../systems/inventory.md#mending) have made a player of the Collector's Edition: the `points`, and in `clock` the seconds that count towards the next one that goes off. Neither is there for one that is rested |
| `ranged_in_hand` | Whether it holds [its ranged weapon](../systems/inventory.md#the-melee-and-the-ranged-weapon) and not the melee one. `false` in a file without the key |
| `status_effects` | [Its status effects](#status-effects). Nothing in a file without the key |
| `quests` | The values that are not 0, of 256 |
| `dialogue_states` | For the NPCs of each [script](../systems/npc-scripts.md) that had to do with the player: the 32 bits that the script keeps of it (`pflag`), and what the player can ask them about, in the order learned, with whether they have asked |

A race, a heraldry, a skill, a quest, a status or a quick slot that the game has no number for is refused, and so is an
`id` that is no UUID: it becomes the name of a folder.

### Status effects

`odl::data::StatusEffects`, of a player and of a creature. All times are in seconds, and what a file
leaves out is 0 or none. A time or a number beyond what play gives becomes the nearest that the
rules can reckon with: 0 to 1,000,000, 16 for the level of a poison and 3 for a `count`.

| Key | Meaning |
|---|---|
| `statuses` | Each [status](../systems/statuses.md#the-statuses) by its number, and the time `left` |
| `conditions` | The time left of each of the 14 [conditions](../systems/statuses.md#the-conditions), by their numbers |
| `held`, `rooted` | For how long it cannot act, and cannot walk |
| `hold_action` | The action that its body plays while it is held |
| `poison`, `next_poison`, `poison_wanes` | The level of the [poison](../systems/statuses.md#poison), the time to its next damage and until it may lose a level |
| `diseased`, `stone` | |
| `owner`, `owned_for` | The player that it fights for, and for how long, 0 for good |
| `flees`, `aura` | Of the Steam release: how long it runs away in fear, and the points left of Divine Aura |
| `burn` | [Its fire or wound](../systems/statuses.md#fire-and-wounds): the time `left` of the `total_seconds`, the time to the `next` damage, the `strength`, the `sprite` of the flames with their `place` from its feet, `size` and `growth` a second |
| `enchantment` | The `spell` on its melee weapon, and the time `left` |
| `holds`, `frosts` | Of the Steam release: how often a player was held or frozen lately (`count`), and when that is `forgotten_in` |

## What became of a segment

`odl::data::SegmentState`, in `engine/data/segment_state.h`. A list that is empty and a value
that is as in a fresh object are left out. The records of the
[scene tables](tables/scene-tables.md) are named by their numbers, from 1, and only those that are
not as the tables have them are there.

| Key | Meaning |
|---|---|
| `number` | Of the segment, 0 for the overworld |
| `triggers` | Whether it is on, the value of its flag when that was last looked at, and its arguments if an event has changed them. A flag that was seen fires nothing again |
| `areas` | Whether it is on, and whether the player is in it |
| `switches` | How it stands, whether it can be used, and in `unlocked` whether it [needs its key no more](../systems/scene-logic.md#switches) |
| `specials`, `traps` | The numbers of those that are over. Traps count from 0. The prop of one that is over is open |
| `rolled_traps` | The locks and the traps that [wait for an attempt](../systems/scene-logic.md#traps): the `trap`, counted from 0, the `effect` that its first use has kept of those of its record, 0 for a lock, whether the lock is `jammed`, and the `times_sprung` of a trap that wears out. One whose trap is over, or whose effect the record does not have, is passed over |
| `props` | What an event has done to a prop, or to an item that lies in the world: whether it is `shown`, `on` and `usable`, how far it is from where it was placed (`offset`), where its walk ends (`walks_to`) and how fast it goes (`speed`). `in_place_of` is the prop that it was [swapped](../systems/event-instructions.md#props) with, from where the two distances count then, 0 for none. `circle` is the way of one that [goes round a point](../systems/event-instructions.md#objects-that-move): the `centre`, the `radius`, the `angle`, the `speed`, and in `others_before` how many objects were under way before it. `light` is the [light](../systems/event-instructions.md#effects-sounds-and-lights) that a prop with an emitter was given: its `radius` and its `colour` |
| `beams` | The [beams of light](../systems/event-instructions.md#effects-sounds-and-lights) between props: the `kind`, a row of the table of beams, the `number` that an event ends it by, the props `from` and `to` with the sockets `from_socket` and `to_socket`, and how far both ends are `raised_by` |
| `waiting` | The events that go on later: the trigger, the instruction, who set it off, and what it waits for |
| `woken` | Creatures that an event woke on a level where the player has not been since |
| `vulnerabilities` | Creatures of such a level that an event has made [impossible to hurt](../systems/event-instructions.md#what-cannot-be-hurt), or possible to hurt again: the `creature` and `can_be_hurt`, in the order in which it was said |
| `attached` | Items that an event or a switch has [put at a prop](../systems/event-instructions.md#items) of such a level: the `prop`, the `item`, 0 to take away what the prop holds, and `held` for one that nobody can pick up |
| `placed_items` | Items that events have [placed over props](../systems/event-instructions.md#items) and that nobody has taken: the `slot`, the `item`, the `prop`, the `offset` from it, the `heading`, and whether the item is `usable`, that is, can be picked up |
| `chessmen` | The four [chessmen](../systems/event-instructions.md#the-chessmen): the `direction` each goes, 1 or -1, and the `square` he is on, from 0, or -1 before his first move |
| `spawners` | The [spawners](../systems/event-instructions.md#spawners) that go on: the kind that comes `next`, what the trigger says of the place, the effect, the two sounds and the times, the `seconds_left` until it goes on, whether its effect has been shown, how many it has `spawned` and are `left_in_group`, and the numbers of those that are `living` |
| `encounters_on` | Whether the game starts [random encounters](tables/segment-table.md#the-random-encounters) there, once an event or a pick-up has said so |
| `stops_healing` | Whether [nothing heals](../systems/event-instructions.md#the-text-and-the-end) there |
| `encounter_tables` | The [tables](tables/encounter-table.md#the-table-of-a-place) that events have given the levels: the `table`, and the `level` counted from 1, none for every level |
| `levels` | The levels that the player has been on, and 0 for the overworld |

| Key of a level | Meaning |
|---|---|
| `doors` | Those that are not shut: how far each is open, and how far it still goes if it stops before its end |
| `waypoints` | Those at a door that are not as with every door shut |
| `creatures` | All of them, by their numbers among the objects: place, heading, hit points, what it does, [how it behaves](../systems/creature-behaviour.md) and how far [its script](../systems/npc-scripts.md) has come (`script`, [below](#the-script-of-a-creature)). A dead one has `lies_for`, the seconds until it is gone, and `holds`, the numbers of the [items on its body](../systems/treasure.md#what-the-dead-leave). One whose shield has worn has `shield_condition`, 0 for one that broke, and one whose weapons have worn has `weapon_condition` and `second_weapon_condition`. One without a script that an event has made impossible to hurt has `cannot_be_hurt`; for one with a script, the `orders` of the script say so. One of a kind that both walks and [flies](../systems/creature-behaviour.md#flying) has `flies`, whether it is in the air. `status_effects` is [as that of a player](#status-effects) |
| `broken` | The [props in pieces](../systems/prop-animation.md#a-prop-that-breaks), by their numbers among the objects |
| `spawned` | The living creatures that [an encounter spawned](../systems/random-encounters.md#what-the-code-here-does): the monster, its [spawn flags](../systems/monsters-and-items.md#a-monster), its number among the objects, what one of `creatures` has, and `stronger`, the tenths that the encounter or the spell added to its [strength](../systems/statuses.md#the-strength-of-a-creature). One that a [spell has summoned](../systems/spells.md#summoning) has `summoned`: its `owner`, 0 for the player and none once it has broken free, the `seconds_left` until it leaves, and `loyal_for`, the seconds until it may break free |
| `taken` | The items placed there that somebody has picked up, likewise |
| `dropped` | What a prop, a creature or the player has [dropped](../systems/treasure.md#how-long-an-item-lies-there): the number of the item, its place and its `angles` (in an older file the `heading` alone), the seconds until it is gone for one that does not stay, whether stars rise from it, its `make` as of one that is carried, in `held_by` the number of the prop that holds it, 0 for none, and in `carried` the item as [the player had it](#the-character-of-a-player), for one that comes from the pack or is not identified |

A record, a door, a creature, a prop or an item that the game's files do not have is passed over. A
creature or an item that is nowhere near the world is refused.

Not kept: an attack on its way, the walk of a creature from waypoint to waypoint, which it plans
anew, and an [area that an event has
moved](../systems/event-instructions.md#an-area-that-goes-with-a-prop), which the original does not
keep either. Nor what a creature has cast: it has its whole pool again.

### The script of a creature

`script` has the state of the interpreter: what the script waits for, its handlers, flags and timers,
its orders, its gold, and the conversation. What is as at the start is left out. `lines` are those that
nobody has taken yet, which are none in a game that is saved in play. Each has its `text`, whether it is
a remark (`overhead`), and the number of its `message`. `offered` are the ready-made topics of the
conversation. Three keys are not in an older file:

| Key | Meaning | Without it |
|---|---|---|
| `withheld` | Those of `offered` that are switched off | None are |
| `kind` of a line | 0 for a line of the NPC, 1 for one of the player. Of the game: 2 and 3 for an item given and taken, 4 and 5 for gold given and taken, 6 for experience. 7 empties the conversation | 0 |
| `number` of a line | The number of the item, or the amount | 0 |

## Rules

- **Only what differs.** What the game's own files say is not in it: no name of a file, no
  record of a table, no flag that is 0.
- **What belongs to a player is under that player**, whoever plays it. That goes for the quick
  slots, and for what a player has seen of the maps as soon as the engine has that, so that
  the host's file has them for [every player of a network
  game](saved-games.md#what-the-other-players-of-a-network-game-lose).
- **A key that the program does not know is left alone**, so an addition that an older program
  can do without needs no new version. One that it cannot do without does.
- **A file is never half written.** The new one is written beside the old one and takes its
  place once it is whole (`odl::formats::replace_file`).
- **`segments` comes last.** It is over 95 % of a file, even early in the game, and
  [a list of saved games](#the-files-of-the-saved-games) reads only what is before it.

## A saved game of the original

`Save::from_original` takes the player that is played, with the position and the heading; the
day and the time of the day; and the state flags. The level is the first of the segment [whose
footprint](tables/segment-table.md) holds the position.

Of the player's sheet it takes the name, the race and the sex, the classes, the attributes
without gear, the skills with their experience, the level, the experience, the points, the bank
of the Steam release, the hit points, the mana, the gold and what it carries, with the
condition, the make, the charges and the cooldown of each, and whether it is identified. It takes
what is on the quick slots, without a number that no item has. Of the Collector's Edition those are
the quick keys whose item is still at its place, and it takes how tired the player is, and which items
are duplicates. Its heraldries and quests, and what
the characters know of it, are left out: [the reader](saved-games.md) does not give them yet,
so a game of the original does not go on with its quests where they were. The other players and
what became of the segments are left out too.

A game in segments 1 to 3 is refused. They are terrain with coordinates of their own, and the
engine has segment 0 alone.

## The files of the saved games

Each character has a folder for its saved games, named by its `id`, in the folder `saves` beside
that of the import:

```
saves/collectors/0b9e6c1a-5f27-4d38-9a64-e1c07d52b8f3/quick.json
saves/collectors/0b9e6c1a-5f27-4d38-9a64-e1c07d52b8f3/quick.bmp
saves/collectors/0b9e6c1a-5f27-4d38-9a64-e1c07d52b8f3/4.json
saves/collectors/0b9e6c1a-5f27-4d38-9a64-e1c07d52b8f3/4.bmp
saves/steam/…
```

`engine/data/save_files.h` lists, writes and deletes them. A `SaveSlot` says which one: the `id` of
the character, and the quick save or a number. What a number means is up to the menu: a slot of the
Collector's Edition, or a number of the Steam release, which counts on.

- **The names of the files come from the slot alone.** What a player types is in the JSON and never
  in a path, and an `id` that is no UUID is refused.
- **The picture** is a BMP of 24 bits per pixel. The game program takes it of the scene without the
  UI, 400 × 320: twice the preview of [Steam's menu](../systems/ui/menus.md), whose sides are 5 to 4.
  The Collector's Edition draws it into a square. A saved game without a picture, or with one that
  cannot be read, is whole.
- **Writing** replaces the JSON first. If that fails, the old game and its picture stay as they
  were. The old picture goes as soon as the new JSON is there, and then the new one is written.
- **Deleting** removes the JSON and the picture of the one slot. The folder stays.
- **A list** has the name, when it was saved, the day and the hour, the segment, and each player
  with the level (`SaveSummary`), the newest game first. A file that cannot be read is reported and
  left out, and one whose name is not that of a slot, such as `07.json`, is passed over. A file that
  is damaged in its `segments` is listed, and refused when it is loaded.

## What the game program does

Insert saves and Home loads, or the keys of the actions `quick_save` and `quick_load` in
[`settings.json`](configuration.md#what-the-code-here-does). Nothing writes a numbered game yet, and
nothing shows the name and the picture: the [menus](../systems/ui/menus.md) will. The clock of the
engine stands still so far, so the day and the hour stay those of the file that was loaded.

Home loads the quick save of the character that is played. If it has none, a window lists those of
all characters, the newest first, and so does the window in which a new game begins. `--load <file>`
starts from any file of either format, wherever it is. A character without an `id`, as one of the
original has, gets one when it is saved, so that loading its file again and saving makes another
folder. When a game cannot be loaded or saved, [the message
box](../systems/ui/message-box.md#what-the-code-here-does-with-a-box) says so, and the game that is going
on stays.

A game that was saved on the map where the player is loads in a few milliseconds: the walls or the
blocks of the overworld and the models stay (`LevelScene::restart`, `OverworldScene::restart`), and
what lives and lies there is made again from the file. The map is loaded whole for another one, or
for a player with another body type.

A loaded segment is as it was, as [one that the player comes back
to](../playing.md) is. On the overworld the player is put on the
ground, or on the prop that is under its saved height and no more than 4,096 units below it: the
floor of a building that stands over the ground. One that was saved with its feet in water stays
where it was.
