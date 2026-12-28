# NPC scripts: behaviour

What the NPC script VM does, worked out from the interpreters of the original executables
and from how the shipped scripts use each instruction. The byte encoding is in
[formats/npc-script.md](../formats/npc-script.md).

Entries marked **?** are inferred from the keyword and its use in scripts; the routine they
call has not been read yet. Everything else was read from the Collector's Edition interpreter and then
compared, case by case, with the Steam one. The two behave the same except where
[Differences between the releases](#differences-between-the-releases) says otherwise.

| | Interpreter | Evaluator | First run | Per-update driver |
|---|---|---|---|---|
| `1.5C` | `004caed0` | `004c9610` | `004cf660` | `004cf140` |
| `steam` | `004e8950` | `004e4870` | `004ecb70` | `004ec5e0` |

## Who a script talks about

Many arguments select a character:

| Value | Meaning |
|---|---|
| −1 | The party member the NPC is currently dealing with |
| −2 | The NPC itself |
| −3 | The NPC's current target |
| 0–7 | A party member by slot |
| 8 and up | Any other creature by its index in the world |

Not every instruction accepts every value.

## State a script can read and write

| Name | Scope | Size | Notes |
|---|---|---|---|
| `flag` | this NPC | 32 × i16 | General-purpose variables |
| `bflag` | this NPC | 32 bits | |
| `tflag` | this NPC | 4 timers | Set in seconds, held in milliseconds |
| `cflag` | this NPC, per party member | 8 × i32 | |
| `mbits` | NPC number | 32 bits | Shared by every instance of the same NPC number |
| `pflag` | party member, per NPC number | 32 bits | What this character has done with this NPC |
| standing | party member, per NPC number | i8, −100…100 | Read by `pclevel` in 1.5C only |
| `qflag` | party member | 256 × i8 | Quest progress |
| class slots | party member | 5 × i8 | A negative value is a class the character is still questing for |
| `wflag` | world, per region ("spoke") | 64 × 256 × i8 | |
| `globalflag` | world | 256 × i32 | |
| `wtimer` | world | 32 timers | Set in seconds, held in milliseconds |

Each NPC also carries its gold, a trade switch, an encounter range, a goodbye range, a facing
direction, the party member who provoked it, and which party members are "linked" to it
(taking part in the current exchange).

## How a script runs

1. **First run.** When the NPC is set up, the script runs from offset 0. Scripts begin by
   testing an "initialised" flag, registering their `onact` handlers and setting ranges.
2. **Suspension.** The interpreter runs until an instruction suspends the script: showing a
   message, asking a question, `delay`, `vanish`, or reaching `end`. There is no call stack.
3. **Events.** Each NPC has a queue of pending player actions. On every update the driver
   takes them in order and, for each, selects the party member involved and enters the script:
   - an ordinary action runs the handler registered with `onact` for that action number;
   - a reply to `qa` resumes just after the question, where `onreply` picks the branch;
   - a finished message resumes where the script stopped;
   - talking with a keyword runs the `act-talk` handler with that keyword available to
     `talkkey`.
   `actitem` holds the item of a give, use, buy or sell action, and the gold of a
   `act-givegold` action is available to function `0F`.
4. **Waits.** Each NPC also has up to 16 timed entries, one active per party member.
   `delay(n)` adds one that resumes the script after `n` milliseconds. `greet` adds one that
   re-enters the script at offset 0 on the next update, which is why scripts start with a
   jump to their greeting code once initialised.

## Who is greeted

On each update the driver goes through the members of the party, for a character that is
neither dormant nor in mode 17 and that nothing has provoked (`00493850`):

- One within the greeting range, in a clear line, is **linked** and greeted: the script runs
  from the top for them. The range is 4,096 world units until `encrange` sets another.
- One that is linked and farther away than the goodbye range, 10,240 units until `byerange`
  sets another, has gone away: the handler of event 1 runs, or without one the link ends.
- Once `goodbye` has ended the link and nobody else is linked, the handler of event 11 runs.
  The member is greeted anew the next time they are near.

`bflag` 0 has the script greet when it is provoked as well. The code has exceptions by the
number of the script: six greet in any mode, ten without a clear line, and six never notice
that somebody has gone.

## Who can be spoken to

A player who uses a character raises event 12 (`act-inittalk`): the member is linked, and the
handler runs. The one who is spoken to (`00494bf0`) is the best placed ahead of the member of
those that

- have a script, and are neither unseen nor in a conversation, nor have `bflag` 3 set;
- are within 4,096 world units, one with a large radius from as much farther. A mimic (script
  139) has to be within 2,048, from where a chest can be opened;
- are in a clear line, but for ten scripts that the code names.

It does not matter whether the character is dormant.

## Host and clients

Scripts run on one machine. Where an instruction affects what a particular player sees, the
interpreter checks who owns the party member: for the local player it acts directly, otherwise
it sends a small network message to the owning player. This was seen for `showquest`,
`maptag`, `heraldry`, `talkmode`, `killmsgq` and the end of a conversation, and is expected
for messages and trade.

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
| `greet` | Schedules a run from the top of the script for the current party member |
| `killlocq(who)` | Drops the pending waits of one party member, or all of them when `who` is not a party member |
| `killmsgq(who)` | Clears queued messages **?** |
| `interrupt(n)` | Sets a per-party-member byte on the NPC. Scripts set it to 1 between the parts of a long speech and to 0 otherwise **?** |

### Dialogue

| Keyword | Effect |
|---|---|
| `msg "text"` | Shows a dialogue message; suspends until it is dismissed |
| `blurbmsg "text"` | Shows a short overhead line; suspends |
| `newmsg`, `addmsg`, `outmsg` | Build one message from several pieces; `outmsg` adds the last piece, shows it and suspends |
| `qa "question" "reply"…` | Shows a question with up to 16 replies; suspends |
| `priorityqa` | The same, queued with priority |
| `onreply $label…` | Jumps to the label matching the chosen reply |
| `talkkey "keyword"` | Tests the keyword the player used, ignoring case. A `&` in the keyword ends it and makes the rest of what the player typed irrelevant; no shipped keyword uses this |
| `clearlexiop`, `addlexiop "text"`, `enablelexiop "text"`, `disablelexiop(who) "text"` | Maintain the list of ready-made things the player can say to this NPC |
| `npcaddnewkey(who)(npc) "keyword"` | Adds a keyword, marked as new, to the list the current party member knows for NPC `npc` |
| `talkmode(n)` | Non-zero puts the NPC into conversation |
| `cleardialog` | Empties the dialogue text buffers |
| `goodbye` | Records that the current party member has finished talking **?** |
| `showquest(q)` | Shows quest `q` to the player **?** |
| `maptag(spoke)(tag)` | Marks a place on the player's map **?** |

### Variables

| Keyword | Effect |
|---|---|
| `setflag(n)(v)`, `addflag`, `subflag` | Set, add to or subtract from `flag[n]`, n in 0–31 |
| `setbflag(n)(v)` | Sets or clears bit `n` of `bflag` |
| `settflag(n)(seconds)` | Starts timer `n` (0–3) |
| `setcflag(n)(v)`, `addcflag`, `subcflag` | The current party member's `cflag[n]`, n in 0–7 |
| `setmbits(n)(v)` | Sets or clears bit `n` of `mbits` |
| `setpflag(n)(v)` | Sets or clears the current party member's `pflag` bit for this NPC |
| `partysetpflag(n)(v)` | The same for every active party member |
| `setnpcpflag(npc)(n)(v)` | The current party member's `pflag` bit for another NPC; −2 is this one |
| `setqflag(who)(q)(v)` | Sets quest value `q` (0–255); a negative `who` is the current party member |
| `setwflag(spoke)(n)(v)` | Sets a world value; `spoke` in 0–63, `n` in 0–255 |
| `setglobalflag(n)(v)` | Sets a global value, n in 0–255 |
| `startwtimer(n)(seconds)` | Starts world timer `n` (0–31) |

### The player's character

| Keyword | Effect |
|---|---|
| `giveitem(item)`, `takeitem(item)` | Gives an item to, or takes one from, the current party member |
| `givegold(n)` | Gives `n` gold and deducts it from the NPC's own gold, not below zero |
| `takegold(n)` | Takes up to `n` gold, limited by what the character has, and adds it to the NPC's |
| `expbonus(who)(n)` | Awards experience: negative `who` the current party member, 0 the whole party, positive the current member's group |
| `setpcdata(who)(field)(v)` | Changes a character: field 1 hit points by `v` (0 restores them fully), 2 maximum hit points, 3 raises attribute `v` by 1, 4 lowers attribute `v` by 1, 5 grants heraldry `v`, 6 removes heraldry `v`, 9 raises skill `v` by one level. `who` −2 is the NPC itself, which is how scripts heal their NPC; −4 is the current party member with attribute gains of 5 instead of 1. Scripts only ever change attribute 5 |
| `setclass(slot)(class)` | Gives the class if the slot is empty or holds that class as a pending quest. Steam also hands out an ability item for classes 1–4 |
| `questclass(slot)(class)` | Marks the class as pending in an empty slot |
| `heraldry(n)` | Tells the player they may choose a new heraldry; `n` is 1 or 2 in scripts **?** |
| `jailhouse(n)` | Sets a global jail state **?** |

### Trade and training

| Keyword | Effect |
|---|---|
| `tradeflag(n)` | Sets whether the NPC trades |
| `tradepc` | Opens the trade screen if the NPC trades |
| `cleartrainop`, `addtrainop(what)(b)(c)` | Maintain the list of up to 25 things the NPC can train. `b` and `c` are stored with each entry, probably price and limit **?** |
| `trainpc` | Opens the training screen if the NPC trades |

### The NPC itself

| Keyword | Effect |
|---|---|
| `setmode(n)` | Sets the behaviour mode; only 0, 8, 9, 17 and −1 are accepted, and none while the NPC is dormant, but one that is given −1 then stays where it is [once it wakes](creature-behaviour.md#waking). In mode 0 it [strolls about](creature-behaviour.md#characters), in −1, 8 and 9 it [stays where it is](creature-behaviour.md#the-modes-of-a-creature) |
| `ignore(n)` | Non-zero makes the NPC ignore others and drops its target, so that it [notices](creature-behaviour.md#noticing) nobody |
| `passive` | Forgets who provoked it and drops its target |
| `attack` | Turns hostile to the current party member |
| `fightfoe` | Picks a foe and engages |
| `findtarget(a)(range)` | Picks a target: `a` 0 prefers the current party member, then the nearest player; a positive `a` the nearest creature of that kind; −1 the nearest foe; −2 whoever attacked it. No match clears the target. Values below −2 take a different, unread path |
| `castspell(spell)` | Casts at the current target |
| `pcally(n)` | Positive makes the NPC an ally of the current party member, 0 of nobody; negative allies it with a creature of kind `−n` if one is alive |
| `vulnerable(n)`, `run(n)`, `flee(n)`, `fly(n)`, `collide(n)` | Switch one behaviour bit each |
| `encrange(n)`, `byerange(n)` | Set the distance at which the NPC [greets](#who-is-greeted) a player and at which it lets them go |
| `destnav(bsp)(nav)` | Sets the destination to a navigation point, by its id in a level counted from 1 in the segment; `nav` 0 clears it; `bsp` −1 uses the global navigation table |
| `setdest(bsp)(x)(y)(z)` | Sets the destination to a position; `bsp` −2 clears it, other negative values mean outdoors |
| `teleport(bsp)(x)(y)(z)(facing)` | Moves the NPC there at once |
| `facedir(n)`, `setdir(n)` | Set the facing the NPC returns to, and its facing now |
| `setfade(n)` | 0 fades the NPC in, non-zero fades it out |
| `vanish(n)` | Removes the NPC; suspends |
| `suicide` | Kills the NPC |
| `playanim(n)` | Plays an animation on the NPC |
| `propanimate(tag)(bsp)(anim)` | Plays an animation on the prop with that tag in that level **?** |
| `playefx(effect)(sound)(spell)`, `playsfx(sound)` | Play an effect or a sound at the NPC |
| `equipitem(item)(n)` | Non-zero equips the item on the NPC, 0 removes it |
| `dropitem(item)` | Drops an item on the ground |

## Expression functions

| Name | Result |
|---|---|
| `flag(n)`, `bflag(n)`, `tflag(n)`, `cflag(n)`, `mbits(n)` | The variable or bit of that name |
| `pflag(n)` | The current party member's bit for this NPC |
| `npcpflag(npc)(n)` | The current party member's bit for another NPC |
| `qflag(who)(q)` | A quest value |
| `partyqflag(q)(v)` | With `v` 0: 1 when no party member has started quest `q`. Otherwise 1 when any member's value equals `v` |
| `wflag(spoke)(n)`, `globalflag(n)`, `wtimer(n)` | World state |
| `random(n)` | A random number from 0 to `n` − 1 |
| `gender(who)`, `race(who)` | Of a character |
| `class(slot)` | The current party member's class in a slot, 0–4 |
| `qclass(slot)` | The class pending in that slot, or 0 |
| `checkclass(slotA)(slotB)(class)` | 1 when the current party member may take the class. 1.5C: one of the two slots is free, all six attributes meet the class minimums and its skill requirements are met. Steam: one of the two slots is free |
| `pclevel` | 1.5C: the current party member's standing with this NPC, −100…100. Steam: the current party member's character level |
| `gold(who)` | Gold of the NPC or of a party member |
| `hpnts(who)` | Current hit points |
| `haveitem(item)`, `partyhaveitem(item)` | Whether the current party member, or anyone taking part, has the item |
| `inventory(n)` | With `n` below 1, how much the NPC stocks; otherwise whether it stocks item `n` |
| `actitem` | The item of the action being handled |
| `mymode`, `myinstance` | The NPC's behaviour mode, and its instance number: the second option of the [record that places it](../formats/level.md#objects-bol) |
| `mytarget` | −1 without a target, 0 when the target is a player, otherwise the kind of creature targeted |
| `targetrange`, `pcrange` | Distance to the target, or to the current party member; 1000 when there is none |
| `atdest(range)` | 1 when the NPC is within `range` world units of its destination, as seen from above |
| `pclink(who)` | 1 when that party member is linked to the NPC and able to act; −1 asks about anyone |
| `incombat(who)` | 1 when that party member is in combat |
| `isally` | 1 when the NPC is allied with a player |
| `pcinbsp(n)` | 1 when a party member is inside level `n` |
| `fleenav(who)` | A navigation point leading away from that character, or −1 |
| `hellorder(n)`, `hellguess(c)(d)`, `hellcompare(a)(b)`, `hellvalue(c)(pos)` | Helpers for a combination puzzle: a random ordering of the digits 1…`n`, and digit-wise operations on `cflag` values |

## Differences between the releases

Found by comparing the interpreter, the evaluator and the per-update driver of both
executables. The routines they call, such as the ones that hand over items or open the trade
screen, were not compared.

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
- `goodbye` in 1.5C records the party member when any member sharing an unidentified grouping
  byte with them is linked to the NPC; on Steam only when that member is.
- `setpcdata` field 2 on Steam also caps maximum hit points at 65535.
- `setfade` to fade out has a special case on Steam for creature kind 147.
- The Steam driver has a hardcoded case for buying from NPCs 50 and 51, and links the party
  member to the NPC on every `act-inittalk`.
- Records are larger on Steam: 1764 bytes per creature against 1224, 47806 per party member
  against 32916, and 48 per NPC stock entry against 20.

The scripts differ too: Steam's `NPCDATA.PAK` is about 5% larger than the Collector's Edition one.

## Not yet known

- The leaf routines behind the entries marked **?**.
- Whether the routines the interpreters call differ between the releases.
- Which of this state is written to save games.
- The 31 opcodes and 17 functions no shipped script uses. They are deferred until modding
  work needs them.
