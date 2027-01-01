# The conversation, and what an NPC says in passing

The window in which a player talks with an NPC, the text of what was said, and the box for what
an NPC says outside a conversation. What a script does is in [npc-scripts.md](npc-scripts.md),
the recordings are in [audio.md](audio.md#speech), and how a part becomes a part of the UI is in
[ui.md](ui.md). Everything here was read from the executables, and nothing was compared with the
running games.

| | Collector's Edition | Steam version |
|---|---|---|
| [The window](#the-window-of-the-collectors-edition) with the topics or the replies | A page at the lower right (`0043e300`, drawn by `0043de70`) | A window at the lower right (`0044ca60`, drawn by `0044c520`) |
| [What was said](#what-was-said) | A framed panel at the lower left (`0044c940`) | A dark rectangle at the lower left (`0045f8d0`) |
| [The box of a remark](#the-box-of-a-remark) | At the top middle, with the name (`0044cae0`, `004e7000`) | At the top middle, without a name (`0045fda0`, `0045fb90`) |
| Text over the head of an NPC | None | [Its name](ui-hud.md#the-marks-over-the-target), no speech |
| Portrait | None | That of [the target frame](ui-hud.md#the-target-frame-of-steam) |
| The player meanwhile | Stands still | Can walk, and walking away ends the conversation |
| A line to type a topic | None | None |
| Something to give | Only the script gives and takes | The same |

Numbers in brackets after a text are those of `D6STRING.DAT`. Positions of the Collector's
Edition are in pixels of a screen of 600 lines, and W is the width of that screen. Those of
Steam are in [the layout](ui.md#how-large-it-is-on-the-screen) of 1,280 × 1,024, where a text
stands on the line that is given. Colours of Steam are red, green, blue in hex.

## When it opens and closes

Two things open the window: `talkmode`, which begins a conversation, and a question (`qa`,
`priorityqa`), also outside a conversation. For a question alone the window has only the replies,
and it closes with the answer.

| | Collector's Edition | Steam version |
|---|---|---|
| Begins | `004ab750`: empties what was said, sets the activity of the player to 21 hex, the topics from the first one on | `004c5920`: the same with activity 10, and it closes the open windows (`0044c380`) |
| A question | `004aaf50` | `004c5180` |
| Is run by | A loop of its own, as a page (from `004449a0`) | The loop of play (`00453d80`): it is no page |
| The script ends it | `goodbye`, a change of the segment | `goodbye` |
| A trade | Its page takes the place of the window (activity 13 hex), and the conversation goes on after it (`004e55c0`) | The same (activity 9, `0044cb30`) |
| The player ends it | The cross, Escape, the keys of `jump` and `run_toggle` (`00697b70`, `006a34d4`) | The cross, Escape (`007d1904`), opening any window but that of the equipment (`00453cd0`), using or clicking another creature (`00453920`), [walking away](#walking-away-in-steam) |
| Then | The handler of `act-donetalk` runs (`004ab6e0`) | The same (`004c58b0`) |
| With a question open | **The last reply** is picked first (`004c8ea0`) | **The first reply** is picked first (`0044c820`). After a press on a button that scrolls it is the one at that edge of the view |

A letter, `showquest` and `heraldry` open their page over that of the conversation in the
Collector's Edition, and the conversation goes on after it.

### What goes on meanwhile

| | Collector's Edition | Steam version |
|---|---|---|
| The player | **Stands still**: the keys that walk work the page (`0049da00`, `004376d0`) | Walks, turns and can act as in play |
| The camera | As in play. Nothing of a conversation moves it | The same |
| The pointer | [Put](ui-hud.md#where-it-starts) 48 inside the right edge of the page and 72 below its top | Free, as with any window |
| The creatures | Stand (`00497230`), but for one whose script has `bflag` 1 set | Stand, but for the speaker (`004acd20`). Not in multiplayer |
| Random encounters | None: their time is set to 60,000 ms each frame (`00778b94`) and to 0 at the end | The same (`008bc80c`) |
| All else | Goes on, [as behind a page](ui-menus.md#what-stands-still-meanwhile) | Goes on |
| The status bar, the compass | Are drawn | Are drawn, with the target frame of the speaker |
| The name of what is ahead | Is not drawn | |

### Walking away in Steam

The conversation ends once the player is farther from the NPC than its reach and 256 more
(`00452ff0`). The reach (`0044b3c0`) is in world units, by the number of the script:

| Script | Reach |
|---|---|
| 55, 90, 96 | 8,192 |
| 59, 101, 102, 103, 121, 122, 132, 134, 137, 147 | 20,480 |
| Any other | 4,096 |

## What the window lists

Either the replies to the question that is open, in the order of the script, or the topics. The
topics have an order of their own (`004c62a0`, Steam `004e77c0`):

1. The ready-made ones of `addlexiop` that are switched on for this player (`004c6230`), in the
   order of the script.
2. **One empty row**, which cannot be pressed.
3. What the player has learnt for this NPC, that the script has a `talkkey` for and that is not
   among the ready-made ones: first **those not asked about yet, the last learnt first**, then
   those asked about, by the alphabet. A player can know 79 for an NPC.

While `interrupt` is not 0 the list is empty. It is made anew in each frame. It begins with its first
row in view and keeps its place while the player asks and answers. When the script adds ready-made
topics, the list scrolls so that the first of the new ones is in view.

A press on a topic runs the handler of `act-talk`, and marks a topic that the player has learnt as
asked about. A ready-made one is never marked. With an NPC that is dying or dead only the line of
the player is added to what was said (`004c76a0`, Steam `004e3270`). A press on a reply adds it as a
line of the player and closes the question.

## The window of the Collector's Edition

(`0043de70`, its place `0043de40`.) The page is 345 × 285 with its upper left corner at
W − 353, 307. Places are from that corner. Pure green shows nothing in the art of `interface/`,
but for `scrollBar_V3.bmp`, which has every pixel. Every text is in capitals.

| What | When | Place |
|---|---|---|
| Black with an alpha of 128, 308 × 211, drawn in the scene (`0040f2c0`) | Always | 19, 61 |
| `TalkPage_v3.bmp`, 345 × 285 | Always | 0, 0 |
| The name of the NPC's kind (`0041cd20`), `It` (3000) without one, slot 13 | Always | Centred on 173, top at 33 |
| Up to 14 rows of text, 12 apart, each cut to a width of 273 | | 29, the first top at 74 |
| MORE (5071) with a mark on each side, slot 13 | Rows above the first, and the thumb is not dragged | Centred on 162, top at 62 |
| MORE (5073) or NEW (5072) with a mark on each side, slot 13. NEW when a topic not asked about yet is below | Rows below the last, and the thumb is not dragged | Centred on 162, top at 250 |
| `scrollBar_V3.bmp`, 22 × 203 | Always | 303, 65 |
| `talkUP.bmp`, 22 × 13 | For 200 ms after scrolling up | 303, 65 |
| `talkSKULL.bmp`, 11 × 14, the thumb | Always | 309, 81 + t |
| `talkDOWN.bmp`, 22 × 13 | For 200 ms after scrolling down | 303, 255 |
| `RedXGlow.bmp` | The pointer is on the cross, which is part of the page | 311, 17 |

With n topics, the empty row among them, and r the number of the first one in view, from 0, t is r
times the whole part of 159 / (n − 13). With up to 14 of them t is 0. The thumb goes by the
topics also while replies are listed.

| Row | Font slot |
|---|---|
| Under the pointer | 11 |
| A reply | 13 |
| A ready-made topic | 10 |
| A topic not asked about yet | 13 |
| A topic asked about | 8 |

### What a press or a key does in it

| Where | Rectangle | Effect |
|---|---|---|
| A row | 29 and the top of the row, 277 × 11 | Picks the reply or asks about the topic |
| The MORE above, the MORE or NEW below | 11 high and 22 wider than the text | Scrolls one row |
| The scroll bar above the thumb | 303, 65, 22 × (13 + t) | One row up |
| The thumb | 307, 81 + t, 14 × 14 | Drags it while the button is held: topics only |
| The scroll bar below the thumb | 303, 94 + t, 22 × (174 − t) | One row down |
| The cross | 309, 16, 26 × 22 | Ends the conversation |

The key for walking forward scrolls one row up, and that for walking back and the right mouse
button one row down. **No key picks a row**, and the mouse wheel does nothing.

## The window of Steam

(`0044c520`.) All of it comes from `interface_DL2012/TalkLexicon_DL2012_GUI_V02_RM.bmp`, 512 ×
512 with an alpha channel. The window is 369 × 328 with its upper left corner at 895, 600 in the
middle part of the screen of 4:3. Places are from that corner.

| What | Source | Size | Place |
|---|---|---|---|
| The window, with its cross and its buttons unlit | 0, 0 | 369 × 328 | 0, 0 |
| The name, each word with a capital, font 31, white | | | Centred on 164, on the line at 18 |
| The thumb. **It never moves** (`007db008` is never written) | 225, 352 | 22 × 17 | 334, 58 |
| The button up, lit under the pointer | 178, 370 | 20 × 25 | 335, 35 |
| The button down, lit under the pointer | 116, 370 | 20 × 25 | 335, 294 |
| The cross, lit under the pointer | 29, 374 | 17 × 17 | 310, 8 |

| | Topics (`004e3f30`) | Replies (`004e3d40`) |
|---|---|---|
| Rows | 14, 18 apart | 26 apart. From the eleventh on they would be below the window, but no shipped question has more than five |
| Text | Font 35, from 26, cut to a width of 288, the first on the line at 58. Each word of a topic has a capital | Font 35, from 26, cut to a width of 288, the first on the line at 58 |
| What can be pressed | 292 × 17, from 15 above the line | 292 × 25, from 23 above the line |
| Under the pointer | `FFFFFF` | `FFFFFF` |
| Else | Ready-made `00FF00`, not asked about yet `FFC040`, asked about `906824` | `FFC040` |

A press on a button scrolls one row (`0044c8f0`). There is no word for more rows above or below,
the thumb cannot be dragged, and neither the wheel nor a key works the list.

## What was said

What the NPC, the player and the game said since the conversation began is in one text of up to
128 rows, the oldest of which are dropped. It is drawn while a question is open and during a
conversation or a trade, with the newest row at the bottom. **It cannot be scrolled**, so what is
older than the rows that fit is gone. It is emptied when a conversation begins (`0044c5b0`, Steam
`0045f150`) and by `cleardialog`, and not for a question outside a conversation. A `msg` outside a
conversation goes there too, so it is heard and not seen, unless a question follows.

### What a line says

A control character in the text says whose each part is. The font goes by it.

| Line | Text | Mark |
|---|---|---|
| Of the NPC (`004c77d0`, Steam `004e33c0`) | NAME: text. An `@` in the text begins a new row with the name again, and no shipped script has one | Name 2, text 1 |
| The topic that the player asks about (`004c7d40`), its first letter a capital | NAME: topic | 3 |
| The reply that the player picks (`004c7c10`) | NAME: reply | 3 |
| Of the game (`004c7a60`, Steam `004e3670`) | `^ text ^` | Carets 2, text 1 |

A name is in capitals in the Collector's Edition, and has a capital for each word in Steam. The
`~` around a topic is left out, and nothing marks the word.

The lines of the game come from the [instructions](npc-scripts.md#instructions) of the script
(`004caed0`, Steam `004e8950`):

| Instruction | What the line says | Strings |
|---|---|---|
| `giveitem`, `takeitem` | The name of the item and a word (`004c7b50`, `004c7bb0`; Steam `004e3760`, `004e37f0`), also for an item that the player does not have | 5086, 5087 |
| `givegold`, `takegold` | The amount, for `takegold` what the player had of it | 5088, 5089 |
| `expbonus` | The amount that the script names, for each player who gets it: the living | 5191 |
| `setpcdata` 3 and 4 | The name of the attribute and its new value | 5096, 5097 |
| `setpcdata` 5 and 6 | The name of the heraldry | 5098, 5099 |
| `setpcdata` 9 | The name of the skill and its new level | 5100 |

The strings 5090 to 5092, of a trained attribute, skill or heraldry (`004c8900`), never come, as
[no screen for training](npc-scripts.md#what-has-no-effect) opens.

### The panel of the Collector's Edition

(`0044c940`, called each frame by `0044ceb0`.) It has [the frame of an
item](ui-pages.md#the-frame-in-the-collectors-edition), without the plate for a title, around
12, 360 with a width of 397 and a height of 191: on the screen from 4, 351, 437 × 232. Inside is
black with an alpha of 128.

The text starts at 31. There are up to 14 rows, 14 apart, the newest with its top at 555 and the
oldest at 373. An empty row follows each line and takes only 4. A line is wrapped at 391.

| Row | Font slot |
|---|---|
| Of the player, old or new | 10 |
| Since the player's last line: text | 11 |
| Since the player's last line: a name, a caret | 13 |
| Before the player's last line | 8 |

### The panel of Steam

(`0045f8d0`, called by `00460270`.) It is one black rectangle with an alpha of 112, without a
frame, from 10 to 885 and with its lower edge at 909. Its height is 22 for each row and 16 more.

| | Rows | Rectangle |
|---|---|---|
| In a conversation | 12 | 10, 629, 875 × 280 |
| In a conversation while the window of the equipment is open | 5 | 10, 783, 875 × 126 |
| In a trade | 5 | 10, 791, 875 × 118 |

The text is in font 35 and starts at 16. The newest row stands on the line at 895, and the rows
are 22 apart. An empty row takes only 7. A line is wrapped at 863.

| Row | Colour |
|---|---|
| Of the player, old or new | `FFC040` |
| Since the player's last line: text | `FFFFFF` |
| Since the player's last line: a name, a caret | `00FF00` |
| Before the player's last line: text, and a name or a caret | `B0B0B0`, `787878` |

## The box of a remark

What an NPC says with `blurbmsg` is **not over its head in either version**, but in a box at the
top middle of the screen, wherever the NPC is. One text is shown at a time, and the others wait
in [the queue](audio.md#speech).

- The box stays until the recording, or the time for the letters, is over, **and 2,000 ms more**,
  or until the next text comes (`0044d5c0`, Steam `00460a00`).
- While a conversation, a trade or a question is open it is not drawn, and a text that is due is
  dropped (`0044ceb0`, Steam `00460270`).
- Nothing in it answers to a click or a key.

| | Collector's Edition (`004e7000`) | Steam version (`0045fb90`) |
|---|---|---|
| Frame | [That of an item](ui-pages.md#the-frame-in-the-collectors-edition) | [That of an item](ui-pages.md#the-frame-in-steam) |
| Inside | Black, opaque | As the frame of an item has it |
| With b for the widest row and n rows | At W / 2 − w / 2 − 16, 64. Width w = max(b, 148) + 32, height 18 n + 2 | At 640 − b / 2, 120. Width b + 30, height 18 n + 36. It is kept 8 inside the layout |
| Name of the speaker | In capitals, slot 13, centred on W / 2, top at 61, on the plate `TitleBar.bmp`, its top at 56. A name wider than 118 has the two halves of the plate moved apart | Not drawn |
| Text | Slot 11, each row centred on W / 2, the first top at 86, 18 apart | Font 35, `FFFFFF`, from 13 inside the box, the first row on the line 25 below its top, 18 apart |
| Wrapped at | 488, up to 5 rows | 426, up to 5 rows |

## What a saved game keeps

A saved game has [whom each character talks with](../formats/saved-games.md), [the state of the
scripts](npc-scripts.md#what-a-saved-game-has) and, with the character, the topics that it has learnt
and which of them it asked about. The text of what was said was not found in it. *Inferred:* that text
is empty after loading.

## Where the versions differ

| Rule | Collector's Edition | Steam version | Is it a rule or a part |
|---|---|---|---|
| The player can walk | No | Yes | Rule |
| Distance and another window end it | No | Yes | Rule |
| Closing at a question | Picks the last reply | Picks the first reply, or the one that the player scrolled to | Rule |
| The name over a remark | Shown | Not shown | Part |
| The speaker's portrait | None | By the target frame | Part, another one |

Both windows show the same state, so each can show a game of the other version. The art of the
Collector's Edition is also in the files of Steam, and not the other way round.

## What the code here does

`odl::simulation::NpcScript` has the topics, the replies and the lines with whose they are,
`Play::Talk` what the window shows, and `SpokenLines` which remark is shown and for how long. The window is a plain one
with the text, the topics and the replies, and a remark is a plain text over the head of its
speaker. Not as in the game:

- The lines of `setpcdata` do not come, as the instruction does nothing yet. An `@` begins no row.
- The topics not asked about yet are in the order of the alphabet, with no empty row before them,
  and nothing says which of the topics are ready-made. `enablelexiop` and `disablelexiop` do
  nothing.
- A `msg` outside a conversation opens the window and waits for the player.
- A remark goes at the end of its recording or its time, without the 2,000 ms more, and one that
  is due in a conversation is heard only.
- The player stands during a conversation by the rules of either version, and closing at a
  question picks the last reply.

## Open points

- The chat of multiplayer shares the lower left corner (`0044cd10`, Steam `00460060`). It has one
  row in a conversation of the Collector's Edition and none in Steam. It was not read further.
- The pages that come over a conversation in Steam (the quests that `showquest` opens) were not
  followed: opening a window ends the conversation, and whether this goes for one that the script
  opens is not settled.
- Whether a question that is open when the game is saved is open again after loading was not
  followed.
- Training (activity 3a hex in the Collector's Edition) also takes the place of the window and goes
  back to the conversation. Its page, and what Steam does, were not read.
- The colour of the font slots 8, 10, 11 and 13 is as [the loading of the
  fonts](../formats/fonts.md#how-the-game-loads-and-draws-the-bitmap-fonts) has it, and was not
  compared with a picture of the game.
- What the two halves of `TitleBar.bmp` leave open between them for a long name is taken from the
  calls and was not seen.
