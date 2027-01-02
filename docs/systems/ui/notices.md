# The notices and the combat text

This page is about the short texts that appear during play: what the player received, lost or cannot do, and what each
hit did. How a part of the interface is built is explained in [the UI](README.md).

**Source:** the code of both versions; not compared with the running games.

| | Collector's Edition | Steam version |
|---|---|---|
| Notices | [A bar](#the-bar-of-the-collectors-edition) at the bottom of the screen, one at a time | [A line of text](#the-notices-of-steam) low on the screen, one at a time, ten in the queue |
| A new level, a new spell | No notice | A line of its own near the top of the screen |
| Damage | The same bar, with the name and the health of the target | [A number](#the-combat-text-of-steam) that rises over the creature or player that the attack hit |
| Whose attacks | Those of the player only | Those of the player and those on the player |
| Misses, dodges, parries, blocks | Nothing | A word over the target, for the player's attacks only |
| Healing | Nothing | A number over the player |
| Colours | Those of the font, the same for every notice | By the font: each kind has its own |

In both versions nothing here answers to a click or a key, and a saved game keeps none of it.

Numbers in brackets after a text are those of `D6STRING.DAT`. Positions of the Collector's
Edition are in pixels of a screen of 600 lines, and W is the width of that screen. Those of
Steam are in [the layout](drawing.md#size-on-the-screen) of 1,280 × 1,024, where a text
stands on the line that is given.

## The bar of the Collector's Edition

One bar shows the notices, the damage and [the name of the target](#what-else-uses-the-bar). The bar is 21 pixels high,
its top is at 571, and its middle is at W / 2. It does not move or fade.

### What is shown, and for how long

The bar holds one text that it shows and one text that waits.

| What comes | Shown for | When the bar shows something already |
|---|---|---|
| A notice (`005380d0`) | 1,500 ms | The notice replaces the text on the bar at once, and the text that waits is dropped |
| A notice that waits: experience, theft, a lost attribute | 1,500 ms | It waits until the text on the bar is over. A text that waited before is dropped |
| Damage (`00538160`) | 1,000 ms | The damage replaces the text on the bar at once. The text that waits stays |

The bar is drawn last in the scene (`00538290`, from `00442b90`), so before the status bar, the compass and any page.
The loop of the pages draws the scene first too (`004dbb40`), so a page covers the bar, and the time of a text runs on
meanwhile.

### What else uses the bar

In each frame the bar first shows a notice or the damage. Only when it shows neither does it show [the name of what the
use key would take](hud.md#the-name-of-what-is-ahead), drawn like a notice (`00439b60`, by a mark at `0077b4b8`). The
name of a passage has the white font of slot 11, and its bar is at least 220 wide (`004e6900`).

### A notice

The text of a notice is in capitals (only the letters of ASCII change), in the font of slot 13 (`004e6aa0`). With w for
the width of the text in pixels, the bar is b = w + 32 wide, and at least 140.
13. With w for its width in pixels, the bar is b = w + 32 wide, 140 at least.

| Piece | Source | Place |
|---|---|---|
| Left half | `interface/HitDamageBarV2.bmp`, 220 × 21, the first b / 2 columns | From W / 2 − b / 2 |
| Right half | The same file, the last b / 2 columns | From W / 2 |
| Text | Slot 13 | Centred on W / 2, top at 576 |

Pure green shows nothing in the art. A bar of 220 is the file as it is. **A half is no longer than the file**: on a bar
of more than 440, the left half ends before the middle, and the text goes past the end of the right half.

### Damage

For damage, the bar shows whom the player hit, how much damage was done, and what is left of the target's hit points
(`004e6c40`). Positions are from the left end of the bar and from its top at 571. The whole bar is n + h + 25 wide and
centred on W / 2.

| Piece | Source | Place |
|---|---|---|
| Left end | `interface/HitDamageBarV2.bmp`, the first n + 21 columns | 0, 0 |
| Right end | The same file, the last h + 4 columns | n + 21, 0 |
| Divider | `interface/HitDamage_DIVIDER.bmp`, 9 × 17, every pixel | n + 12, 2 |
| Health | `interface/HitDamageGREEN.bmp`, `HitDamageGOLD.bmp` or `HitDamageRED.bmp`, 88 × 11, the first f columns; pure green shows nothing | n + 20, 5 |
| Name | Slot 13, in capitals, cut to 150 pixels | 10, 5 |
| Number or word | Slot 11 | Centred on n + 20 + h / 2, top at 5; a word is 3 further left. Never left of n + 20 |

- **n** is the width of the name.
- **h** is the room for the health. With m for the maximum hit points, h is m / 4 + 25 up to 100 hit points and m / 10 +
  50 above that, and 88 at the most. It grows to the width of the number + 4 when that is more.
- **f** is h, as it was before it grew, × hit points left / m, and at least 1 while the target lives. Nothing is drawn
  for 0.
- **The colour** of the health is red below m / 5 hit points, gold below m / 2, else green.
- **The text** is CRITICAL (5179) for [a killing blow](../combat/damage.md#the-killing-blow), else DIES
  (5180) when no hit points are left, else the damage.

The damage shown is that of the attack, also when the target had fewer hit points left. The hit points left are read
after everything that the hit did, including the killing blow. Only what the player does itself is shown here
(`004ac0c0`, `004ac060`):

| Hit | Where |
|---|---|
| Melee | `00426d60`, at `0042873b` |
| Missile | `00428ba0`, at `00429828` |
| Spell on one target, and each tick of a stream | `0041cf30`, at `0041d24e` |
| Spell on an area, for each target: only the last target is seen | `0041d300`, at `0041d6c3` |
| [Spitting Shield](../statuses.md) of the player, on the creature that it blocks | `00426d60`, at `004283f6` |

A miss, a parry, a block, damage to the player and healing show nothing. Damage that nobody deals shows nothing either:
burning, poison, traps, falls, and the burst of an item that is picked up.

### What gives a notice

| What happened | Text | Waits | Where |
|---|---|---|---|
| An item received: picked up, bought, from an event, from an NPC, or a key that a switch gives back | `%s ACQUIRED` (5008), [the name](item-description.md#the-name) as the pack shows it, without the amount | No | `004a9140`, from `0042a810`, `004c7ee0`, `004575d0`, `004caed0`, `00454d50` |
| Gold received as an item | `+%d Gold (%d)` (5007), the amount and what the player has now | No | The same |
| The pack is full, at 256 entries, and the item lies beside the player | INVENTORY FULL (5009) | No | The same |
| A piece of gear that the player carries already is thrown away, because 18 such duplicates are set aside and each is worth more. When it takes the place of one of them, only ACQUIRED shows | `%s DISCARDED` (5006) | No | The same, by `0044be20` and `0044c3c0` |
| Experience, all of one frame together | `%d EXP EARNED` (5005) | Yes | `004a7b60`, from `0049b4b0` |
| A creature stole gold | `%s STEALS GOLD` (5192), the name of the creature, whole in capitals | Yes | `0042ad90` |
| The player came back from death without the item for it, and lost an attribute | `%s LOST : %d` (5178) | Yes | `00419890` |
| A switch asks for an item that the player does not carry | ITEM REQUIRED (5000) | No | `00454ba0`, `00443640` for the prop of the moon bridge |
| A switch took the item that it asks for | `USING %s` (5001) | No | `00454ba0` |
| [The Moon Bridge](../moon-bridge.md#the-departure): the bridge that the player arrives at (5068), a bridge that the player does not know (5069), a bridge that is blocked (5070). In a network game only: a bridge in use (5010), a party that is not all at the bridge (5153) | 5010, 5068 to 5070, 5153 | No | `004ea740`, `004ad010` |
| A key that locks the height of the camera | 3021, with ON (3022) or OFF (3023) | No | `00415910` |
| Multiplayer only: what the players say, three lines at the bottom left, 3,000 ms each | | | `0044cd10`, `0044cca0` |

A new level gives no notice.

## The notices of Steam

All the notices and the combat text are drawn by `0056ab10`. They are the last thing drawn in the scene (`00451a40`), so
every window covers them. There are three lists, which are independent of each other:

| | Everyday notices | Great notices | [Combat text](#the-combat-text-of-steam) |
|---|---|---|---|
| Added by | `0056a750`, and `0056aaf0` for a failure | `0056a7b0` | `0056a810` |
| Held at the most | 10 | 10 | 32 |
| When the list is full | The new one is dropped | The same | The same |
| Shown at a time | The oldest | The oldest | All |
| Each for | 2,000 ms, half of that while more than two are held | 3,500 ms | About 1,414 ms |
| Then nothing for | 200 ms | 500 ms | |
| Font | 28, gold; 29, red, for a failure | 27, white, a little larger | [By its kind](#what-gives-a-combat-text) |
| Place | Centred on 640, on the line at 888 | Centred on 640, on the line at 262 | Over a head |
| Anchor of the layout | Its middle | Its middle | None: it follows the scene |

The colours are those of the font atlases, and every text is drawn at a scale of 1.

**Nothing fades.** The program works out an alpha that rises over the first 500 ms and falls over the last 500 ms. But
the routine that draws a glyph makes every glyph opaque (`004612a0`), so a line appears at once and disappears at once.

### What gives a notice in Steam

| What happened | Text | Font | Where |
|---|---|---|---|
| An item received: picked up, taken from a body, bought, from an event, from an NPC, a key that a switch gives back, or a spell of a new level | `%s ACQUIRED` (5008) | 28 | `004c32a0`, from `004365b0`, `004c9300`, `004e7f00`, `0046f3f0`, `004e8950`, `00474740`, `004fd460` |
| Gold received as an item | `+%d Gold` (5007), the amount only | 28 | The same |
| The bags are full, and the item lies beside the player | INVENTORY FULL (5009) | 28 | The same |
| Experience, all of one frame together, with what the attribute Honor adds | 5005 | 28 | `004c1cd0`, from `004ad750` |
| Gold stolen | 5192 | 28 | `00436b90` |
| An attribute lost on coming back from death | 5178 | 28 | `00426de0` |
| An item that a switch asks for: missing, used | 5000, 5001 | 28 | `00469730`, and `00453920` for the prop of the moon bridge |
| [The Moon Bridge](../moon-bridge.md#the-departure), as in the Collector's Edition | 5010, 5068 to 5070, 5153 | 28 | `004c7060`, `0050c740` |
| The game was saved, by the player or by itself when the segment changes | 3042 | 28 | `0050b8a0`, `0050b690` |
| The game could not be saved | 3043 | 29 | The same |
| A skill cannot go above the level of the player | 5278 | 29 | `00453d80`, at `00455570` |
| Blocking with the shield turned on or off | A text of the program, in no file | 28 | `0041af10` |

The great notices:

| What happened | Text | Where |
|---|---|---|
| A new level: three lines for each level gained, one after the other | You Made Level (5222), bonus points (5223), skill points (5224) | `0050aa10` |
| A new spell in the spellbook: at a level, or from an item | `New Spell %s` (5245) | `004fd460`, `00453d80` at `00455a27` |

## The combat text of Steam

A combat text starts over the head of a creature or of the player, rises faster and faster, and is gone after about a
second and a half.

| | |
|---|---|
| Anchor | The feet + three quarters of the height of the collision cylinder. It follows the creature |
| Across | Centred on the anchor, on all of a wide screen. It does not move sideways |
| Height | The text stands on a line 100 × t² above the anchor, in pixels of the layout, where t is its age in seconds |
| End | At 200 pixels above the anchor, so after √2 seconds, or when the creature is no longer there |
| Size | Always 1, however far the creature is |
| Behind a wall | It is drawn all the same |
| Anchor behind the camera or off the screen | It is not drawn, and its age goes on (`00445d50`) |
| Several over one creature | Each moves on its own. Two of the same moment lie on top of each other |

In each frame the program adds age / 5 pixels a second to the height, with the age in milliseconds. This gives 100 × t²
whatever the frame rate, apart from a small remainder.

### What gives a combat text

"Over a player" and "over a creature" refer to the target. A text is shown to the player who attacks, and to the player
who is hit by a creature (`004c6270`, `004c61f0`). What creatures do to each other shows nothing. What nobody deals
shows nothing either: burning, poison, vengeance, traps, falls, drowning, and the burst of an item that is picked up.

| What happened | Text | Font | Whose attack | Where |
|---|---|---|---|---|
| Damage above 0: what is left of it after armour and [Divine Aura](../statuses.md), also when the target had fewer hit points left (`00427eb0`) | The number | 28, gold, over a creature; 29, red, over a player | The player's, and those on the player | Melee `0042b0d0`, missile `0042d9b0`, spell on one and each tick of a stream `0042ee40`, spell on an area `0042f340` |
| Damage of a critical hit, or of a killing blow; in melee also of an attack out of [sneaking](../combat/steam.md#the-chance-to-hit) | The number and `(2x)` | 27, white | The same, but no spell | `0042d306`, `0042ebfa` |
| Damage that [Spitting Shield](../statuses.md) does to the creature that it blocks | The number | As damage | The attacker is the target here | `0042cfc9` |
| A creature blocked and strikes back at once | Block (5255) | 28 | The player's | `0042d06c` |
| A worn shield let less than 1 through | The same | 28 | The player's | `0042d183`, `0042eb03` |
| Missed, dodged, parried | 5217, 5218, 5219 | 28 | The player's | `0042d7f9`, `0042eda1` |
| The player was healed by a spell, an item or a hit that steals life | `+` and the number, counted after a disease took its share and before it is cut to the maximum | 30, pale blue | | `0041f950` |
| An ability cannot be used now, or needs a target | 6800, 6801 | 29 | Over the player | `00453d80`, at `004560a3` |

Any other block is silent: a shield that [stops all of an attack](../combat/steam.md#the-damage-of-an-attack) by the
roll of its condition (`0042d0c8`) or of its rating (`0042d10b`) shows nothing. An attack that armour stops is silent
too.

A killing blow marks the number of the attack that dealt it, and adds no damage to it. A target that was killed by the
damage itself gets no mark, unless the hit was critical.

The texts of one hit are added in this order: the damage of Spitting Shield, the healing of a hit or a spell that steals
life, and the damage of the hit. What a stream gives back comes after the damage of its tick (`004300f0`).

Hit points that come back by themselves with time show nothing. Nor do hit points from a fire, a pool or an event that
heals.

## Where the versions differ

| | Collector's Edition | Steam version |
|---|---|---|
| Strings that only Steam has | | 5217 to 5219, 5222 to 5224, 5245, 5255, 5278, 6800, 6801 |
| The text for gold | Has a place for the total | Has none |
| An attack that does nothing | Says nothing | Says why: missed, dodged, parried, and for some blocks |
| Fonts | Bitmap fonts, which a Steam install has as well | Atlas fonts, which only a Steam install has |
| Art | `HitDamage*.bmp`, which a Steam install has as well | None |

So the bar can show a game of either version: it needs only the name, the damage and the hit points of the target. The
lines and the numbers of Steam can show a game of the Collector's Edition only with the fonts and the strings of a Steam
install.

**A line of a conversation is no notice.** `givegold`, `takeitem` and similar commands write what the player gets into
the conversation (1.5C `004c7a60`, steam `004e3670`; 5086 to 5100 and 5191). An item from an NPC shows there and also as
a notice, and so does experience.

## What this engine does

The role `notices` shows [what the player is told of](../inventory.md#what-this-engine-does):

- A game of the Collector's Edition has [the bar](#the-message-bar). A game of Steam can have it too, when the settings
  ask for the skin `collectors` for this role.
- A game of Steam has [the part of Steam](#the-notices-of-steam-here) with [the combat
  text](#the-combat-text-of-steam-here). With [the folders of both versions](../rulesets.md#giving-the-game-both-folders),
  a game of the Collector's Edition can have it too. It then shows only the damage that the player does, as the bar
  does.
- The plain part lists each text at the top left of the screen for 5 seconds, when the player asks for it. It shows
  nothing of the hits.

`Simulation::take_hit_reports` gives what the game would show of the hits, by the rules of its version on this page. An
`odl::simulation::HitReport` (`engine/simulation/hit_report.h`) says who hit whom, the damage, the miss, the block or
the healing, what the target has left, and whether the number is marked. `Play::take_hit_reports` passes on the reports
of the last frame, and `Ui::tell_hits` shows them.

Not as in the game: an attack out of sneaking has no mark, because it does no more damage here either.

### The message bar

`ui::MessageBar` (`engine/ui/message_bar.h`) draws [the bar of the Collector's
Edition](#the-bar-of-the-collectors-edition) at the bottom of the screen, scaled by the
height of the screen over 600. `Ui::draw` adds it first, under every other part.

- `push` takes a finished notice, or a `Damage`: the name of the target, the damage, and the hit points that are left.
  The bar works out the word or the number and the colour of the health itself.
- A notice and damage show at once, a notice for 1.5 seconds and damage for 1. A notice that waits shows after the text
  that is there. Only one notice waits: the last one that came. A notice that does not wait drops the waiting one, and
  damage does not.
- `advance` passes the time of a frame, behind a page as well.
- `add` is given [the name of what is ahead](hud.md#the-name-of-what-is-ahead-here) in each frame, and shows it while
  there is nothing else to show.

Both installs have the art, so the bar can show a game of Steam too. It then shows the damage that the player does and
no other combat text. Two things differ from the Collector's Edition:

- CRITICAL stands for a critical hit as well as for a killing blow.
- A new level shows its own line and then the last of the lines that come with it, because only one text waits.

### The notices of Steam here

`ui::SteamNotices` (`engine/ui/steam_notices.h`) shows the short texts that tell the player what happened, as the game
does (steam `0056ab10`). It is the part of Steam for the notices, and a game of Steam has it unless the settings ask for
the plain lines. It takes finished texts, each of a kind, and `advance` passes the time of a frame. The lines are those
of [the layout](drawing.md#size-on-the-screen).

| Kind | Atlas font | The text stands on | Shows for | Then nothing for |
|---|---|---|---|---|
| `Everyday` | 28, gold | The line at 888 | 2 seconds, or 1 while more than two are held | 0.2 seconds |
| `Failure` | 29, red | The same | The same | The same |
| `Great` | 27, white | The line at 262 | 3.5 seconds | 0.5 seconds |

The `Great` texts have a queue of their own, and the other two kinds share one queue. A queue shows one text at a time,
in the order in which the texts came. It holds ten, and a text that comes while the queue is full is dropped
(`0056a750`, `0056a7b0`). A text is centred on the middle of the layout and appears and disappears at once, without a
fade. One frame ends at most one text of a queue, however long the frame is, so after a long frame the waiting texts
still show.

The `Great` texts are for a new level, its two lines of points and a new spell. `Failure` is the line for a skill that
cannot go above the level of the player. Every other text that [the player is told
of](../inventory.md#what-this-engine-does) is `Everyday`. `Ui::draw` adds the notices first, under every other part,
as the game draws them at the end of its scene.

### The combat text of Steam here

`ui::SteamCombatText` (`engine/ui/steam_combat_text.h`) draws [the numbers and the words](#the-combat-text-of-steam)
that rise over the creature or player that an attack hit (steam `0056ab10`).
`Ui::add_hits` adds them first, under the notices and every other part.

- `push` takes what happened, the number of the creature or the player that the text is over, and the damage or the
  healing. The kind gives the text and its atlas font: 28, gold, over a creature; 29, red, over the player; 27, white,
  for a critical hit; 30, pale blue, for healing.
- In each frame `add` asks its caller where each creature is on the screen: three quarters of the height of its cylinder
  above its feet. A text without a position is not drawn.
- Each text moves by its own age, and is gone after the square root of 2 seconds. 32 texts are held, and a text that
  comes while there are 32 is dropped.
- All texts go when the player enters another level or loads a game, because the creatures there have the same numbers.
- A quick slot that refuses Sneak in a fight, or Charge without a target, says so over the player.

## Open points

- 1.5C: which key `00415910` answers to. It is called through a table.
- 1.5C: whether `004259e3`, which makes the damage say CRITICAL, is the killing blow that worked. This is inferred from
  what the routine does.
- Steam: whether blocking with the shield can be turned on and off in a game for one player.
- Both: whether the times stop while the game is paused.
