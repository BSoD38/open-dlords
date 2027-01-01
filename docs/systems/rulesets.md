# The rules of either version

The Collector's Edition and the Steam release do not play by the same rules. A game goes by those
of the version that is played, but for four groups of rules that the player can take from either
version. They are the `rules` of [`settings.json`](../formats/configuration.md#what-the-code-here-does),
and the window that Pause opens has a list for each.

| Group | What it covers | Asked of the other version |
|---|---|---|
| `movement` | [The speeds, the jumps, the rolls, the swimming and the way the keys turn the player](player-movement.md#the-steam-release) | Nothing |
| `encounters` | [How many creatures a random encounter brings, how strong they are and of which monsters](random-encounters.md#the-steam-release) | Its folder, for the rules of the Collector's Edition in a game of Steam |
| `locks` | [The attempt at a lock or a trap, the button BASH, and what an attempt comes to](scene-logic.md#the-steam-release) | Nothing |
| `loot` | [What the dead leave, on the ground or on the body, and how long the body lies there](treasure.md#what-the-dead-leave) | Nothing |

A change applies at once. A player who is at a lock leaves it when the rules of the locks change.
A saved game does not have the rules: it goes on by those that are set.

## The folders of both versions

```sh
open-dlords "/path/to/the version that is played" "/path/to/the other version"
```

The order says which one is played: its levels, items, monsters, saved games and characters. The
program tells the versions by their executables, and refuses two folders of the same one. The
other folder is [imported](../viewer.md#the-import) as the first is, into a folder of its own, and
only its tables are read. A rule that needs it and does not have it gives way to that of the
version in play. The setting stays as it is, and the window of the settings says that it is not in use.

**Monsters have other numbers in the two versions.** The Steam release put new monsters in the
place of old ones: 391 is an Occult Adept in the Collector's Edition and a Deadly Asp in Steam's, 398
a Town Guard and a Venom Stinger. So the encounter tables cannot simply be exchanged:

- The tables of the Collector's Edition name monsters that a game of Steam has too, under the same
  numbers. With both folders, its encounters in a game of Steam are drawn from them.
- [Five tables](../formats/encounter-table.md#the-tables) of the Steam release name its new
  monsters. A game of the Collector's Edition keeps its own tables under the rules of Steam, with or
  without the other folder.

## What the groups leave out

- A character keeps the skills of the version that it was made in, by their numbers there. The Collector's
  Edition has no Bash, so its character forces a lock under the rules of Steam as one without the
  skill does: with 10 % at level 1 and 5 % from level 2 on.
- What a fall costs goes with the fight, not with `movement`.
- [How a find is made](treasure.md#how-a-find-is-made) goes with the items of the version in play. Those
  of the Collector's Edition have no quality to roll.

**Not to choose yet**: the fight, the spells, the statuses, the growth of a character and what it can
wear. They rest on the character sheet and on the tables of the items and the monsters, which
the versions number and fill in differently: a point buys a skill in Steam, and a skill costs
thousands of them in the Collector's Edition. A character would have to be converted, or keep
the rules that it was made by.

## What the code here does

`odl::data::RuleChoice` is what the player asks for. `rules_of` (`game/rulesets.h`) says which version
a group goes by, and `can_go_by` whether it can. `Play::set_rules` gives the outcome to every scene that is
loaded: `Simulation::set_rulesets` for the movement, the locks and the loot, and
`Simulation::set_encounter_rules` with the tables. The tables of the other version are
`Game::other_version`. Without these calls a simulation goes by the version of its combat rules, as
the viewer does.
