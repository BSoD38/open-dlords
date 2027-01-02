# Documentation

**New here?** Start with [the roadmap](roadmap.md) to see what works, and [how to play](playing.md) to try it. To work on
the code, read [the parts of the code](code-parts.md) and then the page of the system you are interested in.

- [Roadmap](roadmap.md)
- [How to play](playing.md)
- [The viewer](viewer/README.md), for looking at [levels](viewer/levels.md), [the overworld](viewer/overworld.md) and
  [effects](viewer/effects.md)
- [Faults of the original games](original-faults.md), and which ones are fixed
- [Mixing the rules of both versions](systems/rulesets.md)
- [The parts of the code](code-parts.md)
- [Reverse-engineering guide](reverse-engineering.md)
- [What files the two versions have](inventory.md)
- [File formats](formats/README.md), and [the tables](formats/tables/README.md) of items, models, segments and so on

## How the game works

**The player**

- [Player movement](systems/player-movement.md), and [the areas that move a player](systems/force-areas.md)
- [The camera](systems/camera.md)
- [Character growth](systems/character-growth.md)
- [Inventory](systems/inventory.md)

**Fighting**

- [Combat](systems/combat/README.md), with pages on [swings, the guard and combos](systems/combat/swings.md), [the moves of each body
  type](systems/combat/moves.md), [shooting and throwing](systems/combat/missiles.md), [what a hit
  does](systems/combat/damage.md), [immunities](systems/combat/immunities.md), [Steam's rules](systems/combat/steam.md)
  and [this engine](systems/combat/engine.md)
- [Spells](systems/spells.md)
- [Statuses, healing and death](systems/statuses.md)

**The world**

- [Creature behaviour](systems/creature-behaviour.md)
- [NPC scripts](systems/npc-scripts.md)
- [Areas, switches, traps and events](systems/scene-logic.md), and [the instructions of events](systems/event-instructions.md)
- [Random encounters](systems/random-encounters.md)
- [Moon Bridges](systems/moon-bridge.md)
- [Monsters and items](systems/monsters-and-items.md)
- [Treasure and shops](systems/treasure.md)

**Graphics and sound**

- Drawing [models](systems/model-drawing.md), [levels](systems/level-drawing.md), [the
  overworld](systems/terrain-drawing.md) and [the sky](systems/sky-drawing.md)
- Animating [creatures](systems/creature-animation.md) and [props](systems/prop-animation.md)
- [Effects](systems/effects/README.md), with pages on [effects that give no light](systems/effects/kinds.md), [beams, lightning,
  streams and clouds](systems/effects/beams.md), [particles](systems/effects/particles.md), [lights](systems/effects/lights.md), [launching
  them](systems/effects/launching.md), [emitters on items and creatures](systems/effects/carried-emitters.md) and [this
  engine](systems/effects/engine.md)
- [Audio](systems/audio.md)

**The interface**

- [The UI](systems/ui/README.md), which lists the pages on each of its parts

**Planned**

- [Multiplayer](systems/multiplayer.md)

## Writing a page

**Write for somebody who does not know the subject yet.**

- Start with one or two sentences on what the page is about, then say where the knowledge comes from (**Source:**).
- Put the main points first: what it does, then the exact rules, then the details of the code.
- Keep a page under about 3,000 words. Split it by topic when it grows past that, into a folder with the main
  page as its `README.md`. Tables for looking things up may be longer.
- Explain a thing on one page only, and link to it from the others.

**Write the way you would explain it to a colleague.**

- Use short sentences with a clear subject: "The player drops the item", not "What the player lets go of is dropped".
- Name things again instead of writing "the one", "it" or "that of" when the reader would have to look back.
- Use common words, and the usual terms of game engines.
- Leave out how something was found, and what the page used to say. Git keeps the history.
- Say "the Collector's Edition" and "Steam".

**Mark what is certain.**

- Give the address of a routine in parentheses at the end of the sentence, or in a table at the end of the page.
- Say so when something was not checked, or is a guess.
- Never paste decompiled code, and make up the data in examples.
