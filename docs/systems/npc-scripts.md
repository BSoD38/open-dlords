# NPC scripts

This page describes what the scripts of NPCs can do, and how the game runs them. [The script
format](../formats/npc-script.md) describes how a script is stored.

**Source:** the code of the Collector's Edition. Its interpreter was read and then compared with Steam case by case and
instruction by instruction, together with the way the game's own scripts use each instruction. Both versions behave the
same, except for [these differences](#differences-between-the-versions).

| | Interpreter | Evaluator | First run | Per-update driver |
|---|---|---|---|---|
| `1.5C` | `004caed0` | `004c9610` | `004cf660` | `004cf140` |
| `steam` | `004e8950` | `004e4870` | `004ecb70` | `004ec5e0` |

## How arguments name a creature

Many arguments of an instruction select an NPC or another creature:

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
| `mbits` | NPC number | 32 bits | Shared by every instance of the same NPC number. [The NPC forgets them](#what-the-world-keeps) |
| `pflag` | player character, per NPC number | 32 bits | What the player character has done with this NPC |
| standing | player character, per NPC number | i8, −100…100 | Read by `pclevel` in 1.5C only |
| `qflag` | player character | 256 × i8 | Quest progress |
| class slots | player character | 5 × i8 | A class, 0 for none, or below 0 the class whose quest is open. [Which slot holds what](character-growth.md#the-classes) |
| `wflag` | world, per region ("spoke") | 64 × 256 × i8 | |
| `globalflag` | world | 256 × i32 | |
| `wtimer` | world | 32 timers | Set in seconds, held in milliseconds. [They run in any segment](#what-the-world-keeps) |

Each NPC also has:

- its gold, and a trade switch;
- an encounter range and a goodbye range;
- a facing direction;
- the player character who provoked it;
- which player characters are "linked" to it, which means that they are taking part in the current exchange.

### What the world keeps

`mbits`, `globalflag` and `wtimer` are kept for the whole world, whichever segment is loaded. The routine that runs the
scripts in every frame of play also looks after them (`004d0d80`; Steam `004ed1c0`). Both versions do the same.

- **`mbits` are what an NPC remembers for a while.** Scripts only ever set these bits, mostly after a remark, so that
  the NPC does not make the same remark again at once. The game clears them. Every ten seconds, each creature with a
  script that is in the world forgets one of the bits 0 to 30 of its NPC number, picked at random. So several NPCs of
  one number forget that much faster, and a bit lasts some five minutes with one NPC. Bit 31 is never forgotten, and no
  script uses it. The bits of an NPC number that nobody in the loaded segment has stay as they are.
- **`wtimer` counts down in every frame of play**, in any segment, during a conversation and behind a page. `wtimer`
  gives the milliseconds that a timer has left. That is 0 for a timer that was never started or has run out. Eleven
  scripts, those of the guards, share timer 0. As script 26 has it: the guard who stops a wanted player starts the timer
  with 30 seconds, and a guard who meets that player while it runs attacks without a question. Script 123 uses timer 3.
- **`globalflag` keeps its value** until a script sets another one. Scripts 26 and 28 note in flags 1 and 3 that their
  guard has seen Aleister's letter (item 117), and scripts 27 and 38 in flags 2 and 4 that theirs has seen Davenmor's
  orders (item 130). From then on the guard lets anybody pass, with the item or without. Script 69 takes turns between
  three greetings with flag 5.

`setmbits`, `startwtimer` and `setglobalflag` do nothing for a number that is out of range. `wtimer` and `globalflag`
give 0 for such a number, and `mbits` uses the low five bits of its number.

## How a script runs

1. **First run.** When the NPC is set up, the script runs from offset 0. Scripts begin by
   testing an "initialised" flag, registering their `onact` handlers and setting ranges.
2. **Suspension.** The interpreter runs until an instruction suspends the script: showing a
   message, asking a question, `delay`, `vanish`, or reaching `end`. There is no call stack.
3. **Events.** Each NPC has a queue of actions that players have taken and that are still pending. On every update the
   driver takes them in order. For each one it selects the player character involved and enters the script:
   - an ordinary action runs the handler registered with `onact` for that action number;
   - a reply to `qa` resumes just after the question, where `onreply` picks the branch;
   - a finished message resumes where the script stopped;
   - talking with a keyword runs the `act-talk` handler with that keyword available to `talkkey`.

   `actitem` holds the item of a give, use, buy or sell action. The function `0F` gives the gold of an `act-givegold`
   action.
4. **Waits.** Each NPC also has up to 16 timed entries, with one active for each player character. `delay(n)` adds an
   entry that resumes the script after `n` milliseconds. `greet` adds an entry that enters the script again at offset 0
   on the next update. That is why scripts start with a jump to their greeting code once they are initialised.

## Who is greeted

On each update the driver goes through the player characters. It does this for an NPC that is not dormant, is not in
mode 17 and that nothing has provoked (`00493850`):

- A player character who is within the greeting range and in a clear line is **linked** and greeted: the script runs
  from the top for that character. The range is 4,096 world units until `encrange` sets another one.
- A linked player character who is farther away than the goodbye range has gone away. That range is 10,240 units until
  `byerange` sets another one. The handler of event 1 then runs, and if the script has no such handler, the link ends.
- Once `goodbye` has ended the link and nobody else is linked, the handler of event 11 runs. The player is greeted anew
  the next time they are near.

With `bflag` 0 set, the script also greets when the NPC is provoked.

While a player talks with somebody, every other creature [stands still](creature-behaviour.md#which-creatures-are-active). With
`bflag` 1 set, an NPC that a player is linked to carries on all the same.

The code also has exceptions by the number of the script:

- six scripts greet in any mode;
- ten greet without a clear line;
- six never notice that somebody has gone.

## Who can be spoken to

A player who uses an NPC raises event 12 (`act-inittalk`): the player is linked, and the handler runs. The NPC that is
spoken to is the one that is best placed ahead of the player (`00494bf0`), out of those that meet all of these:

- The NPC has a script, is not unseen, is not provoked (byte 0x179 of the record is -1), and does not have `bflag` 3
  set.
- The NPC is within 4,096 world units. An NPC with a large radius counts from that much farther away. A mimic (script
  139) has to be within 2,048, which is the distance from where a chest can be opened.
- The NPC is in a clear line. The code names ten scripts that do not need one. One of them (24) does not need it only
  while flag 1 of segment 36 is 1.

It does not matter whether the NPC is dormant.

## Who is told of an attack

When a player's attack hits a living NPC that has a script, it raises event 0 (`act-attack`) before anything is rolled
(`0041cdc0`; Steam `00421470`). The player is linked, and the handler runs.

- With `bflag` 2 set, no attack strikes the NPC (`00418600`; Steam `0041e4a0`). The NPC takes no damage, does not
  stagger and takes no target. The event is raised for every attack.
- Without `bflag` 2 the NPC takes the player as its target. The event is raised only if nothing had provoked the NPC.
  From then on the player is the one who provoked it, until `passive`. This also applies to an NPC that `vulnerable`
  protects from damage.

The code of an attack also names [five NPCs](combat/immunities.md) that it treats apart.

The handler is all that an NPC with `bflag` 2 does about an attack. The handler of the messenger of the opening has him
say that he means no harm.

## What a script puts on its NPC

A creature has ten places for items, and each item in them is either put on or only carried. `equipitem` with a
non-zero number puts an item on:

- If the NPC has the item in one of its places, that item is put on. Nothing happens when it is put on already.
- Otherwise the game makes the item in the first free place, with its charges, and puts it on. Nothing happens when
  no place is free.

`equipitem` with 0 takes the item off. The NPC keeps it in its place and carries it.

After either, the game dresses the NPC anew from its ten places, in their order, as it does when a creature is made:

- A weapon is in the hand that the [record of the monster](../formats/tables/data-tables.md#monsters-d6monsdat) names
  for it, and in the right hand when the record does not name it. Of two weapons for one hand, the one in the later
  place is the weapon that the NPC fights with.
- A shield counts with its rating.
- An item that is [shown on its bearer](../formats/tables/item-table.md#flags) is attached: a weapon to the hand, a
  gem to socket 20.
- Item 936 is not shown. While an NPC has it on, the game gives its face another texture. Script 50 does that.

When the NPC dies, what is attached to it falls, and so does what it only carries, by the rules for [what the dead
leave](treasure.md#what-the-dead-leave).

The scripts of the game use it like this:

- Script 102 puts on items 215, the Rod of Divinity, and 305, a shield, as it starts.
- Script 104 puts on item 77, a weapon, while its NPC has a foe, and takes it off when there is none.
- Script 42 gives each of four chessmen one of the stones 205, 207, 208 and 211, by its instance. The stone falls when
  the chessman dies.
- Other scripts put a weapon on to fight another NPC and take it off afterwards.

Both versions do the same (`0047ee90`, `0047ef60` and `0047e580`; Steam `00499d00`, `00499e80`).

## Host and clients

Scripts run on one machine. Where an instruction affects what a particular player sees, the interpreter checks whose
character it is. For the local player it acts directly. Otherwise it sends a small network message to the player who
owns the character. This was seen for `showquest`, `maptag`, `heraldry`, `talkmode`, `killmsgq` and the end of a
conversation, and is expected for messages and trade.

## Units

- Angles: 1024 to a full turn. `facedir(-1)` means no preferred facing.
- `findtarget` ranges are multiplied by 1024 to get world units.
- `teleport` and `setdest` coordinates are in tenths of 1024 world units: one step is 102.4 world units.
- `encrange` and `byerange` are in world units.
- `delay` counts in the unit of the driver's frame time. It is taken to be milliseconds, because timers are set as
  seconds × 1000.

## Instructions

### Flow and events

| Keyword | Effect |
|---|---|
| `if`, `goto`, `onexprgoto`, `end` | See the format document |
| `onact(action) $label` | Registers the handler for an action; up to 17 actions |
| `delay(ms)` | Suspends; the script resumes after the time has passed |
| `greet` | Schedules a run from the top of the script for the current player character |
| `killlocq(who)` | Drops the pending waits of one player character. When `who` is not a player character, drops all pending waits |
| `killmsgq(who)` | Takes back what the NPC still has to say to a player character (−1 is the current one): the messages and questions in the queue, and the question that is open. For any `who` that is no slot, it does this for everybody (`004c6b40`; Steam sends it through `004c4d20`) |
| `interrupt(n)` | While it is not 0, the current player character is offered no keywords to ask this NPC about (`004c62a0`, Steam `004e77c0`). Scripts set it to 1 between the parts of a long speech and to 0 otherwise |

### Dialogue

| Keyword | Effect |
|---|---|
| `msg "text"` | Shows a dialogue message. Suspends until its [recording](audio.md#speech) has started or is found to be missing, which takes a frame or two |
| `blurbmsg "text"` | Shows a short line in [a box at the top of the screen](ui/conversation.md#the-box-of-a-remark); suspends until it [is over](audio.md#speech) |
| `newmsg`, `addmsg`, `outmsg` | Build one message from several pieces; `outmsg` adds the last piece, shows it and suspends |
| `qa "question" "reply"…` | Shows a question with up to 16 replies and suspends. A `msg` is a question without replies (`004c77d0`). The reply that the player picks is added to the dialogue as a line of their character's, `NAME: reply` with the name in capitals (`004c7c10`). If the player closes the dialogue while a question is open, the last reply is picked and then the conversation ends (`0043e300`). In Steam the first reply is picked (`0044c820`) |
| `priorityqa` | The same, queued with priority |
| `onreply $label…` | Jumps to the label matching the chosen reply. Most scripts give one label more than the question has replies |
| `talkkey "keyword"` | Tests the keyword the player used, ignoring case. A `&` ends the keyword, and whatever the player typed after that point does not matter; no shipped keyword uses this |
| `addlexiop "text"` | Adds a ready-made [topic](ui/conversation.md#what-the-window-lists) that every player can ask this NPC about, switched on. This works only for a text that is among the keywords of the script (ignoring case), and for up to 16 topics (`004c6100`) |
| `disablelexiop(who) "text"`, `enablelexiop "text"` | Switch a ready-made topic off and on again (`004c5fb0`; Steam `004e7550`). `enablelexiop` works for the current player character. `disablelexiop` works for the current player character (−1) or for everybody (−2). No script names anybody else |
| `clearlexiop` | Switches all of them off for everybody (`004c5f60`) |
| `npcaddnewkey(who)(npc) "keyword"` | Adds a keyword, marked as new, to the list the current player character knows for NPC `npc` |
| `talkmode(n)` | Non-zero puts the NPC into conversation |
| `cleardialog` | Empties the dialogue text buffers |
| `goodbye` | Ends the conversation with the current player character once the script has stopped. What is still queued for that character is dropped, their dialogue closes and the [link](#who-is-greeted) is removed (`004d0ba0`, called by `004d0d80`; Steam `004e71a0`, `004ed1c0`) |
| `showquest(q)` | Shows only quest `q`: in the player's [quest log](ui/quests.md) in the Collector's Edition (`004aa840`, `004e7ed0`), in [a popup](ui/quests.md#the-popup-of-steam) in Steam (`004c4ab0`, `00502df0`) |
| `maptag(spoke)(tag)` | Marks a place of the map as told of, with [nothing to see](#instructions-that-do-nothing) |

### Variables

| Keyword | Effect |
|---|---|
| `setflag(n)(v)`, `addflag`, `subflag` | Set, add to or subtract from `flag[n]`, n in 0–31 |
| `setbflag(n)(v)` | Sets or clears bit `n` of `bflag` |
| `settflag(n)(seconds)` | Starts timer `n` (0–3) |
| `setcflag(n)(v)`, `addcflag`, `subcflag` | The current player character's `cflag[n]`, n in 0–7 |
| `setmbits(n)(v)` | Sets or clears bit `n` (0–31) of `mbits`. Scripts only set |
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
| `giveitem(item)`, `takeitem(item)` | Gives an item to, or takes one from, the current player character. Two items are special (`004caed0`, Steam `004e8950`): instead of 332 it takes 914, and instead of 258 it takes 913, if the player carries that item. `takeitem(258)` takes the Sword of Flame, and only script 64 does that. It also switches off the ready-made topic that is the tenth keyword of the script. In the Collector's Edition that topic is the return of the sword. In the script of Steam it is "CRUSADER CLASS", so in Steam the sword can be returned again and again for 500 gold each time, until the conversation ends |
| `givegold(n)` | Gives `n` gold and deducts it from the NPC's own gold, which does not go below zero. So an NPC can give gold that it does not have. A line of the conversation names the amount (`004c7a60`, Steam `004e3670`) |
| `takegold(n)` | Takes up to `n` gold, limited by what the NPC has, and adds it to the NPC's. A line of the conversation names the amount |
| `expbonus(who)(n)` | Awards experience. A negative `who` means the current player character, 0 means every player, and a positive value means the current player's group |
| `setpcdata(who)(field)(v)` | Changes a stat of the NPC or of a player character. Field 1 changes hit points by `v` (0 gives back all that are missing), 2 maximum hit points, 3 raises attribute `v`, 4 lowers attribute `v` by 1, 5 grants heraldry `v`, 6 removes heraldry `v`, 9 raises skill `v` by one level. `who` −2 is the NPC itself, which is how scripts heal their NPC. −1, −3 and −4 are all the current player character: −1 raises an attribute by 1, −4 raises it by 5, and −3 raises it by 1 without [a line of the conversation](ui/conversation.md#what-a-line-says). Here −3 is not the target. An attribute stays between 1 and 1000, and a gain or loss that changes nothing makes no line. The scripts of the game use field 1 on the NPC itself with 0, 1 or 5, fields 3 and 4 with attribute 5 (and script 84 with the attribute that a `cflag` names), and field 5 |
| `setclass(slot)(class)` | Gives the class if the slot is empty or holds the open quest for that class. Nothing is shown or heard (`004caed0`, Steam `004e8950`). Steam also gives the ability of a class from 1 to 4, as any item is given: the player gets the usual notice, and the conversation no line |
| `questclass(slot)(class)` | Opens the quest for the class: an empty slot gets the number of the class, below 0. Nothing is shown or heard |
| `heraldry(n)` | Opens [the screen where the player picks a new heraldry](ui/new-character.md#the-choice-of-a-heraldry-in-play) and goes on at once (`004aa9a0`, `004e8380`; Steam `004c4c10`). `n`, 1 or 2 in scripts, is the rank of [the offer](character-growth.md#the-heraldries) (`004d8840`, Steam `004f4a10`) |
| `jailhouse(n)` | [Nothing](#instructions-that-do-nothing) |

### Trade and training

| Keyword | Effect |
|---|---|
| `tradeflag(n)` | Sets whether the NPC trades |
| `tradepc` | Opens the trade screen if the NPC trades |
| `cleartrainop`, `addtrainop(what)(b)(c)` | These maintain a list of up to 25 things that the NPC can train, with two numbers for each (`004c5ee0`, Steam `004e2540`). [Nothing shows it](#instructions-that-do-nothing) |
| `trainpc` | Asks for a training screen if the NPC trades. [There is none](#instructions-that-do-nothing) |

### The NPC itself

| Keyword | Effect |
|---|---|
| `setmode(n)` | Sets the behaviour mode. Only 0, 8, 9, 17 and −1 are accepted. None of them is accepted while the NPC is dormant, but an NPC that is given −1 while dormant stays where it is [once it wakes](creature-behaviour.md#waking). In mode 0 the NPC [wanders about](creature-behaviour.md#how-npcs-move), in −1, 8 and 9 it [stays where it is](creature-behaviour.md#the-modes-of-a-creature) |
| `ignore(n)` | A non-zero value makes the NPC ignore others and drops its target, so that it [notices](creature-behaviour.md#noticing) nobody |
| `passive` | Forgets who provoked it and drops its target |
| `attack` | The NPC turns hostile to the current player character |
| `fightfoe` | Takes the current player character for its target when the NPC has none, and attacks the target at once, by the routine that every attack of a creature starts with (`0042cbb0`, Steam `004389d0`). Only script 102 uses it, for [the Rod of Divinity](combat/immunities.md#shaduroth) |
| `findtarget(a)(range)` | Picks a target. `a` 0 prefers the current player, then the nearest one. A positive `a` picks the nearest creature of that kind, −1 the nearest foe and −2 whoever attacked the NPC. For 0 and for a kind (`004c9100`), the candidates are all that are within the range, alive and well, seen or not. If the NPC's current target is among them, the NPC keeps it. When nobody matches, the NPC keeps the target that it had, in or out of the range. The nearest foe (`00494f20`) is a creature that the NPC sees, that is no ally of a player character, and that either has no script or is provoked. It is picked by distance, level and facing. Looking for a foe drops a player character as the target. Values below −2 take a different path, which has not been read |
| `castspell(spell)` | Casts at the current target. The spell comes from the creature's pool, like any spell of that creature (`004caed0`) |
| `pcally(n)` | A positive `n` makes the NPC an ally of the current player character, and 0 makes it nobody's ally. A negative `n` makes the NPC [stay with](creature-behaviour.md#staying-with-another-creature) the first living creature of kind `−n` (not the nearest one) and makes it nobody's ally (`004caed0`) |
| `vulnerable(n)`, `run(n)`, `flee(n)`, `fly(n)` | Each switches one behaviour bit. `fly` makes the NPC [take off or land](creature-behaviour.md#flying); scripts 96 and 147 alone use it |
| `collide(n)` | 0 makes the NPC passable: it collides with nothing, and nothing with it. A non-zero `n` makes it solid. It is the bit that [flag `0x20`](../formats/tables/data-tables.md#the-flags-of-a-creature) of a monster's record sets when the creature is made. Nearly every use is `collide(1)`, for an NPC whose record makes it passable |
| `encrange(n)`, `byerange(n)` | Set the distance at which the NPC [greets](#who-is-greeted) a player, and the distance at which it lets the player go |
| `destnav(bsp)(nav)` | Sets the destination to a navigation point, by its id in a level counted from 1 in the segment; `nav` 0 clears it; `bsp` −1 uses the global navigation table |
| `setdest(bsp)(x)(y)(z)` | Sets the destination to a position; `bsp` −2 clears it, other negative values mean outdoors |
| `teleport(bsp)(x)(y)(z)(ground)` | Moves the NPC there at once. When the last number is not 0, it also moves the NPC down onto the ground (`00457060`) |
| `facedir(n)`, `setdir(n)` | `facedir` sets the facing that the NPC returns to, and `setdir` sets its facing now, in units of angle with 1,024 to a turn. Scripts 9, 41 and 147 use `setdir`, after a `teleport` |
| `setfade(n)` | 0 fades the NPC out until it is unseen. A non-zero value makes it unseen at once and then fades it in |
| `vanish(n)` | Removes the NPC; suspends |
| `suicide` | Kills the NPC. It makes the NPC vulnerable, ends its statuses, leaves it 1 hit point and then deals it 1,000 points of damage that nobody has done (`0041c600`, Steam `00428bb0`). So the NPC dies as by any other damage, with its voice, its fall and [what it leaves](treasure.md#what-the-dead-leave). Only script 102 uses it |
| `playanim(n)` | Plays an animation on the NPC |
| `propanimate(tag)(bsp)(anim)` | Has a prop play one of the [eight actions](prop-animation.md#actions) (`0053c930`, Steam `0056fb50`). The prop is the object `bsp × 100000 + tag`, [as an event names it](../formats/tables/scene-tables.md#values-the-tables-share): `tag` is the number of the prop's record among the objects of its level and `bsp` the slot of that level. A `bsp` of 0 means the terrain's placement with that number in segment 0, and the first level elsewhere. Nothing happens when there is no such prop or it has no model. Scripts ask for 18, 20, 22, 23 and 24, for the talking heads |
| `playefx(effect)(sound)(spell)`, `playsfx(sound)` | Play an effect or a sound at the NPC. The effect goes from the NPC's feet to three quarters of its height; no script names a spell |
| `equipitem(item)(n)` | A non-zero `n` [puts the item on the NPC](#what-a-script-puts-on-its-npc), and 0 takes it off. Nothing for an item below 1 |
| `dropitem(item)` | Drops an item on the ground |

### Instructions that do nothing

Three things that scripts ask for lead nowhere in the Collector's Edition:

- **Training.** Fourteen scripts fill the list, each with 1002, 1006, 1008, 1011 and 1013 and with numbers that look
  like a price of 100 to 200 and a limit of 10, and then ask for the screen. The player is set to activity 58, and the
  loop that opens the screens sets the activity back to the conversation at once (`00444e20`). The list goes into saved
  games and to the other players, and nothing else reads it. Steam sets activity 12 (`004c4450`), and it is not known
  whether anything tests for it.
- **The jail.** Eleven scripts, those of guards, say "To jail with you" or the like and follow it with `jailhouse(1)`.
  The main loop finds the number set, calls a routine that is empty and sets the number back to 0 (`00444800`,
  `004ad530`; Steam `0044c480`). All that happens is what the script does itself.
- **The marks of the map.** A table (`00613be0`, Steam `00757a58`) has ten places of the city, segment 40, with the name
  of each place and the pixel of the map it is at. `maptag` sets two bits of a place, known and told of (`00461180`,
  Steam `00477570`). In the Collector's Edition, coming within 32 pixels of a place sets the first bit and clears the
  second (`00461410`). Neither version reads the names or draws a mark.

## Expression functions

| Name | Result |
|---|---|
| `flag(n)`, `bflag(n)`, `tflag(n)`, `cflag(n)`, `mbits(n)` | The variable or bit of that name |
| `pflag(n)` | The current player character's bit for this NPC |
| `npcpflag(npc)(n)` | The current player character's bit for another NPC |
| `qflag(who)(q)` | A quest value |
| `partyqflag(q)(v)` | With `v` 0, the result is 1 when no player character has started quest `q`. With any other `v`, it is 1 when any player's value equals `v` |
| `wflag(spoke)(n)`, `globalflag(n)`, `wtimer(n)` | World state. `wtimer` gives [the milliseconds left](#what-the-world-keeps) |
| `random(n)` | A random number from 0 to `n` − 1 |
| `gender(who)`, `race(who)` | The gender or race of an NPC |
| `class(slot)` | What the current player character has in a slot, 0–4: the class, 0 for none, or below 0 the class whose quest is open. 0 for any other slot (`004c9610`, Steam `004e4870`) |
| `qclass(slot)` | The class whose quest is open in that slot, as a number above 0, or 0 |
| `checkclass(slotA)(slotB)(class)` | 1 when the current player character may take the class. In 1.5C, one of the two slots has to be empty, all six attributes have to meet the class minimums and the skill requirements of the class have to be met. The attributes count with what the gear adds. In Steam, only one of the two slots has to be empty, and the class is not looked at. A slot with an open quest is not empty |
| `pclevel` | 1.5C: the current player character's standing with this NPC, −100…100. Only instructions `0x1E` and `0x1F`, which no shipped script uses, and a message of the network change it, so it stays 0 (`004c9610`). Steam: the current player character's level (`004e4d49`) |
| `gold(who)` | Gold of the NPC (−2), of a player character (−1, 0–7), or of the target when that is a player character (−3); 0 for any other creature |
| `hpnts(who)` | Current hit points of [whom](#how-arguments-name-a-creature) `who` names |
| `haveitem(item)`, `partyhaveitem(item)` | Whether the current player character, or anyone taking part, has the item |
| `inventory(n)` | With `n` below 1, how much the NPC stocks. Otherwise, whether it stocks item `n` |
| `actitem` | The item of the action being handled |
| `mymode`, `myinstance` | The NPC's behaviour mode, and its instance number: the second option of the [record that places it](../formats/level.md#objects-bol) |
| `mytarget` | −1 without a target, 0 when the target is a player, otherwise the kind of creature targeted |
| `targetrange`, `pcrange` | Distance to the target, or to the current player character; 1000 when there is none |
| `atdest(range)` | 1 when the NPC is within `range` world units of its destination, as seen from above |
| `pclink(who)` | 1 when that player character is linked to the NPC and able to act; −1 asks about anyone |
| `incombat(who)` | 1 while that player character is [in combat](#differences-between-the-versions): for a time after an attack, a missile or a spell between the player and a creature. −1 asks about the current player. The 17 scripts that use it all ask `incombat(-1)`, and look for a target of their own while it is 1 |
| `isally` | 1 when the NPC is allied with a player |
| `pcinbsp(n)` | 1 when a player character is inside level `n`: within the level's footprint, with the levels of the segment counted from 1 (`00417580`, Steam `0041d2f0`). Script 49 keeps its creature idle with it until a player enters the creature's level |
| `fleenav(who)` | A navigation point leading away from that NPC, or −1 |
| `hellorder(n)`, `hellguess(c)(d)`, `hellcompare(a)(b)`, `hellvalue(c)(pos)` | The four functions of [the riddle of script 84](#the-riddle-of-script-84) |

### The riddle of script 84

Voraatus, the NPC of script 84 in the Tomb of Souls (segment 48), gives item 313 to a player who names five tortures in
the order that he has drawn. Four functions exist for this riddle alone. They keep numbers as decimal digits in the
`cflag` values that the NPC has for the player character. Both versions have the same four functions (`004c9610`, Steam
`004e4870`) and the same script.

1. The player asks about the topic of the bargain and says yes twice. The script then draws the order:
   `setcflag(4) hellorder(5)`.
2. The script asks five questions, each with the same five replies. The replies stand for the digits 1 to 5. The script
   adds each answer to `cflag` 5 with `hellguess`, and repeats what the player has named so far with `hellvalue`.
3. After the fifth answer, `hellcompare(4)(5)` counts the answers that are out of their place.
   - With none out of place, the script gives item 313, unless a player already has that item. The script sets its
     `flag` 11, and gives no second item.
   - Otherwise the script says how many answers were right. The player loses one attribute point for each answer out
     of place. Each point comes off Strength, Intellect, Dexterity, Agility or Vitality, picked at random, and the
     script says which (`random(5)`, `setpcdata(-3)(4)`). Then the script asks the five questions again. The order
     stays the same, so the player finds it by trying.
4. A player who asks about the bargain again and says yes twice gets a new order.

| Function | Result |
|---|---|
| `hellorder(n)` | A number of `n` decimal digits: each of the digits 1 to `n` once, in a random order. The digit that is drawn first is in the ones' place. 0 for an `n` below 1 |
| `hellguess(c)(d)` | `d` × 10 to the power of `cflag` `c`. `cflag` `c` counts the answers from 0, so this puts the digit `d` at the place of the answer |
| `hellcompare(a)(b)` | How many decimal digits of `cflag` `a` differ from the digit of `cflag` `b` at the same place. Only the digits of `cflag` `a` are gone through |
| `hellvalue(c)(pos)` | The decimal digit of `cflag` `c` at place `pos`. Place 1 is the ones' place |

The order and the answers are `cflag` values. So they belong to the NPC and to one player character, and a saved game
holds them with [the rest of the script's state](#what-a-saved-game-stores). A player may name one torture more than
once.

## Differences between the versions

These differences come from comparing the interpreter, the evaluator and the per-update driver of both executables, and
the routines behind the instructions for messages, screens, props and the end of a conversation. The routines that hand
over items, experience, damage and spells are shared with the rest of the game. Their differences are described with
[growth](character-growth.md), [combat](combat/README.md) and [spells](spells.md).

These rules differ, and a reimplementation has to switch them with the rule set:

| | 1.5C | Steam |
|---|---|---|
| `pclevel` | Standing with this NPC; no 1.5C script uses it | Character level. Twelve Steam scripts use it to require level 10 or 20 before a class quest |
| `checkclass` | Free slot, attribute minimums and skill requirements | Free slot only; the level test above takes the place of the other requirements |
| `setclass` with class 1–4 | Sets the class | Also gives item 952 (Charge), 953 (Flash), 954 (Divine Aura) or 955 (Sneak), which exist only in the Steam item list |
| `incombat` | 1 for 20 seconds after the player and a creature have fought (the timer at `0315e5a0`) | 1 for 5 seconds (`03412360`) |

Both versions start that timer in the same three places, for the player of the pair: when a strike meets somebody
(`00426d60`, Steam `0042b0d0`), when a missile does (`00428ba0`, Steam `0042d9b0`), and when a spell is cast at somebody
(`00422e30`, Steam `00433a50`). A strike and a cast start it before anything is rolled. So does a missile in Steam. In
the Collector's Edition a missile starts it after its first roll, so a missile that the parry of its target stops
starts nothing.

The timer belongs to the player, and `incombat` is not all that reads it:

| | Reads the timer |
|---|---|
| Collector's Edition | [The rest](statuses.md#resting), which it ends (`004e8bd0`). Nothing else |
| Steam | [The healing by itself](statuses.md#healing-by-itself), which it stops (`00447db0`). [The mana](spells.md#learning-mana-and-cooldowns), which comes back a fifth as fast (`00444e80`). Sneak, which cannot begin (`004f9ed0` for its quick slot, `00433a50`). The messages of a network game carry it |

So 20 seconds is how long a script and the rest take a player of the Collector's Edition to be fighting. Healing
there goes on during a fight, and it has no mana and no Sneak. The music of a fight has [a timer of its
own](audio.md#music) in Steam.

Smaller differences:

- `destnav` with level −1 and a non-zero navigation point uses a global table in 1.5C and does nothing in Steam. The
  only shipped use is `destnav(-1)(0)`, which clears the destination in both.
- `goodbye` in 1.5C records the player character when any player who shares an unidentified grouping byte with that
  character is linked to the NPC. In Steam it does so only when that player is linked.
- In Steam, `setpcdata` field 2 also caps maximum hit points at 65535.
- In Steam, `setfade` that fades in starts from how far a creature of kind 147 has faded, and not from unseen
  (`004ebaf7`; 1.5C `004ce542`).
- The Steam driver has a hardcoded case for buying from NPCs 50 and 51, and it links the player character to the NPC on
  every `act-inittalk`.
- Records are larger on Steam: 1764 bytes per creature against 1224, 47806 per player
  character against 32916, and 48 per NPC stock entry against 20.

The scripts differ too: Steam's `NPCDATA.PAK` is about 5% larger than the Collector's Edition one.

## What a saved game stores

The Collector's Edition writes the whole state of every NPC's script (`005134e0`):

- its flags, timers and `cflag`;
- its gold and stock;
- the ranges and the facing;
- who is linked;
- which ready-made questions are off;
- the training list;
- the handlers of `onact`;
- the actions and waits in its queues.

The flags of the world, `globalflag`, `wtimer` and `mbits` are written with it (`00516dc0`). What belongs to a player
character is saved with the player.

A script therefore goes on from where it stopped, even with a `delay` half over. Steam writes the same (`00536dd0`,
`0053c540`), with its longer records of the stock. [Saved games](../formats/saved-games.md) has the layout.

## What this engine does

`odl::simulation::NpcScript` runs the script of an NPC against the player. The player's `odl::data::Character` has what
belongs to a character: the items, the quest values, and for each NPC number the `pflag` bits and the topics learned. A
player without a `Character` has none of these, and nothing is kept of them.

- `msg` and `outmsg` hand over a line and suspend until they are told that the line has been read. The game does that at
  once. Outside `talkmode` the line is heard and not seen, unless a question follows.
- `blurbmsg` hands over a remark and suspends until it is told that the remark is over.
- The text is in UTF-8 and has no `~` marks. Each word between two marks becomes a topic that the player knows for this
  NPC.
- `cleardialog` empties the conversation, and so does `talkmode` when it begins one.
- While `talkmode` is on and `interrupt` is 0, the player is offered topics, in [the order of the
  game](ui/conversation.md#what-the-window-lists) and each with its kind: ready-made, new, or asked about. Asking about
  a topic runs `act-talk`, and ending the conversation runs `act-donetalk`. `clearlexiop` forgets the ready-made topics.
  There is no limit to the number of ready-made topics, nor to the number of topics that a player knows.
- `giveitem`, `takeitem`, `haveitem`, `partyhaveitem`, `setqflag`, `qflag`, `partyqflag`,
  `setpflag`, `partysetpflag`, `pflag`, `setnpcpflag`, `npcpflag`, `npcaddnewkey`, `gender`,
  `race` and `class` read and write that sheet. `showquest` says which quest to show.
- `heraldry` writes its offer into that sheet too, where it stays until [the player has
  chosen](ui/new-character.md#the-heraldry-in-play).
- `questclass` and `setclass` write [the classes](character-growth.md#how-an-npc-gives-a-class) of that sheet, and
  `qclass` reads them. `checkclass` goes by the version in play (`rules::Growth::can_take_class`), and so does the
  ability that comes with a class in Steam: the player is told of it as of any other item, and it goes into the book.
  `pclevel` is the player's level in Steam. In the Collector's Edition it is 0, because the engine does not keep the
  standing.
- `setfade` makes the NPC unseen or seen at once. While it is unseen, it is not drawn, is in nobody's way and cannot be
  spoken to.
- `dropitem` puts the item beside the NPC, in the same way as [what the dead drop](treasure.md#what-the-dead-leave).
  Script 46 uses this to drop the five stones that open segment 45, one after the other.
- `equipitem` puts the item on the NPC and takes it off. What has a model is drawn in its socket, a weapon is the weapon
  that the NPC strikes with, a weapon that shoots magic is what it shoots with, and a shield counts with its rating.
  The item falls with the rest when the NPC dies. The models and animations for everything that the script of an NPC
  can put on are loaded when the NPC is, so that nothing is loaded in play. A [saved game](../formats/engine-saves.md)
  has what the script has put on.
- `collide` makes the NPC solid or passable, and a saved game keeps which. `setdir` turns the NPC at once.
- `suicide` kills the NPC, as in the game. `fightfoe` has the NPC of script 102 [show the effect of the
  Rod](combat/immunities.md#what-this-engine-does) at once.
- `incombat` goes by the version in play: 20 seconds after the player has last fought in the Collector's Edition, 5
  seconds in the Steam version. `PlayerCharacter` counts both times. Each starts as its version starts it, so a missile
  that the parry stops starts only the 5 seconds. What else reads the 5 seconds is of Steam: the mana, Sneak, and the
  healing by [the rules of Steam](rulesets.md), also in a game of the Collector's Edition.
- `teleport` puts the NPC elsewhere in the level, and `playefx` shows the effect on it. Bosses move from place to place
  that way, and the [chessmen](event-instructions.md#the-chessmen) come to their board. No NPC goes to another level of
  the segment yet.
- An attack of the player's [tells the NPC](#who-is-told-of-an-attack), and does nothing else to an NPC with `bflag` 2.
- `setmbits`, `mbits`, `startwtimer`, `wtimer`, `setglobalflag` and `globalflag` keep [what belongs to the
  world](#what-the-world-keeps) beside the state flags (`WorldFlags::script_state`).
  - A [saved game](../formats/engine-saves.md) holds it, and it is taken from a saved game of the original.
  - The timers count down with each step of the scene that is played. So they stand still [behind a
    page](ui/message-box.md#pausing-in-this-engine), where those of the game go on.
  - Every NPC with a script forgets one of its bits after each ten seconds of its own, and not all of them in the same
    frame. An NPC that is dead or on another level of the segment forgets nothing.

- `qa` and `priorityqa` hand over the question as a line, together with its replies. The script is suspended until the
  player has picked a reply; reading on is not an answer. The picked reply becomes a line of the player's, as a topic
  that the player asks about does, and `onreply` goes by it. Leaving the conversation picks the last reply first, or [by
  the rules of Steam](rulesets.md) the first one.
- `givegold` and `takegold` move gold between the player's sheet and the NPC, which starts with the gold of its
  [record](../formats/tables/data-tables.md#npcs-d6npcdat). `gold` reads either of the two. Gold and items that are given or
  taken make [lines of the conversation](ui/conversation.md#what-a-line-says). The player is also told of an item that
  it gets, as of [any other item](inventory.md#what-this-engine-does).
- `expbonus` gives the player experience in the same way as a [kill](character-growth.md) does, whoever the bonus is
  for, unless the player is dead. It makes a line of the conversation too.
- `setpcdata` does what the scripts of the game use it for. On the NPC itself (−2), field 1 gives hit points back: all
  that are missing for 0, else that many. On the player (−1, −3, −4 or 0), fields 3 and 4 change an attribute and field
  5 gives a heraldry, each with its line of the conversation where the game has one. Fields 2, 6, 9 and 10, a loss of
  hit points and the hit points of a player do nothing.
- `findtarget` with a kind or −1, `mytarget`, `targetrange`, `hpnts`, `pcally` and `isally` see the other creatures of
  the level.
  - An NPC whose script has it target a creature leaves the player alone and goes after [that
    creature](creature-behaviour.md#creatures-fighting-each-other). It fights that creature once something has provoked it.
  - An NPC that `pcally` makes an ally leaves the player alone too.
  - The nearest foe is the nearest provoked creature in sight that is no ally: level and facing are not weighed.
  - An NPC that `pcally` makes stay with a creature [follows
    it](creature-behaviour.md#staying-with-another-creature).
- `propanimate` has a prop of the NPC's segment that can be turned on do the action: a talking head turns on, talks
  and turns off. The simulation carries it out (`ActiveProp::act`). A saved game does not keep what the head plays: after
  a load the head is off until the script names it again. The game does not save it either.
- `pcinbsp(n)` is 1 when `n` is the level that the player is in. That is the only level that the simulation runs, so
  the player's position is not held against the footprint of any other level.
- `hellorder`, `hellguess`, `hellcompare` and `hellvalue` give what they give in the game, so [the riddle of script
  84](#the-riddle-of-script-84) has one right answer. The order is drawn with the engine's own random numbers. The
  `cflag` values that hold the riddle are part of the script's state, which a saved game keeps.

The game shows the lines, the replies and the topics in [a window](../playing.md#the-windows).

`takeitem` takes the item that it names and no other item in its place. As in the game, `playsfx` follows
the NPC, and the sound of `playefx` is at the place that its effect goes to (`004caed0`). How far a script has come is
kept with [what became of its segment](../formats/engine-saves.md#what-became-of-a-segment).

### Not as in the game

- An item that `equipitem` takes off is gone. In the game the NPC still carries it, and it falls when the NPC dies.
- `equipitem` cannot take off an item that the NPC has from the record of its monster, and a weapon that it puts on is
  always in the right hand. The weapon in hand is the one that was put on last, not the one in the later place.
- Item 936 does not change the face of its bearer, so the NPC of script 50 looks the same after it.
- A shield that a script puts on never wears. A weapon that shoots magic stays what the NPC shoots with after the
  script has taken it off.
- `fightfoe` attacks at once only with a weapon that shoots magic. An NPC with another weapon attacks when it is its
  turn to, as after `findtarget`.

No script of the game shows any of these but the face.

### What the interpreter does not know yet

The interpreter skips an instruction that it does not know, and a function that it does not know gives 0. The game
program says so on the standard error output, once for each script and keyword:

```
open-dlords: script 14 uses tradepc, which the engine does not do yet
```

These are left, each with the number of scripts that use it:

| | Instructions | Functions |
|---|---|---|
| Trade | `tradepc` (17) | `actitem` (17), `inventory` (17) |

A test runs every instruction of every script of both versions and holds this list
(`tests/simulation_npc_script_test.cpp`).

Nothing is reported for [what does nothing in the game](#instructions-that-do-nothing): `addtrainop`, `cleartrainop`,
`trainpc`, `jailhouse` and `maptag`. `tradeflag` is not reported either, although the engine does not keep it: every
script sets it, and only `tradepc` asks for it. `fleenav` always gives −1.

## Open points

- Whether the routines for items, experience, damage and spells differ between the versions.
- What the 31 opcodes and 17 functions that no shipped script uses do. They are deferred until modding work needs them.
