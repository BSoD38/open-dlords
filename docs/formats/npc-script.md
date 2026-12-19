# NPC script bytecode

The bytecode slots of [`NPCDATA.PAK`](text-and-scripts.md#npc-pak). Reader:
`disassemble_npc_script` in `libs/formats`; `dltool npcdis` prints a script next to its
source listing.

The encoding below decodes every script of all nine paks of both releases from the first
byte to the last, with every jump target and every source-line offset landing on an
instruction boundary.

## Where it comes from

| | Interpreter | Expression evaluator |
|---|---|---|
| `dvd` | `004caed0` | `004c9610` |
| `steam` | `004e8950` | `004e4870` |

Both interpreters accept the same 120 opcodes (`01`–`7C` except `02`, `05`, `06`, `2E`) and
the same 57 expression functions. The compiler is not part of the game.

## Execution model

- Each script is one flat code block. A jump target is a u16 offset from the start of the
  block.
- The interpreter runs instructions one after another until one suspends the script.
  `msg`, `blurbmsg`, `outmsg`, `qa`, `priorityqa`, `delay`, `vanish` and `end` always
  suspend. Other instructions may do so under conditions not examined yet.
- Every script ends with `end` (`01`) followed by one `00` byte. `end` appears nowhere else.

## Operands

| Letter | Encoding | Meaning |
|---|---|---|
| `b` | u8 | Small number |
| `w` | i16 | Number |
| `t` | u16 | Jump target |
| `m` | i16 | Index into the script's message list |
| `k` | i16 | Index into the script's keyword list |
| `c` | u8 | Comparison: 0 `=`, 1 `!` (not equal), 2 `<`, 3 `>` |
| `e` | u8 function, then one i16 per argument | Expression, see [functions](#expression-functions) |
| `v` | u8 kind, then by kind | Value: kind 0 is an i16 literal, kind 1 is an expression. Any other kind has no further bytes and reads as 0; no shipped script uses one |

Every string literal in the source becomes a message, including the option texts of the
`lexiop` instructions. Only `talkkey` refers to the keyword list.

## Control flow

**`if`** (`03`: `e c v`) compares the expression with the value. When the comparison holds,
the 3 bytes after the instruction are skipped; otherwise execution continues into them. The
compiler always puts a `goto` there that leads past the block, so `else` and `endif` produce
no code of their own beyond that `goto`. `04` is the same with the result inverted; no
shipped script uses it.

**`talkkey`** (`20`: `k`) works the same way: it compares the keyword the player chose with
the keyword text, ignoring case, and skips the following `goto` on a match.

**`goto`** (`07`: `t`) jumps.

**`onact`** (`18`: `b t`) registers the handler for a player action; it does not jump. The
action numbers are:

| # | Name | # | Name |
|---|---|---|---|
| 0 | `act-attack` | 7 | `act-givegold` |
| 1 | `act-exit` | 9 | `act-talk` |
| 2 | `act-use` | 11 | `act-alone` |
| 3 | `act-steal` | 12 | `act-inittalk` |
| 4 | `act-giveitem` | 13 | `act-donetalk` |
| 5 | `act-sellitem` | 14 | `act-donetrade` |
| 6 | `act-buyitem` | | |

The interpreter allows numbers up to 16.

**`qa`** (`09`) and **`priorityqa`** (`61`): u8 `n`, the message index of the question, then
`n` message indices of the replies offered to the player.

**`onreply`** (`0A`): u8 `n`, then `n` jump targets. Jumps to the target of the reply the
player picked.

**`onexprgoto`** (`2D`): u8 `n`, an expression, a complete `goto` instruction, then `n` jump
targets. When the expression is in `0 … n−1` it jumps to that target; otherwise the `goto`
runs.

## Instructions

Only opcodes that a shipped script uses are listed. The interpreters handle 31 more; apart
from `04`, their source keywords are unknown.

| Op | Keyword | Operands | Op | Keyword | Operands |
|---|---|---|---|---|---|
| `01` | `end` | | `4D` | `blurbmsg` | `m` |
| `03` | `if` | `e c v` | `4E` | `newmsg` | `m` |
| `07` | `goto` | `t` | `4F` | `addmsg` | `m` |
| `08` | `msg` | `m` | `50` | `outmsg` | `m` |
| `09` | `qa` | see above | `51` | `addlexiop` | `m` |
| `0A` | `onreply` | see above | `52` | `disablelexiop` | `w m` |
| `0B` | `setflag` | `w v` | `53` | `clearlexiop` | |
| `0C` | `giveitem` | `w` | `54` | `enablelexiop` | `m` |
| `0D` | `takeitem` | `w` | `55` | `addtrainop` | `w w w` |
| `0E` | `givegold` | `w` | `57` | `cleartrainop` | |
| `0F` | `takegold` | `w` | `58` | `trainpc` | |
| `14` | `attack` | | `59` | `pcally` | `w` |
| `18` | `onact` | `b t` | `5A` | `facedir` | `w` |
| `1A` | `setpflag` | `w w` | `5B` | `greet` | |
| `1B` | `setwflag` | `w w w` | `5C` | `npcaddnewkey` | `w w m` |
| `1C` | `setpcdata` | `w w v` | `5D` | `flee` | `w` |
| `20` | `talkkey` | `k` | `5E` | `playanim` | `w` |
| `21` | `delay` | `w` | `5F` | `jailhouse` | `w` |
| `22` | `vanish` | `w` | `60` | `cleardialog` | |
| `24` | `killlocq` | `w` | `61` | `priorityqa` | see above |
| `25` | `destnav` | `w v` | `62` | `startwtimer` | `w w` |
| `26` | `setmode` | `w` | `63` | `setglobalflag` | `w w` |
| `27` | `ignore` | `w` | `66` | `showquest` | `w` |
| `28` | `interrupt` | `w` | `67` | `maptag` | `w w` |
| `29` | `passive` | | `68` | `run` | `w` |
| `2A` | `castspell` | `w` | `69` | `setbflag` | `w w` |
| `2B` | `fightfoe` | | `6A` | `equipitem` | `w w` |
| `2C` | `findtarget` | `w w` | `6B` | `teleport` | `v v v v w` |
| `2D` | `onexprgoto` | see above | `6C` | `playefx` | `v v v` |
| `2F` | `addflag` | `w v` | `6D` | `playsfx` | `v` |
| `30` | `subflag` | `w v` | `6E` | `setdest` | `v v v v` |
| `33` | `killmsgq` | `w` | `6F` | `setfade` | `w` |
| `34` | `suicide` | | `70` | `dropitem` | `v` |
| `35` | `setnpcpflag` | `w w w` | `71` | `setdir` | `v` |
| `37` | `setqflag` | `w w v` | `72` | `settflag` | `w v` |
| `3A` | `tradeflag` | `w` | `73` | `setcflag` | `w v` |
| `3B` | `tradepc` | | `74` | `addcflag` | `w v` |
| `3D` | `encrange` | `w` | `75` | `subcflag` | `w v` |
| `3E` | `byerange` | `w` | `76` | `setclass` | `v w` |
| `3F` | `goodbye` | | `77` | `questclass` | `v w` |
| `40` | `partysetpflag` | `w w` | `78` | `collide` | `w` |
| `43` | `expbonus` | `w v` | `7B` | `heraldry` | `w` |
| `45` | `vulnerable` | `w` | `7C` | `fly` | `w` |
| `47` | `setmbits` | `w w` | | | |
| `48` | `talkmode` | `w` | | | |
| `4C` | `propanimate` | `w w w` | | | |

What each instruction does to the game is not documented yet; that is the next step.

## Expression functions

The argument counts come from the evaluator. Functions without a name are never called by a
shipped script.

| Fn | Name | Args | Fn | Name | Args | Fn | Name | Args |
|---|---|---|---|---|---|---|---|---|
| `00` | `flag` | 1 | `13` | `atdest` | 1 | `26` | | 2 |
| `01` | `random` | 1 | `14` | `pclink` | 1 | `27` | | 1 |
| `02` | `gender` | 1 | `15` | `mymode` | 0 | `28` | `incombat` | 1 |
| `03` | `race` | 1 | `16` | `mytarget` | 0 | `29` | `isally` | 0 |
| `04` | `class` | 1 | `17` | | 0 | `2A` | `fleenav` | 1 |
| `05` | | 1 | `18` | `targetrange` | 0 | `2B` | `wtimer` | 1 |
| `06` | | 1 | `19` | | 1 | `2C` | `globalflag` | 1 |
| `07` | | 1 | `1A` | `hpnts` | 1 | `2D` | `myinstance` | 0 |
| `08` | | 2 | `1B` | | 1 | `2E` | `pcinbsp` | 1 |
| `09` | `pflag` | 1 | `1C` | | 1 | `2F` | `pcrange` | 0 |
| `0A` | `wflag` | 2 | `1D` | | 0 | `30` | `tflag` | 1 |
| `0B` | `haveitem` | 1 | `1E` | `inventory` | 1 | `31` | `cflag` | 1 |
| `0C` | | 1 | `1F` | `partyhaveitem` | 1 | `32` | `qclass` | 1 |
| `0D` | `gold` | 1 | `20` | `npcpflag` | 2 | `33` | `checkclass` | 3 |
| `0E` | `actitem` | 0 | `21` | `qflag` | 2 | `34` | `bflag` | 1 |
| `0F` | | 0 | `22` | `partyqflag` | 2 | `35` | `hellorder` | 1 |
| `10` | | 2 | `23` | | 2 | `36` | `hellguess` | 2 |
| `11` | `pclevel` | 0 | `24` | `mbits` | 1 | `37` | `hellcompare` | 2 |
| `12` | | 1 | `25` | | 2 | `38` | `hellvalue` | 2 |

`flag(n)` reads one of the script's 32 local i16 flags.

## Source language

Seen in the [code files](text-and-scripts.md#code-file):

- One statement per line, ending with `.`. Keywords are not case-sensitive.
- Arguments are written in parentheses one after another: `setqflag(-1)(%QUEST_TOTEM)(1).`
- `%NAME` is a named constant and `$NAME` a label. Both are resolved by the compiler and
  leave no trace in the pak.
- Names such as `CLASS-SHADOWLORD`, `GENDER-MALE` or `act-talk` are built-in constants.
- A string ending in `" +` continues on the next line.
- `~word~` inside a message marks a keyword the player can ask about.
- In many arguments −1 and −2 select a character by role (for example the player talking to
  the NPC, or the NPC itself); the exact meanings are not confirmed yet.
