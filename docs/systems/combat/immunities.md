# Immunities

A few creatures cannot be beaten by plain fighting. The code of the game names each of them by a number. It keeps
attacks away from some, and it lets a single item hurt two others. This page lists them, says how each is meant to be
beaten, and explains the healing of Nauselom.

Part of [combat](README.md), which lists the other pages on the subject.

**Source:** the routines of a strike and of a missile in both versions, and the scripts of the NPCs, which are the same
in both. None of it was tried in the running games. How a creature is meant to be beaten is read from its script, and
the page says where that is a guess.

## What keeps a creature from harm

Three things do. One creature can have more than one of them.

- **Its script.** [`setbflag(2)(1)`](../npc-scripts.md#who-is-told-of-an-attack) lets no strike and no missile hit the
  NPC. `vulnerable(1)` lets them hit, but nothing takes hit points off the NPC: no strike, missile, spell or status.
- **Its monster number.** Nothing that a player does damages monster 659, Agula: no strike, missile, spell or status,
  and no effect of a weapon. Another creature and a trap damage Agula like any monster.
- **Its NPC number**, which is the number of its script. The routine of a strike and the routine of a missile compare it
  with five numbers before they roll anything.

| NPC | Who | A strike | A missile |
|---|---|---|---|
| 15 | Mister Gribbs, monster 414, a doorman in segment 40 | Nothing happens | Flies on |
| 43 | Lord Kingston, monster 470, in segment 45 | A player's: nothing, but his script is told | Flies on |
| 44 | The Shadow Wraith, monster 469, in segment 45 | With item 214, Shadowslayer: [it hurts](#the-one-item). With anything else: nothing, but its script is told | Flies on |
| 46 | Nauselom, monster 472, in segment 45 | As on any creature. Item 215, the Rod of Divinity, [does more](#the-one-item) | As on any creature |
| 52 | Volgar, monster 489, in segment 6 | Nothing, but his script is told | Flies on |

The number that the game compares is the NPC number of the creature, which its monster record gives it. It is not the
monster number, and it is not the type of the monster.

"Its script is told" means what [an attack on any NPC](../npc-scripts.md#who-is-told-of-an-attack) does. A missile that
flies on tells nobody.

The table holds whoever attacks: a player, a summoned creature or any other creature. Only the strike on Lord Kingston
asks who deals it. Bit 2 of the script is tested before the table, so an NPC that has the bit set gets what the bit
gives.

A spell, a status and the strike effect of a weapon are in other routines, which know none of the five numbers. Against
those, the four protected NPCs have only what their scripts set: bit 2 for Mister Gribbs, bit 2 and `vulnerable(1)` for
Lord Kingston, and `vulnerable(1)` for the Shadow Wraith and Volgar. Nauselom has nothing but his resistances.

## The one item

Item 214 on the Shadow Wraith and item 215 on Nauselom count as [a weapon made against the type of its
target](README.md#an-attack) does: S is 5 higher, and the damage that gets through is doubled at the end. In Steam the
skill is [10 higher](steam.md). Only a strike counts. A missile does not, and neither does the magic that the Rod
shoots.

- **Shadowslayer on the Shadow Wraith** takes hit points off although the script says `vulnerable(1)`. Nothing else in
  the game gets past `vulnerable` (`00418630`, Steam `0041e4d0`).
- **The Rod of Divinity on Nauselom** sets state flag 125 of the loaded segment to 1. The flag is set before the roll,
  so a strike that he parries sets it too.

The Rod is a weapon that shoots magic and that can also strike. Only the strike sets the flag.

## How Nauselom heals

Script 46 looks at Nauselom every half second while he fights. When he has lost more than 200 hit points since the last
look that counted, the script does this:

1. While flag 125 of segment 45 is 0, it gives him all his hit points back (`setpcdata(-2)(1)(0)`). Until the fourth
   stone is in its place (flag 123), he also stops fighting and waits.
2. It drops the next of five stones (items 205, 211, 207, 208 and 209), and moves him to another of five places with
   effect 123.
3. He fights again once the stone that he dropped is in its place (flags 120 to 123).

So every 200 points of damage undo themselves until the Rod has struck him once. From then on he no longer heals and no
longer stops fighting, and he dies like any monster. He has 1,500 hit points and more in the Collector's Edition, and
1,200 and more in Steam. The script does not look at him while he waits for a stone.

## How each is meant to be beaten

- **Mister Gribbs** is not meant to die. His script answers an attack by healing him fully.
- **Lord Kingston** is not meant to die. His script makes him vanish once flag 98 of segment 45 is set.
- **The Shadow Wraith** dies by strikes with Shadowslayer and by nothing else. Its script asks whether the party has
  item 214. What it does then was not read.
- **Volgar** of segment 6 is not meant to die there. His script ends the fight once [Galdryn's
  Horn](../inventory.md#galdryns-horn) has been blown at him (flag 13 of segment 6).
- **Nauselom** dies once the Rod of Divinity has struck him, as above.
- **Agula** is the monster of quest 42, and its death settles the quest. A creature that fights for the player can kill
  it, and so can a trap. That this is how the player is meant to win is a guess from the rule.

## Shaduroth

Shaduroth is monster 611 and NPC 103. None of the rules above is about him: the player's own attacks kill him.

His script keeps him safe with bit 2 and `vulnerable(1)` while he and Volgar (monster 610, NPC 102) talk in the last
scene. Volgar has the Rod of Divinity in his hand, which his script puts there as it starts. Near the end that script
has him attack Shaduroth at once (`fightfoe`): the Rod [shows an effect](../effects/launching.md#weapons-and-items) and
does nothing, and the script goes on two seconds later. Shaduroth casts spell 128 at Volgar, and Volgar drops items 115,
277 and 309 and dies by his own script (`suicide`), which lets the Rod fall. Then the script of Shaduroth clears bit 2
and `vulnerable`, and he attacks the player. Galdryn, NPC 104, fights him too once the horn has freed Galdryn.

**In the Collector's Edition** a strike or a missile takes less off Shaduroth: half of the damage, plus random below
that half (`00426d60`, `00428ba0`). Steam has no such rule.

## What this engine does

`odl::rules::attack_exception` has the table and the one item. `odl::simulation::Simulation::resolve` asks it for every
strike and every missile that reaches a creature, from the player or from another creature.
`odl::rules::CombatRules::empower` makes a strike that of the one item. The rule of monster 611 is in the attack of the
Collector's Edition. The healing is [`setpcdata`](../npc-scripts.md#what-this-engine-does) in the script interpreter.

Volgar of the last scene has the Rod in his hand by `equipitem`. When `fightfoe` has him attack,
`odl::simulation::Simulation::magic_shot_of` makes the shot of the Rod the effect of kind 21 on Shaduroth, which hurts
nobody. `suicide` kills him, and the Rod falls as what any dead creature held does.

Not as in the game:

- A weapon that is made against the type of its target gets nothing for it. Only the two items above do.
- The last scene was not tried in play from its beginning to its end. Tests hold its parts: the Rod in Volgar's hand,
  its effect on Shaduroth, and a death by `suicide` that lets fall what the script has put on.

## Where it is in the code of the games

| What | 1.5C | Steam |
|---|---|---|
| A strike | `00426d60` | `0042b0d0` |
| A missile | `00428ba0` | `0042d9b0` |
| Whether a creature can be hurt | `00418630` | `0041e4d0` |
| The script interpreter, `setpcdata` | `004caed0` | `004e8950` |
