# NPC scripts

What the scripts of NPCs can do, and how the game runs them. How a script is stored is in [the script
format](../formats/npc-script.md).

**Source:** the code of the Collector's Edition, compared instruction by instruction with Steam, and the way the game's own scripts
use each instruction. Both versions behave the same, except for [these
differences](#differences-between-the-releases).

Everything here was read from the Collector's Edition interpreter and then compared, case by
case, with the Steam one. The two behave the same except where
[Differences between the releases](#differences-between-the-releases) says otherwise.

| | Interpreter | Evaluator | First run | Per-update driver |
|---|---|---|---|---|
| `1.5C` | `004caed0` | `004c9610` | `004cf660` | `004cf140` |
| `steam` | `004e8950` | `004e4870` | `004ecb70` | `004ec5e0` |

## Who a script talks about

Many arguments select an NPC:

| Value | Meaning |
|---|---|
| −1 | The player character the NPC is currently dealing with |
| −2 | The NPC itself |
| −3 | The NPC's current target |
| 0–7 | A player character by slot |
| 8 and up | Any other creature by its index in the world |

Not every instruction accepts every value.

## State a script can read and write

| Name | Scope | Size | Notes |
|---|---|---|---|
| `flag` | this NPC | 32 × i16 | General-purpose variables |
| `bflag` | this NPC | 32 bits | |
| `tflag` | this NPC | 4 timers | Set in seconds, held in milliseconds |
| `cflag` | this NPC, per player character | 8 × i32 | |
| `mbits` | NPC number | 32 bits | Shared by every instance of the same NPC number |
| `pflag` | player character, per NPC number | 32 bits | What this NPC has done with this NPC |
| standing | player character, per NPC number | i8, −100…100 | Read by `pclevel` in 1.5C only |
| `qflag` | player character | 256 × i8 | Quest progress |
| class slots | player character | 5 × i8 | A negative value is a class the NPC is still questing for |
| `wflag` | world, per region ("spoke") | 64 × 256 × i8 | |
| `globalflag` | world | 256 × i32 | |
| `wtimer` | world | 32 timers | Set in seconds, held in milliseconds |

Each NPC also carries its gold, a trade switch, an encounter range, a goodbye range, a facing
direction, the player character who provoked it, and which player characters are "linked" to
it (taking part in the current exchange).

## How a script runs

1. **First run.** When the NPC is set up, the script runs from offset 0. Scripts begin by
   testing an "initialised" flag, registering their `onact` handlers and setting ranges.
2. **Suspension.** The interpreter runs until an instruction suspends the script: showing a
   message, asking a question, `delay`, `vanish`, or reaching `end`. There is no call stack.
3. **Events.** Each NPC has a queue of pending player actions. On every update the driver
   takes them in order and, for each, selects the player character involved and enters the
   script:
   - an ordinary action runs the handler registered with `onact` for that action number;
   - a reply to `qa` resumes just after the question, where `onreply` picks the branch;
   - a finished message resumes where the script stopped;
   - talking with a keyword runs the `act-talk` handler with that keyword available to
     `talkkey`.
   `actitem` holds the item of a give, use, buy or sell action, and the gold of a
   `act-givegold` action is available to function `0F`.
4. **Waits.** Each NPC also has up to 16 timed entries, one active per player character.
   `delay(n)` adds one that resumes the script after `n` milliseconds. `greet` adds one that
   re-enters the script at offset 0 on the next update, which is why scripts start with a
   jump to their greeting code once initialised.

## Who is greeted

On each update the driver goes through the player characters, for an NPC that is neither
dormant nor in mode 17 and that nothing has provoked (`00493850`):

- One within the greeting range, in a clear line, is **linked** and greeted: the script runs
  from the top for them. The range is 4,096 world units until `encrange` sets another.
- One that is linked and farther away than the goodbye range, 10,240 units until `byerange`
  sets another, has gone away: the handler of event 1 runs, or without one the link ends.
- Once `goodbye` has ended the link and nobody else is linked, the handler of event 11 runs.
  The player is greeted anew the next time they are near.

`bflag` 0 has the script greet when it is provoked as well. `bflag` 1 has an NPC that a
player is linked to go on while a player talks with somebody, when every other creature
[stands still](creature-behaviour.md#who-does-anything). The code has exceptions by the
number of the script: six greet in any mode, ten without a clear line, and six never notice
that somebody has gone.

## Who can be spoken to

A player who uses an NPC raises event 12 (`act-inittalk`): the player is linked, and the
handler runs. The one who is spoken to (`00494bf0`) is the best placed ahead of the player of
those that

- have a script, are neither unseen nor provoked (byte 0x179 of the record is -1), and do not
  have `bflag` 3 set;
- are within 4,096 world units, one with a large radius from as much farther. A mimic (script
  139) has to be within 2,048, from where a chest can be opened;
- are in a clear line, but for ten scripts that the code names, one of them (24) only while flag 1
  of segment 36 is 1.

It does not matter whether the NPC is dormant.

## Who is told of an attack

An attack of a player's that meets a living NPC with a script raises event 0
(`act-attack`) before anything is rolled (`0041cdc0`; Steam `00421470`): the player is
linked, and the handler runs.

- With `bflag` 2 set, no attack strikes the NPC (`00418600`; Steam `0041e4a0`): it takes
  no damage, does not stagger and takes no target, and the event is raised for every
  attack.
- Without it the NPC takes the player for its target, and the event is raised only if
  nothing had provoked it: the player is the one who did from then on, until `passive`. This
  goes for one that `vulnerable` keeps from damage as well.

The handler is all that such an NPC does about an attack. That of the messenger of the
opening has him say that he means no harm.

## Host and clients

Scripts run on one machine. Where an instruction affects what a particular player sees, the
interpreter checks whose character it is: for the local player it acts directly, otherwise it
sends a small network message to the owning player. This was seen for `showquest`, `maptag`,
`heraldry`, `talkmode`, `killmsgq` and the end of a conversation, and is expected for messages
and trade.

## Units

- Angles: 1024 to a full turn. `facedir(-1)` means no preferred facing.
- `findtarget` ranges are multiplied by 1024 to get world units.
- `teleport` and `setdest` coordinates are in tenths of that: one step is 102.4 world units.
- `encrange` and `byerange` are in world units.
- `delay` counts in the driver's frame-time unit, taken to be milliseconds since timers are
  set as seconds × 1000.

## Instructions

### Flow and events

| Keyword | Effect |
|---|---|
| `if`, `goto`, `onexprgoto`, `end` | See the format document |
| `onact(action) $label` | Registers the handler for an action; up to 17 actions |
| `delay(ms)` | Suspends; the script resumes after the time has passed |
| `greet` | Schedules a run from the top of the script for the current player character |
| `killlocq(who)` | Drops the pending waits of one player character, or all of them when `who` is not a player character |
| `killmsgq(who)` | Takes back what the NPC still has to say to a player character, −1 for the current one, or to everybody for any `who` that is no slot: the messages and questions in the queue, and the question that is open (`004c6b40`; Steam sends it through `004c4d20`) |
| `interrupt(n)` | While it is not 0, the current player character is offered no keywords to ask this NPC about (`004c62a0`, Steam `004e77c0`). Scripts set it to 1 between the parts of a long speech and to 0 otherwise |

### Dialogue

| Keyword | Effect |
|---|---|
| `msg "text"` | Shows a dialogue message; suspends until its [recording](audio.md#speech) has started or is found missing, a frame or two |
| `blurbmsg "text"` | Shows a short line in [a box at the top of the screen](ui/conversation.md#the-box-of-a-remark); suspends until it [is over](audio.md#speech) |
| `newmsg`, `addmsg`, `outmsg` | Build one message from several pieces; `outmsg` adds the last piece, shows it and suspends |
| `qa "question" "reply"…` | Shows a question with up to 16 replies; suspends. A `msg` is a question without replies (`004c77d0`). The reply that the player picks is added to the dialogue as a line of their character's, `NAME: reply` with the name in capitals (`004c7c10`). Closing the dialogue while a question is open picks its last reply, and then ends the conversation (`0043e300`); in Steam it picks the first (`0044c820`) |
| `priorityqa` | The same, queued with priority |
| `onreply $label…` | Jumps to the label matching the chosen reply. Most scripts give one label more than the question has replies |
| `talkkey "keyword"` | Tests the keyword the player used, ignoring case. A `&` in the keyword ends it and makes the rest of what the player typed irrelevant; no shipped keyword uses this |
| `addlexiop "text"` | Adds a ready-made [topic](ui/conversation.md#what-the-window-lists) that every player can ask this NPC about, switched on. Only for a text that is among the keywords of the script, ignoring case, and up to 16 (`004c6100`) |
| `disablelexiop(who) "text"`, `enablelexiop "text"` | Switch a ready-made topic off and on again (`004c5fb0`; Steam `004e7550`): `enablelexiop` for the current player character, `disablelexiop` for them (−1) or for everybody (−2). No script names anybody else |
| `clearlexiop` | Switches all of them off for everybody (`004c5f60`) |
| `npcaddnewkey(who)(npc) "keyword"` | Adds a keyword, marked as new, to the list the current player character knows for NPC `npc` |
| `talkmode(n)` | Non-zero puts the NPC into conversation |
| `cleardialog` | Empties the dialogue text buffers |
| `goodbye` | Ends the conversation with the current player character once the script has stopped: what is still queued for them is dropped, their dialogue closes and the [link](#who-is-greeted) goes (`004d0ba0`, called by `004d0d80`; Steam `004e71a0`, `004ed1c0`) |
| `showquest(q)` | Shows quest `q` alone: in the player's [quest log](ui/quests.md) in the Collector's Edition (`004aa840`, `004e7ed0`), in [a popup](ui/quests.md#the-popup-of-steam) in Steam (`004c4ab0`, `00502df0`) |
| `maptag(spoke)(tag)` | Marks a place of the map as told of, with [nothing to see](#what-has-no-effect) |

### Variables

| Keyword | Effect |
|---|---|
| `setflag(n)(v)`, `addflag`, `subflag` | Set, add to or subtract from `flag[n]`, n in 0–31 |
| `setbflag(n)(v)` | Sets or clears bit `n` of `bflag` |
| `settflag(n)(seconds)` | Starts timer `n` (0–3) |
| `setcflag(n)(v)`, `addcflag`, `subcflag` | The current player character's `cflag[n]`, n in 0–7 |
| `setmbits(n)(v)` | Sets or clears bit `n` of `mbits` |
| `setpflag(n)(v)` | Sets or clears the current player character's `pflag` bit for this NPC |
| `partysetpflag(n)(v)` | The same for every active player character |
| `setnpcpflag(npc)(n)(v)` | The current player character's `pflag` bit for another NPC; −2 is this one |
| `setqflag(who)(q)(v)` | Sets quest value `q` (0–255); a negative `who` is the current player character |
| `setwflag(spoke)(n)(v)` | Sets a world value; `spoke` in 0–63, `n` in 0–255 |
| `setglobalflag(n)(v)` | Sets a global value, n in 0–255 |
| `startwtimer(n)(seconds)` | Starts world timer `n` (0–31) |

### The player's NPC

| Keyword | Effect |
|---|---|
| `giveitem(item)`, `takeitem(item)` | Gives an item to, or takes one from, the current player character. Two items are special (`004caed0`, Steam `004e8950`): for 332 and 258 it takes 914 and 913 if the player carries that. `takeitem(258)`, the Sword of Flame, which only script 64 takes, also switches off the ready-made topic that is the tenth keyword of the script. That is the return of the sword in the Collector's Edition. In the script of Steam it is "CRUSADER CLASS", so the sword can be returned there again and again for 500 gold each, until the conversation ends |
| `givegold(n)` | Gives `n` gold and deducts it from the NPC's own gold, not below zero: an NPC gives what it does not have. A line of the conversation names the amount (`004c7a60`, Steam `004e3670`) |
| `takegold(n)` | Takes up to `n` gold, limited by what the NPC has, and adds it to the NPC's. A line of the conversation names the amount |
| `expbonus(who)(n)` | Awards experience: negative `who` the current player character, 0 every player, positive the current player's group |
| `setpcdata(who)(field)(v)` | Changes an NPC: field 1 hit points by `v` (0 restores them fully), 2 maximum hit points, 3 raises attribute `v` by 1, 4 lowers attribute `v` by 1, 5 grants heraldry `v`, 6 removes heraldry `v`, 9 raises skill `v` by one level. `who` −2 is the NPC itself, which is how scripts heal their NPC; −4 is the current player character with attribute gains of 5 instead of 1. Scripts only ever change attribute 5 |
| `setclass(slot)(class)` | Gives the class if the slot is empty or holds that class as a pending quest. Steam also hands out an ability item for classes 1–4 |
| `questclass(slot)(class)` | Marks the class as pending in an empty slot |
| `heraldry(n)` | Opens the screen where the player picks a new heraldry (`004aa9a0`, `004e8380`; Steam `004c4c10`). `n`, 1 or 2 in scripts, is the rank of [the offer](character-growth.md#the-heraldries) (`004d8840`, Steam `004f4a10`) |
| `jailhouse(n)` | [Nothing](#what-has-no-effect) |

### Trade and training

| Keyword | Effect |
|---|---|
| `tradeflag(n)` | Sets whether the NPC trades |
| `tradepc` | Opens the trade screen if the NPC trades |
| `cleartrainop`, `addtrainop(what)(b)(c)` | Maintain a list of up to 25 things the NPC can train, with two numbers for each (`004c5ee0`, Steam `004e2540`). [Nothing shows it](#what-has-no-effect) |
| `trainpc` | Asks for a training screen if the NPC trades. [There is none](#what-has-no-effect) |

### The NPC itself

| Keyword | Effect |
|---|---|
| `setmode(n)` | Sets the behaviour mode; only 0, 8, 9, 17 and −1 are accepted, and none while the NPC is dormant, but one that is given −1 then stays where it is [once it wakes](creature-behaviour.md#waking). In mode 0 it [wanders about](creature-behaviour.md#characters), in −1, 8 and 9 it [stays where it is](creature-behaviour.md#the-modes-of-a-creature) |
| `ignore(n)` | Non-zero makes the NPC ignore others and drops its target, so that it [notices](creature-behaviour.md#noticing) nobody |
| `passive` | Forgets who provoked it and drops its target |
| `attack` | Turns hostile to the current player character |
| `fightfoe` | Picks a foe and engages |
| `findtarget(a)(range)` | Picks a target: `a` 0 prefers the current player, then the nearest one; a positive `a` the nearest creature of that kind; −1 the nearest foe; −2 whoever attacked it. For 0 and a kind (`004c9100`) the candidates are within the range, alive and well, seen or not, and a target that the NPC has it keeps when that one is among them. When nobody matches it keeps the target that it had, in or out of the range. The nearest foe (`00494f20`) is a creature that the NPC sees and that is no ally of a player character, without a script or provoked, picked by distance, level and facing; looking for one drops a player character as the target. Values below −2 take a different, unread path |
| `castspell(spell)` | Casts at the current target, from the pool of the creature as any spell of it (`004caed0`) |
| `pcally(n)` | Positive makes the NPC an ally of the current player character, 0 of nobody. Negative has it [stay with](creature-behaviour.md#staying-with-another-creature) the first living creature of kind `−n`, which is not picked by distance, and makes it nobody's ally (`004caed0`) |
| `vulnerable(n)`, `run(n)`, `flee(n)`, `fly(n)`, `collide(n)` | Switch one behaviour bit each. `fly` has the NPC [take off or land](creature-behaviour.md#flying); scripts 96 and 147 alone use it |
| `encrange(n)`, `byerange(n)` | Set the distance at which the NPC [greets](#who-is-greeted) a player and at which it lets them go |
| `destnav(bsp)(nav)` | Sets the destination to a navigation point, by its id in a level counted from 1 in the segment; `nav` 0 clears it; `bsp` −1 uses the global navigation table |
| `setdest(bsp)(x)(y)(z)` | Sets the destination to a position; `bsp` −2 clears it, other negative values mean outdoors |
| `teleport(bsp)(x)(y)(z)(ground)` | Moves the NPC there at once, and down onto the ground when the last number is not 0 (`00457060`) |
| `facedir(n)`, `setdir(n)` | Set the facing the NPC returns to, and its facing now |
| `setfade(n)` | 0 fades the NPC out until it is unseen, non-zero makes it unseen at once and fades it in |
| `vanish(n)` | Removes the NPC; suspends |
| `suicide` | Kills the NPC |
| `playanim(n)` | Plays an animation on the NPC |
| `propanimate(tag)(bsp)(anim)` | Has the prop with that tag in that level, 0 for the overworld, play one of the [eight actions](prop-animation.md#actions) (`0053c930`, Steam `0056fb50`). Scripts ask for 18, 20, 22, 23 and 24, for the talking heads |
| `playefx(effect)(sound)(spell)`, `playsfx(sound)` | Play an effect or a sound at the NPC. The effect goes from its feet to three quarters of its height; no script names a spell |
| `equipitem(item)(n)` | Non-zero equips the item on the NPC, 0 removes it |
| `dropitem(item)` | Drops an item on the ground |

### What has no effect

Three things that scripts ask for lead nowhere in the Collector's Edition:

- **Training.** Fourteen scripts fill the list, each with 1002, 1006, 1008, 1011 and 1013 and
  with numbers that look like a price of 100 to 200 and a limit of 10, and ask for the
  screen. The player is set to activity 58, and the loop that opens the screens sets that
  back to the conversation at once (`00444e20`). The list goes into saved games and to the
  other players, and nothing else reads it. The Steam release sets activity 12 (`004c4450`),
  which nothing was found to test for.
- **The jail.** Eleven scripts, those of guards, say "To jail with you" or the like and
  follow it with `jailhouse(1)`. The main loop finds the number set, calls a routine that is
  empty and sets it back to 0 (`00444800`, `004ad530`; Steam `0044c480`). What the script does
  itself is all that happens.
- **The marks of the map.** A table (`00613be0`, Steam `00757a58`) has ten places of the city,
  segment 40, with the pixel of the map each is at and its name. `maptag` sets two bits of a
  place, known and told of (`00461180`, Steam `00477570`), and in the Collector's Edition
  coming within 32 pixels of one sets the first and clears the second (`00461410`). Neither
  release reads the names or draws a mark.

## Expression functions

| Name | Result |
|---|---|
| `flag(n)`, `bflag(n)`, `tflag(n)`, `cflag(n)`, `mbits(n)` | The variable or bit of that name |
| `pflag(n)` | The current player character's bit for this NPC |
| `npcpflag(npc)(n)` | The current player character's bit for another NPC |
| `qflag(who)(q)` | A quest value |
| `partyqflag(q)(v)` | With `v` 0: 1 when no player character has started quest `q`. Otherwise 1 when any player's value equals `v` |
| `wflag(spoke)(n)`, `globalflag(n)`, `wtimer(n)` | World state |
| `random(n)` | A random number from 0 to `n` − 1 |
| `gender(who)`, `race(who)` | Of an NPC |
| `class(slot)` | The current player character's class in a slot, 0–4 |
| `qclass(slot)` | The class pending in that slot, or 0 |
| `checkclass(slotA)(slotB)(class)` | 1 when the current player character may take the class. 1.5C: one of the two slots is free, all six attributes meet the class minimums and its skill requirements are met. Steam: one of the two slots is free |
| `pclevel` | 1.5C: the current player character's standing with this NPC, −100…100. Steam: the current player character's NPC level |
| `gold(who)` | Gold of the NPC (−2), of a player character (−1, 0–7), or of the target when that is a player character (−3); 0 for any other creature |
| `hpnts(who)` | Current hit points of [whom](#who-a-script-talks-about) `who` names |
| `haveitem(item)`, `partyhaveitem(item)` | Whether the current player character, or anyone taking part, has the item |
| `inventory(n)` | With `n` below 1, how much the NPC stocks; otherwise whether it stocks item `n` |
| `actitem` | The item of the action being handled |
| `mymode`, `myinstance` | The NPC's behaviour mode, and its instance number: the second option of the [record that places it](../formats/level.md#objects-bol) |
| `mytarget` | −1 without a target, 0 when the target is a player, otherwise the kind of creature targeted |
| `targetrange`, `pcrange` | Distance to the target, or to the current player character; 1000 when there is none |
| `atdest(range)` | 1 when the NPC is within `range` world units of its destination, as seen from above |
| `pclink(who)` | 1 when that player character is linked to the NPC and able to act; −1 asks about anyone |
| `incombat(who)` | 1 when that player character is in combat |
| `isally` | 1 when the NPC is allied with a player |
| `pcinbsp(n)` | 1 when a player character is inside level `n` |
| `fleenav(who)` | A navigation point leading away from that NPC, or −1 |
| `hellorder(n)`, `hellguess(c)(d)`, `hellcompare(a)(b)`, `hellvalue(c)(pos)` | Helpers for a combination puzzle: a random ordering of the digits 1…`n`, and digit-wise operations on `cflag` values |

## Differences between the releases

Found by comparing the interpreter, the evaluator and the per-update driver of both
executables, and the routines behind the instructions for messages, screens, props and the
end of a conversation. Those that the scripts share with the rest of the game, which hand
over items, experience, damage and spells, are with [growth](character-growth.md),
[combat](combat/README.md) and [spells](spells.md).

Rules that differ, and that a reimplementation has to switch with the rule set:

| | 1.5C | Steam |
|---|---|---|
| `pclevel` | Standing with this NPC; no 1.5C script uses it | Character level. Twelve Steam scripts use it to require level 10 or 20 before a class quest |
| `checkclass` | Free slot, attribute minimums and skill requirements | Free slot only; the level test above takes the place of the other requirements |
| `setclass` with class 1–4 | Sets the class | Also gives item 952 (Charge), 953 (Flash), 954 (Divine Aura) or 955 (Sneak), which exist only in the Steam item list |

Smaller differences:

- `destnav` with level −1 and a non-zero navigation point uses a global table in 1.5C and does
  nothing on Steam. The one shipped use is `destnav(-1)(0)`, which clears the destination in
  both.
- `goodbye` in 1.5C records the player character when any player sharing an unidentified
  grouping byte with them is linked to the NPC; on Steam only when that player is.
- `setpcdata` field 2 on Steam also caps maximum hit points at 65535.
- `setfade` to fade in starts from how far a creature of kind 147 has faded, on Steam, and not
  from unseen (`004ebaf7`; 1.5C `004ce542`).
- The Steam driver has a hardcoded case for buying from NPCs 50 and 51, and links the
  player character to the NPC on every `act-inittalk`.
- Records are larger on Steam: 1764 bytes per creature against 1224, 47806 per player
  character against 32916, and 48 per NPC stock entry against 20.

The scripts differ too: Steam's `NPCDATA.PAK` is about 5% larger than the Collector's Edition one.

## What a saved game has

The Collector's Edition writes the whole state of every NPC's script (`005134e0`): its
flags, timers and `cflag`, its gold and stock, the ranges and the facing, who is linked,
which ready-made questions are off, the training list, the handlers of `onact`, and the
actions and waits in its queues. The flags of the world, `globalflag`, `wtimer` and `mbits`
are written with it (`00516dc0`). What belongs to a player character is with the player.

A script therefore goes on where it stood, with a `delay` half over. The Steam release writes
the same (`00536dd0`, `0053c540`), with its longer records of the stock.
[Saved games](../formats/saved-games.md) has the layout.

## What the code here does

`odl::simulation::NpcScript` runs the script of an NPC against the player, whose
`odl::data::Character` has what belongs to a character: the items, the quest values, and for
each NPC number the `pflag` bits and the topics learned. A player without one has nothing,
and nothing is kept of them.

- `msg` and `outmsg` hand over a line and suspend until told that it has been read, which the game
  does at once in a conversation. Outside `talkmode` it waits for the player, as its window does not
  stay open like that of the original. `blurbmsg` hands over a line for over the head and suspends
  until told that it is over. The text is in UTF-8 and without the `~` marks, and each word between
  two marks becomes a topic that the player knows for this NPC. `cleardialog` empties the
  conversation.
- While `talkmode` is on and `interrupt` is 0, the player is offered topics, in [the order of the
  game](ui/conversation.md#what-the-window-lists) and each with its kind: ready-made, new, or
  asked about. Asking runs `act-talk`, and ending the conversation runs `act-donetalk`.
  `clearlexiop` forgets the ready-made ones. There is no limit to their number, nor to that of the
  topics that a player knows.
- `giveitem`, `takeitem`, `haveitem`, `partyhaveitem`, `setqflag`, `qflag`, `partyqflag`,
  `setpflag`, `partysetpflag`, `pflag`, `setnpcpflag`, `npcpflag`, `npcaddnewkey`, `gender`,
  `race` and `class` read and write that sheet. `showquest` says which quest to show.
- `setfade` makes the NPC unseen or seen at once: it is not drawn, is in nobody's way and
  cannot be spoken to while unseen.
- `dropitem` has the item lie beside the NPC, as what [the
  dead](treasure.md#what-the-dead-leave) drop does. Script 46 drops the five stones that way
  that open segment 45, one after the other.
- `teleport` puts the NPC elsewhere in the level, and `playefx` shows the effect on it.
  Bosses go from place to place that way, and the
  [chessmen](event-instructions.md#the-chessmen) come to their board. To another level of the
  segment nobody goes yet.
- An attack of the player's [tells the NPC](#who-is-told-of-an-attack), and does nothing
  else to one with `bflag` 2.

- `qa` and `priorityqa` hand over the question as a line, and its replies. The script is
  suspended until the player has picked one: reading on is no answer. The pick becomes a line
  of the player's, as a topic does that they ask about, and `onreply` goes on by it. Leaving the
  conversation picks the last reply first.
- `givegold` and `takegold` move gold between the player's sheet and the NPC, which starts
  with the gold of its [record](../formats/tables/data-tables.md#d6npcdat), and `gold` reads
  either. Gold and items that are given or taken make [lines of the
  conversation](ui/conversation.md#what-a-line-says). The player is also told of an item that it gets
  as of [any other](inventory.md#what-the-code-here-does).
- `expbonus` gives the player experience as a [kill](character-growth.md) does, whoever it is for,
  unless they are dead. It makes a line of the conversation too.
- `findtarget` with a kind or −1, `mytarget`, `targetrange`, `hpnts`, `pcally` and `isally` see the
  other creatures of the level. An NPC whose script has it target a creature leaves the player alone
  and goes after [that creature](creature-behaviour.md#among-creatures), which it fights once
  something has provoked it. One that `pcally` makes an ally leaves the player alone too. The
  nearest foe is the nearest provoked creature in sight that is no ally: level and facing are not
  weighed. One that `pcally` has stay with a creature [follows
  it](creature-behaviour.md#staying-with-another-creature).

The game shows the lines, the replies and the topics in [a
window](../playing.md#the-windows). Still passed over: trade and training, what a script does
to the player's body and classes, `equipitem` and `incombat`. `takeitem` takes the item that it
names and no other in its place. `playsfx` follows the NPC, and the sound of `playefx` is where its
effect goes to, as in the game (`004caed0`). How far a script has come is kept with [what became of
its segment](../formats/engine-saves.md#what-became-of-a-segment).

## Not yet known

- Whether the routines for items, experience, damage and spells differ between the releases.
- The 31 opcodes and 17 functions no shipped script uses. They are deferred until modding
  work needs them.
