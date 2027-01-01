# Conversations, and what NPCs say in passing

This page describes the window in which a player talks with an NPC, the text of what was said, and the box for what NPCs
say in passing. [NPC scripts](../npc-scripts.md) explains what the scripts do, [audio](../audio.md#speech) explains the
recorded voices, and [the UI](README.md) explains how a part of the interface is built.

**Source:** the code of both versions. Nothing was compared with the running games.

| | Collector's Edition | Steam version |
|---|---|---|
| [The window](#the-window-of-the-collectors-edition) with the topics or the replies | A page at the lower right (`0043e300`, drawn by `0043de70`) | A window at the lower right (`0044ca60`, drawn by `0044c520`) |
| [What was said](#what-was-said) | A framed panel at the lower left (`0044c940`) | A dark rectangle at the lower left (`0045f8d0`) |
| [The box of a remark](#the-box-of-a-remark) | At the top middle, with the name (`0044cae0`, `004e7000`) | At the top middle, without a name (`0045fda0`, `0045fb90`) |
| Text over the head of an NPC | None | [Its name](hud.md#the-marks-over-the-target), no speech |
| Portrait | None | That of [the target frame](hud.md#the-target-frame-of-steam) |
| The player meanwhile | Stands still | Can walk, and walking away ends the conversation |
| A line to type a topic | None | None |
| Something to give | Only the script gives and takes | The same |

Numbers in brackets after a text are string numbers of `D6STRING.DAT`. Positions in the Collector's Edition are in
pixels of a screen of 600 lines, and W is the width of that screen. Positions in Steam are in [the
layout](drawing.md#size-on-the-screen) of 1,280 × 1,024, where a text stands on the line that is given.
Colours of Steam are red, green, blue in hex.

## When it opens and closes

Two things open the window: `talkmode`, which begins a conversation, and a question (`qa`, `priorityqa`), which can also
come outside a conversation. For a question on its own, the window has only the replies, and it closes when the player
answers.

| | Collector's Edition | Steam version |
|---|---|---|
| Begins | Clears what was said, sets the activity of the player to 21 hex, and shows the topics from the first one (`004ab750`) | The same with activity 10, and it also closes the open windows and the bags (`004c5920`, `0044df90`) |
| A question | `004aaf50` | `004c5180` |
| Is run by | A loop of its own, as a page (from `004449a0`) | The loop of play (`00453d80`): the window is not a page |
| The script ends it | `goodbye`, a change of the segment | `goodbye` |
| A trade | Its page takes the place of the window (activity 13 hex), and the conversation goes on after it (`004e55c0`) | The same (activity 9, `0044cb30`) |
| The player ends it | The cross, Escape, the keys of `jump` and `run_toggle` (`00697b70`, `006a34d4`) | The cross, Escape (`007d1904`), opening any window but that of the equipment (`00453cd0`), using or clicking another creature (`00453920`), [walking away](#walking-away-in-steam) |
| Then | The handler of `act-donetalk` runs (`004ab6e0`) | The same (`004c58b0`), and every open window and bag closes, so the window that ended the conversation has to be opened again (`00452ff0`) |
| With a question open | **The last reply** is picked first (`004c8ea0`) | **The first reply** is picked first (`0044c820`). After a press on a scroll button, it is the reply at that edge of the view |

In Steam the bags open and close during a conversation without ending it (`0044c3e0`).

In the Collector's Edition, L opens the quest log (`0043ebaa`), and no other key opens a window. A letter, `showquest`
and `heraldry` open their page over the page of the conversation. The conversation goes on afterwards.

### What goes on meanwhile

| | Collector's Edition | Steam version |
|---|---|---|
| The player | **Stands still**: the walking keys work the page (`0049da00`, `004376d0`) | Walks, turns and can act as in play |
| The camera | As in play. The conversation does not move it | The same |
| The pointer | The game [puts it](hud.md#where-the-pointer-appears) 48 inside the right edge of the page and 72 below its top | Free, as with any window |
| The creatures | Stand still (`00497230`), except a creature whose script has `bflag` 1 set | Stand still, except the speaker (`004acd20`). Not in multiplayer |
| Random encounters | None: their time is set to 60,000 ms each frame (`00778b94`) and to 0 at the end | The same (`008bc80c`) |
| Everything else | Goes on, [as behind a page](message-box.md#what-pauses-while-a-box-or-page-is-open) | Goes on |
| The status bar, the compass | Are drawn | Are drawn, with the target frame of the speaker |
| The name of what is ahead | Is not drawn | |

### Walking away in Steam

The conversation ends once the player is farther from the NPC than the NPC's reach plus 256 (`00452ff0`). The reach is
in world units and depends on the number of the script (`0044b3c0`):

| Script | Reach |
|---|---|
| 55, 90, 96 | 8,192 |
| 59, 101, 102, 103, 121, 122, 132, 134, 137, 147 | 20,480 |
| Any other | 4,096 |

## What the window lists

The window lists either the replies to the open question, in the order of the script, or the topics. The topics have an
order of their own (`004c62a0`, Steam `004e77c0`):

1. The ready-made topics of `addlexiop` that are switched on for this player (`004c6230`), in the order of the script.
2. **One empty row**, which cannot be pressed.
3. The topics that the player has learnt for this NPC, that the script has a `talkkey` for and that are not among the
   ready-made ones. First come **the topics not asked about yet, the last learnt first**, then the topics asked about,
   in alphabetical order. A player can know 79 topics for an NPC.

While `interrupt` is not 0, the list is empty. The game makes the list anew in each frame. The list begins with its
first row in view, and keeps its scroll position while the player asks and answers. When the script adds ready-made
topics, the list scrolls so that the first of the new ones is in view.

A press on a topic runs the handler of `act-talk`, and marks a topic that the player has learnt as asked about. A
ready-made topic is never marked. With an NPC that is dying or dead, the game only adds the player's line to what was
said (`004c76a0`, Steam `004e3270`). A press on a reply adds the reply as a line of the player and closes the question.

## The window of the Collector's Edition

The page is 345 × 285 with its upper left corner at W − 353, 307 (`0043de70`, its place `0043de40`). The places below
are measured from that corner. Pure green is transparent in the art of `interface/`, except in `scrollBar_V3.bmp`, which
shows every pixel. Every text is in capitals.

| What | When | Place |
|---|---|---|
| Black with an alpha of 128, 308 × 211, drawn in the scene (`0040f2c0`) | Always | 19, 61 |
| `TalkPage_v3.bmp`, 345 × 285 | Always | 0, 0 |
| The name of the NPC's kind (`0041cd20`), `It` (3000) without one, slot 13 | Always | Centred on 173, top at 33 |
| Up to 14 topics, 12 apart, or the replies, 20 apart (`004c8ad0`), each cut to a width of 273 | | 29, the first top at 74 |
| MORE (5071) with a mark on each side, slot 13 | Rows above the first, and the thumb is not dragged | Centred on 162, top at 62 |
| MORE (5073) or NEW (5072) with a mark on each side, slot 13. NEW when a topic not asked about yet is below | Rows below the last, and the thumb is not dragged | Centred on 162, top at 250 |
| `scrollBar_V3.bmp`, 22 × 203 | Always | 303, 65 |
| `talkUP.bmp`, 22 × 13 | For 200 ms after scrolling up | 303, 65 |
| `talkSKULL.bmp`, 11 × 14, the thumb | Always | 309, 81 + t |
| `talkDOWN.bmp`, 22 × 13 | For 200 ms after scrolling down | 303, 255 |
| `RedXGlow.bmp` | The pointer is on the cross, which is part of the page | 311, 17 |

The position of the thumb, t, depends on two numbers: n, the number of topics including the empty row, and r, the number
of the first topic in view, counted from 0. t is r times the whole part of 159 / (n − 13). With up to 14 topics, t is 0.
The thumb follows the topics even while replies are listed.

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
| A topic | 29 and the top of the row, 277 × 11 | Asks about the topic |
| A reply | 29 and the top of the row, 277 × 19 | Picks the reply |
| The MORE above, the MORE or NEW below | 11 high and 22 wider than the text | Scrolls one row |
| The scroll bar above the thumb | 303, 65, 22 × (13 + t) | One row up |
| The thumb | 307, 81 + t, 14 × 14 | Drags it while the button is held: topics only |
| The scroll bar below the thumb | 303, 94 + t, 22 × (174 − t) | One row down |
| The cross | 309, 16, 26 × 22 | Ends the conversation |

The key for walking forward scrolls one row up. The key for walking back and the right mouse button scroll one row down.
**No key picks a row**, and the mouse wheel does nothing.

## The window of Steam

All the art of the window comes from `interface_DL2012/TalkLexicon_DL2012_GUI_V02_RM.bmp`, 512 × 512 with an alpha
channel (`0044c520`). The window is 369 × 328 with its upper left corner at 895, 600 in the middle part of the screen,
which has the shape 4:3. The places below are measured from that corner.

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
| Rows | 14, 18 apart | 26 apart. Replies from the eleventh on would be below the window, but no shipped question has more than five |
| Text | Font 35, from 26, cut to a width of 288, the first on the line at 58. Each word has a capital (`004a2210`) | The same |
| What can be pressed | 292 × 17, from 15 above the line | 292 × 25, from 23 above the line |
| Under the pointer | `FFFFFF` | `FFFFFF` |
| Else | Ready-made `00FF00`, not asked about yet `FFC040`, asked about `906824` | `FFC040` |

A press on a button scrolls one row (`0044c8f0`). No word says that there are more rows above or below, the thumb cannot
be dragged, and neither the wheel nor a key moves the list.

## What was said

The game keeps what the NPC, the player and the game said since the conversation began in one text of up to 128 rows,
and drops the oldest rows. It draws this text while a question is open and during a conversation or a trade, with the
newest row at the bottom. **The player cannot scroll it**, so rows that are older than the ones that fit are gone. The
text is emptied when a conversation begins (`0044c5b0`, Steam `0045f150`) and by `cleardialog`. It is not emptied for a
question outside a conversation. A `msg` outside a conversation also goes into this text, so the player hears it but
does not see it, unless a question follows.

### What a line says

A control character in the text marks who each part belongs to, and the font depends on this mark.

| Line | Text | Mark |
|---|---|---|
| Of the NPC (`004c77d0`, Steam `004e33c0`) | NAME: text. An `@` in the text begins a new row with the name again, and no shipped script has one | Name 2, text 1 |
| The topic that the player asks about (`004c7d40`), its first letter a capital | NAME: topic | 3 |
| The reply that the player picks (`004c7c10`) | NAME: reply | 3 |
| Of the game (`004c7a60`, Steam `004e3670`) | `^ text ^` | Carets 2, text 1 |

A name is in capitals in the Collector's Edition, and each word of a name begins with a capital in Steam. The `~` around
a topic is left out, and nothing marks the word.

The lines of the game come from the [instructions](../npc-scripts.md#instructions) of the script
(`004caed0`, Steam `004e8950`):

| Instruction | What the line says | Strings |
|---|---|---|
| `giveitem`, `takeitem` | The name of the item and a word (`004c7b50`, `004c7bb0`; Steam `004e3760`, `004e37f0`), also for an item that the player does not have | 5086, 5087 |
| `givegold`, `takegold` | The amount. For `takegold`, as much of it as the player had | 5088, 5089 |
| `expbonus` | The amount that the script names, for each player who gets it: the living | 5191 |
| `setpcdata` 3 and 4 | The name of the attribute and its new value | 5096, 5097 |
| `setpcdata` 5 and 6 | The name of the heraldry | 5098, 5099 |
| `setpcdata` 9 | The name of the skill and its new level | 5100 |

The strings 5090 to 5092, for a trained attribute, skill or heraldry, are never shown, as [no screen for
training](../npc-scripts.md#instructions-that-do-nothing) opens (`004c8900`).

### The panel of the Collector's Edition

The panel has [the frame of an item](item-description.md#the-frame-in-the-collectors-edition), without the plate for a
title, around 12, 360 with a width of 397 and a height of 191. On the screen it starts at 4, 351 and is 437 × 232. The
inside is black with an alpha of 128 (`0044c940`, called each frame by `0044ceb0`).

The text starts at 31. There are up to 14 rows, 14 apart, from a top at 555 up to one at 373. An empty row follows each
line, the newest too, and takes only 4, so the newest text has its top at 551. A line is wrapped at 391.

| Row | Font slot |
|---|---|
| Of the player, old or new | 10 |
| Since the player's last line: text | 11 |
| Since the player's last line: a name, a caret | 13 |
| Before the player's last line | 8 |

### The panel of Steam

The panel is one black rectangle with an alpha of 112, without a frame. It goes from 10 to 885, and its lower edge is at
909. Its height is 22 for each row plus 16 (`0045f8d0`, called by `00460270`).

| | Rows | Rectangle |
|---|---|---|
| In a conversation | 12 | 10, 629, 875 × 280 |
| In a conversation while the window of the equipment is open | 5 | 10, 783, 875 × 126 |
| In a trade | 5 | 10, 791, 875 × 118 |

The text is in font 35 and starts at 16. The rows are 22 apart, the lowest on the line at 895. An empty row follows
each line, the newest too, and takes only 7, so the newest text stands on the line at 888. A line is wrapped at 863.

| Row | Colour |
|---|---|
| Of the player, old or new | `FFC040` |
| Since the player's last line: text | `FFFFFF` |
| Since the player's last line: a name, a caret | `00FF00` |
| Before the player's last line: text, and a name or a caret | `B0B0B0`, `787878` |

## The box of a remark

Neither version shows what an NPC says with `blurbmsg` **over the NPC's head**. The text appears in a box at the top
middle of the screen, wherever the NPC is. One text is shown at a time, and the others wait in [the
queue](../audio.md#speech).

- The box stays until the recording, or the time for the letters, is over, **and 2,000 ms more**,
  or until the next text comes (`0044d5c0`, Steam `00460a00`).
- While a conversation, a trade or a question is open, the box is not drawn, and a text that is due is dropped
  (`0044ceb0`, Steam `00460270`).
- The box does not react to a click or a key.

| | Collector's Edition (`004e7000`) | Steam version (`0045fb90`) |
|---|---|---|
| Frame | [That of an item](item-description.md#the-frame-in-the-collectors-edition) | [That of an item](item-description.md#the-frame-in-steam) |
| Inside | Black, opaque | As the frame of an item has it |
| With b for the widest row and n rows | At W / 2 − w / 2 − 16, 64. Width w = max(b, 148) + 32, height 18 n + 2 | At 640 − b / 2, 120. Width b + 30, height 18 n + 36. It is kept 8 inside the layout |
| Name of the speaker | In capitals, slot 13, centred on W / 2, top at 61, on the plate `TitleBar.bmp`, its top at 56. A name wider than 118 has the two halves of the plate moved apart | Not drawn |
| Text | Slot 11, each row centred on W / 2, the first top at 86, 18 apart | Font 35, `FFFFFF`, from 13 inside the box, the first row on the line 25 below its top, 18 apart |
| Wrapped at | 488, up to 5 rows | 426, up to 5 rows |

## What a saved game keeps

A saved game holds [whom each character talks with](../../formats/saved-games.md), [the state of the
scripts](../npc-scripts.md#what-a-saved-game-stores) and, with the character, the topics that the character has learnt and
which of them the character has asked about. It is not known to hold the text of what was said. *Inferred:* that text is
empty after loading.

## Where the versions differ

| Rule | Collector's Edition | Steam version | Is it a rule or a part |
|---|---|---|---|
| The player can walk | No | Yes | Rule |
| Distance and another window end it | No | Yes | Rule |
| Closing at a question | Picks the last reply | Picks the first reply, or the one that the player scrolled to | Rule |
| The name over a remark | Shown | Not shown | Part |
| The speaker's portrait | None | By the target frame | Part, another one |

Both windows show the same state, so each window can be used in a game of the other version. The files of Steam also
have the art of the Collector's Edition, but the Collector's Edition does not have the art of Steam. So a game of the
Collector's Edition can have the window of Steam only with [the folders of both
versions](../rulesets.md#giving-the-game-both-folders).

## What this engine does

`odl::simulation::NpcScript` has the topics, in the order of the game and with the kind of each, the replies, and the
lines with who said them. `Play::Talk` has the topics and the replies of the window, `Play::said` what was said, and
`SpokenLines` which remark is shown and for how long.

A conversation is in the window of the version in play, `ui::ConversationPage` or `ui::SteamConversation`, with the
panel of what was said. A game of Steam can also have those of the Collector's Edition. What the two share is in
`engine/ui/conversation.h`: which topics are in view, and how what was said is split into rows. The plain window has the
text, and the topics or the replies as buttons. In a game of Steam [the target
frame](hud.md#the-target-frame-here) shows who speaks, whichever of the windows is used.

A remark is in the box of the version in play, `ui::RemarkBox` or `ui::SteamRemarkBox`. A game of Steam can also have
the box of the Collector's Edition, and a game of the Collector's Edition that of Steam with [the folders of both
versions](../rulesets.md#giving-the-game-both-folders). The plain part shows a remark over the head of its speaker, and not at all while the
speaker is out of view.

[The group of rules `conversation`](../rulesets.md) decides whether the player can walk during a conversation, what
walking away or using somebody does, and which reply is picked when the conversation is closed at a question. Either
window works with the rules of either version. Under the rules of Steam the keys still control the player, the
conversation ends [as it does there](#walking-away-in-steam), and using the same NPC again ends it without beginning
another. A key that opens a window ends the conversation too, and the window does not open (`Ui::talk_keeps_shut`). The
keys of the pack and of the equipment end nothing. In a game of Steam, the windows and the bags close as such a
conversation begins and as it ends.

Differences from the game:

- The lines of `setpcdata` do not appear, as the instruction does nothing yet. An `@` does not begin a row.
- The mouse wheel scrolls the topics.
- The keys that scroll the page of the Collector's Edition and end the conversation are always W, S, the arrows, Space,
  0 of the keypad and Shift, also when the player has set others in `settings.json`. They do nothing in the window of
  Steam, whatever the rules are.
- The pointer is not put on the page when a conversation begins.
- With a question open, closing picks the last reply under the rules of the Collector's Edition and the first one under
  those of Steam, also after a press on a scroll button.
- In the plain window, the topics are buttons side by side, with no empty row among them, and the topics on offer look
  like the new ones.
- What was said is kept as 128 lines, not rows.

## Open points

- How the chat of multiplayer behaves beyond this: it shares the lower left corner, and has one row in a conversation of
  the Collector's Edition and none in Steam (`0044cd10`, Steam `00460060`).
- Whether a page that the script opens over a conversation in Steam, such as the quests of `showquest`, ends the
  conversation. Opening a window ends a conversation.
- Whether a question that is open when the game is saved is open again after loading.
- What the page of training shows, and what Steam does for training. In the Collector's Edition, training (activity 3a
  hex) also takes the place of the window and then goes back to the conversation.
- Whether the colours of the font slots 8, 10, 11 and 13 are right. They are as [the loading of the
  fonts](../../formats/fonts.md#how-the-game-loads-and-draws-the-bitmap-fonts) has them, and were not compared with a
  picture of the game.
- What the gap between the two halves of `TitleBar.bmp` looks like for a long name. The gap is taken from the calls and
  was not seen.
