# The quest log, and the text of a letter or a book

This page describes the quest log, and the window for the text of a letter or a book, in both versions: where everything
goes, and what a click or a key does. [NPC scripts](../npc-scripts.md#state-a-script-can-read-and-write) and [event
instructions](../event-instructions.md#quests) explain where the values of the quests come from. [The UI](README.md)
explains how a part of the interface is built.

**Source:** the code and the texts of both versions. Nothing was compared with the running games.

| | Collector's Edition | Steam version |
|---|---|---|
| The quest log | [A page over the game](#the-quest-log-of-the-collectors-edition) with the text of every open quest, as long as it gets | [A window](#the-quest-log-of-steam) with the names, 16 to a page, and the task of the one that is chosen |
| A quest that is done | Is not in it | Is not in it |
| A new quest in a conversation | The same page with that quest alone | [A popup](#the-popup-of-steam) over the game |
| The text of an item | [A page over the game](#the-text-of-an-item-in-the-collectors-edition) | [The panel of the popup](#the-text-of-an-item-in-steam) |
| Behind them | [The creatures and the random encounters stand still](message-box.md#what-pauses-while-a-box-or-page-is-open) | Nothing stops |
| Texts | `TEXTPAK.000` | `QUESTTEXT.PAK` |
| Sounds | None | None |

Positions in the Collector's Edition are in pixels of the screen. W is the width of the screen, and a number in brackets
is the position at 800 × 600. Positions in Steam are in [the layout of 1,280 ×
1,024](drawing.md#size-on-the-screen). In the Collector's Edition, a position of a text is its top left
corner. In Steam, a text stands on the line that is given. "Centred on 457" gives the middle of the width of a text. A
record is a record of the table at `007883c8`. The Collector's Edition asks for a colour with each text, but this
changes nothing: [the fonts](../../formats/fonts.md#the-colours-of-text) of these slots have colours of their own. All
texts of Steam on this page are white, at the size of their font.

## The texts

Both versions read a [text pak](../../formats/text-and-scripts.md#text-pak). It has 116 texts in the Collector's Edition
and 240 in Steam. The English Steam install has no `TEXTPAK.000`.

| Number | Collector's Edition | Steam version |
|---|---|---|
| 1000 to 1080 | The texts of items | The same, byte for byte |
| 10000 | The title of the log | Not used: the title is string 5226 of `D6STRING.DAT` |
| 10002 | The title for a new quest | Not used: string 5227 |
| 10005 | What the log says without a quest | Not used |
| 10000 + 10 × quest | The quest: who gave it, a colon, what to do | The name of the quest |
| 10002 + 10 × quest | | The task |

- Quests 1 to 81 and 177 to 199 have a text in both, and 82 to 91 in Steam alone.
- Ten quests have an empty task in Steam. They are the ten quests that [no log lists](#which-quests-are-listed).
- No script shows a quest from 177 on, and no log lists one, so the player never sees those texts.

### The markers

| Marker | In the Collector's Edition | In Steam |
|---|---|---|
| `%` around a text, at the start of a line | A title. The first line of a page is on the plate of the frame, and any other is centred | The first is the title of the panel, and any other is centred |
| `@` | A new paragraph, with space above it | The same |
| `]` | A new line | The same |

The texts of the quests in the Collector's Edition begin with `@`, except quests 73 and 74. The names and the tasks of
Steam have no marker.

### How a text is broken into lines

Both versions break a text into lines in the same way (1.5C `004e7d00` for the log and `004e7580` for an item, with
`004602d0`; Steam `00502450`, with `00461750`). For each line:

1. Spaces at the start of the line are skipped.
2. The line gets as many characters of the remaining text as [fit](../../formats/fonts.md) in the width. The markers are
   measured with the other characters, and do not end the line yet.
3. If not all of the remaining text fits, the line ends at the last space in the line. So a word that ends just at the
   width goes to the next line. The last word before a marker also goes to the next line when what follows the marker
   does not fit with that word. A line without a space is cut where it is full. Spaces at the end of the line are
   dropped.
4. Apart from its own `@` or `]` and its own `%`, the line ends before the next marker. If the line has a `%` of its own
   and the next marker is also a `%`, that next marker is left out.

| | Width | Measured in | Lines at most |
|---|---|---|---|
| The log of the Collector's Edition | 480 | Font slot 13 | 28, with the title |
| An item in the Collector's Edition | 384 | Font slot 11 | 28, with the title |
| The task in the log of Steam | 240 | Font 35 | 32 |
| The task in the popup | 370 | Font 35 | 32 |
| An item in Steam | 370 | Font 34 | 32, with the title and the empty ones |

In Steam an `@` puts an empty line before itself **and before every line that follows it**, to the end of the text. The
panel of an item makes up for this with [half the step](#the-text-of-an-item-in-steam).

## Which quests are listed

The log lists the quests in one list, in the order of their numbers, and nothing marks what is new (1.5C `004e7ed0`,
Steam `00502620`). Quests from 120 on are never listed: [two of those values are not
quests](../event-instructions.md#quests).

| Quest | Listed when its value is |
|---|---|
| 2, 6, 9, 11, 12, 13, 22, 39, 57, 60 | Never |
| 16, 77, 78, 80 | 1 or 2 |
| 68 | 2, as long as state flag 3 of segment 0 is 0 |
| 81 | 1, and in Steam 2 or 3 too |
| Any other up to 119 | 1 |

The code of the Collector's Edition means to list quest 81 at the values 2 and 3 too, but it compares an address instead
of the value, so the condition is never true.

### Opening the log changes three quests

When the log is opened, each of these quests goes from 1 to 2, and the game tells the other players of a network game:

| Quest | When |
|---|---|
| 4 | Quest 66 is 1 or more |
| 71 | Quest 67 is 2 or more |
| 73 | The player's [`pflag`](../npc-scripts.md#state-a-script-can-read-and-write) 2 of NPC 43 is set |

- **The Collector's Edition** does this as the page opens, before it makes the list (`004e8100`). The quest is gone from
  the log at once.
- **Steam** does this in each frame of the window (`00502770`), and makes the list only once, as the window opens. So
  the quest is still in the log the first time.

**In a single-player game, nothing else sets these quests to 2**: no other routine, script or event. Two scripts test
for the value: script 16 tests whether quest 4 is at 2, and script 1 whether quest 73 is. So what these two NPCs say
depends on whether the player has looked at the log.

## The quest log of the Collector's Edition

The quest log is page 10 of `004ecf40` (the page `004e8100`, its drawing `004e7940`).

### What opens and closes it

| What | Does |
|---|---|
| The command `cam_swinglock`, L by default (`004158f0`) | Opens it with every quest, in play and in a conversation (`0043ebaa`) |
| `showquest` in the script of an NPC (`004aa7f0`) | Opens it with title 10002 and that quest alone, whatever its value. Only a quest that is never listed, or 68 below 2, gives text 10005 |
| L again, Escape, or a left click on the cross | Closes it |
| Key code 7, which seems to be the key that jumps | Closes it. *Inferred*, as [for the other pages](menus.md#open-points) |
| The player leaves play, or the segment changes (`004dbbe0`) | Closes it |

The scripts use `showquest` for 21 quests, all of them below 82.

### Where everything goes

With n lines, of which p start with `@`, H = 15 × n + 8 × p + 11. The title counts as a line.

| What | Art or font | Where |
|---|---|---|
| The frame | [That of the description of an item](item-description.md#the-frame-in-the-collectors-edition) (`004e65b0`): width 496, height H − 23, with black of an alpha of 128 behind it | W/2 − 264 (136), 64 |
| The plate of the title | `interface/titlebar.bmp`, 140 × 21, green shows nothing. Wider for a title over 118, as in that frame | Centred on W/2, 56 |
| The title | Font slot 13 | Centred on W/2, 61 |
| The lines | See below | W/2 − 240 (160). The first at 80, each 15 lower, and 8 more before a line with `@` |
| A line between `%` | Font slot 11 | Centred on W/2 |
| The cross, while the pointer is not on it | `interface/redxbutton.bmp`, 31 × 27, green shows nothing | W/2 + 225 (625), H + 38 |
| The cross, while the pointer is on it | `interface/redxbutton_glow.bmp`, the same size, drawn over the other | The same |

- **A line that has a colon** is in font slot 13 up to and including its first colon, and in slot 11 after it. A line
  without a colon is all in slot 11. So the name of who gave a quest stands out. The game measures every line in slot
  13.
- The first quest is at 88, because it begins with `@`.
- Without a quest, the page has the title and text 10005.
- The game puts the pointer at W/2 + 232, H + 64 as the page opens. A click counts on the whole bitmap of the cross.
- There is no scrolling and there are no further pages. What comes after line 28 is not shown. The texts are one to
  three lines long, two on average, so 13 or 14 open quests fill the page. With 28 lines of 14 quests, H is 543, and the
  cross ends 8 below the edge of a screen of 600: *worked out, not seen*.

## The quest log of Steam

The quest log is window 3 of the windows that open one at a time (drawn by `00502770`, opened by `0050b5c0`).

### What opens and closes it

| What | Does |
|---|---|
| The command `quest_log`, L by default (`0041b120`) | Opens or closes it, and closes the popup and the text of an item |
| The button of [the action bar](quick-slots.md#the-action-bar-of-steam-here) (`00455078`) | Opens or closes it |
| A click on its cross (`00455277`) | Closes it |
| Escape (`00456226`) | Closes the windows in their usual order |

Opening the quest log closes every other window (`00453cd0`). In a conversation or a trade it ends that, which closes
the quest log at once too (`00452ff0`), so it has to be opened again. The game goes on behind the window, and the
pointer is free while the window is open.

### Where everything goes

All pieces come from texture 22, `interface_DL2012/QuestLog_DL2012_GUI_V04_RM.bmp`, 1,024 × 768 with an alpha channel.
Each record is moved by 16, 152. The places below already include this.

| What | Record, and its place in the texture | Where |
|---|---|---|
| The window | 129: 612 × 557 at 0, 0 | 16, 152 |
| The cross, while the pointer is on it. The art of the window has the cross unlit | 130: 17 × 17 at 5, 608 | 572, 174 |
| The plate of the page number | 135: 213 × 25 at 359, 600 | 353, 661 |
| The arrow back | 131: 22 × 16 at 187, 651 | 362, 665 |
| The arrow on | 132: 22 × 16 at 217, 651 | 534, 665 |
| The arrow back, while the pointer is on it | 133: 25 × 19 at 270, 649 | 361, 663 |
| The arrow on, while the pointer is on it | 134: 25 × 19 at 299, 649 | 532, 663 |

| Text | Font | Where |
|---|---|---|
| The title, string 5226 | 31 | Centred on 457, at 238 |
| The names of the quests, 16 rows | 32 | Centred on 457, at 270 + 22 × row |
| The name under the pointer | 38, on black of an alpha of 165: as wide as the text and 20 high, from 14 above its line | The same |
| The name of the chosen quest | 42 | Centred on 169, at 250 |
| Its task, in lines of 240 | 35 | 58, at 282 + 20 × line |
| The page, string 5216 with `n/m` after it | 32 | Centred on 457, at 677 |

In the title and the names, each word begins with a capital (`004a2210`). The tasks are shown as written, and have at
most 8 lines.

### What a click does

| Click on | Does |
|---|---|
| A name | Chooses the quest. Only the rectangle behind the lit name counts, so a short name has a small one |
| An arrow (`00455417`) | The page before or after, as far as there is one |
| The cross | Closes the window |

- Nothing is chosen when the window opens, and the left side is empty.
- The window remembers the page from one opening to the next (`008bf18c`). If there are fewer pages now, it shows the
  last one.
- The number of pages is the number of quests / 16, plus 1. So with 16 quests there is a second page with nothing on it.
- Without a quest, the list is empty, and no text says so.
- The list is made when the window opens. A quest that the player gets while the window is open is in the list the next
  time.
- No key turns a page, and neither does the wheel.

## The popup of Steam

Only `showquest` in the script of an NPC opens the popup (`004c4ab0`). A quest that opens in another way, such as by an
event, shows nothing. The popup shows any quest that the script names, whatever the value of the quest. The number of
the quest is in `007dabf8` (`00502df0`).

### Where everything goes

The popup uses texture 23, `interface_DL2012/QuestPopup_DL2012_GUI_V05_RM.bmp`, 512 × 512 with an alpha channel. The
panel is centred horizontally. It is centred vertically too, but its bottom is at 564 at the lowest and its top at 152
at the highest. For a panel of this size, the top is at 241.

| What | Record, its place in the texture, or font | Where |
|---|---|---|
| The panel | 136: 448 × 323 at 0, 0 | 416, 241 |
| The cross, while the pointer is on it | 137: 17 × 17 at 5, 378 | 823, 249 |
| The title, string 5227 | Font 31 | Centred on 639, at 260 |
| The name of the quest, a capital for each word | Font 42 | Centred on 639, at 301 |
| Its task, in lines of 370 | Font 35 | 454, at 333 + 20 × line |

A task has 5 lines at most here.

### How long it stays

There is no time limit. These things close the popup, and the text of an item with it:

| What | Where |
|---|---|
| A click on its cross | `004551a5` |
| The key of the quest log | `0041b120` |
| The end of the conversation or the trade, which [any window but the equipment](conversation.md#when-it-opens-and-closes) brings about | `00452ff0` |
| A conversation that becomes a trade | `0044cb30` |
| A segment that loads, and the start of a game | `0044e0b0`, `004516b0` |

- Another `showquest` replaces the popup.
- Escape closes the popup only by ending the conversation.
- A click anywhere else on the popup does nothing.
- The popup is drawn over the windows (`00453d80`). Of the choice of a heraldry, the popup and the text of an item, the
  game draws only the first that is open, in this order.

## The items that have a text

The number of the text is [`pickup_text` of the item](../../formats/tables/item-table.md), the same in both
versions. All of them are of category 15.

| Item | Text | | Item | Text |
|---|---|---|---|---|
| 117, a letter | 1020 | | 253, a treasure map | 1070 |
| 120, a summons | 1010 | | 319, a letter | 1050 |
| 130, orders | 1030 | | 327, a book of runes | 1060 |
| 250, a letter | 1040 | | 947, a codex | 1080 |

Item 255, a package, is of the same category but has no text. Text 1000 belongs to no item.

**Reading does nothing to the item.** The item is not used up, and the game sets no flag, quest or mark that says it has
been read.

## The text of an item in the Collector's Edition

The text is on page 9 of `004ecf40` (the page `004e7750`, its drawing `004e7260`).

### What opens and closes it

| What | Does |
|---|---|
| Picking the item up (`0042a810`) | Opens it |
| A left click on the item in the pack (`00443fbf`) | Closes the pack and opens it. The item is not used |
| Its quick slot (`00443f69`) | Opens it |
| [Event 28](../event-instructions.md#showing-a-text-and-ending-the-game) (`004abd70`) | Opens it. No event of the game does |
| Escape, key code 7, a left click on the cross, leaving play | Closes it, as the quest log. L does not |

An item that an NPC gives does not open the page: this is *inferred*, as none of the code that writes the number of the
text runs when an NPC gives an item. There is one text at a time.

### Where everything goes

With n lines, of which p start with `@`, H = 15 × (n + p) + 11.

| What | Art or font | Where |
|---|---|---|
| The frame | That of the quest log, width 400, height H − 23, with **opaque black** behind it | W/2 − 216 (184), 64 |
| The plate and the title | As in the quest log | Centred on W/2, 56 and 61 |
| The lines | Font slot 11 | W/2 − 192 (208). The first at 80, each 15 lower, and 15 more before a line with `@` |
| A line between `%` | Font slot 11 | Centred on W/2 |
| The cross | As in the quest log | W/2 + 177 (577), H + 38 |

- The first paragraph is at 95, because it begins with `@`.
- The game puts the pointer at W/2 + 184, H + 64.
- The longest text has 19 lines, so every text fits.
- The automap toggle does nothing while the page is open: the game turns the switch off and restores it when the page
  closes (`00612830`).

## The text of an item in Steam

The number of the text is in `007dac00` (`005030e0`).

### What opens and closes it

| What | Does |
|---|---|
| Picking the item up (`00436854`) | Opens it |
| A right press on the item in a bag (`00455981`) | Opens it. The same text again closes it |
| Event 28 (`004c5ef0`) | Opens it. No event of the game does |
| [What ends the popup](#how-long-it-stays) | Closes it |

Neither this panel nor the popup frees the pointer. When a text opens because the player picks an item up during play,
the player can click its cross only after something else frees the pointer, such as a bag. Otherwise the key of the
quest log closes the text, and opens the log.

### Where everything goes

The panel, its place and its cross are the same as [those of the popup](#the-popup-of-steam).

| What | Font | Where |
|---|---|---|
| The title, as written | 31 | Centred on 639, at 260 |
| The lines | 34 | 454, see below |
| Another line between `%` | 34 | Centred on 639. The pen does not move for it |

- **The pen** starts at 301. It moves 8 down before a line with `@`, and 8 down after every line. Half of the lines are
  empty lines. So lines of text are 16 apart, paragraphs 24, and the first line is at 317.
- **A long text starts higher.** The game takes 8 × the number of lines, counting the title and the empty lines. The
  amount by which this is over 244 is subtracted from 301, and the result is 277 at the lowest.
- The longest text, 1020, has 31 of the 32 lines and starts 4 higher. The other texts have 19 lines at most. So every
  text fits.

## Using one version's windows in the other

| Part | In a game of the other version |
|---|---|
| The page of the quest log of the Collector's Edition | Yes: a Steam install has the art. The text has to be put together, as `@`, name, colon, task. The result is not longer than the Collector's Edition's texts: three lines at most, two on average |
| The quest log and the popup of Steam | Only with a Steam install beside that of the Collector's Edition, which has neither the art nor names for the quests. A quest has the same number in both versions |
| The text of an item of the Collector's Edition | Yes: the texts are the same |
| The text of an item of Steam | Only with a Steam install beside it, for the art. The texts are the same |

## What a saved game must keep

| For | Needed | In a file of this engine |
|---|---|---|
| The list | The values of the quests | Yes |
| Quest 68 | State flag 3 of segment 0 | Yes |
| The settling of quest 73 | The player's `pflag` of NPC 43 | Yes |
| The page, the chosen quest, the popup, the text of an item | Nothing: neither version keeps them | No |

## What this engine does

- `rules::listed_quests` (`engine/rules/quest_log.h`) has [the quests of the
  list](#which-quests-are-listed) for each version, and `rules::settle_quests_of_the_log` ends [the
  three quests](#opening-the-log-changes-three-quests).
- `Play::open_quest_log` does both as the log opens, in the order of the version in play. `Ui` keeps
  the list until the log closes, whatever skin shows it. A quest whose goal is reached while the
  window of Steam is open ends the next time that it opens: Steam ends it at once, and its list
  shows it all the same.
- `ui::lines_of` (`engine/ui/marked_text.h`) [breaks a text into
  lines](#how-a-text-is-broken-into-lines) for both versions. What limits them, and the empty lines
  of Steam, are left to the part that draws them.
- `OpenWindows::Text` (`game/ui_windows.h`) is what is open of a new quest and the text of an item.
  With Steam's part it lies over the windows and leaves them as they are. With the other parts it is
  a page in place of the window: the key of the quest log closes a new quest and not the text of an
  item, and the keys of the other windows do nothing behind it.
- `Play::take_shown_text` gives the text of an item that was picked up, and `Play::take_shown_quest`
  the quest that an NPC shows. `game/ui_quests.cpp` opens them, and a press on the item in the pack
  does it too.
- `Ui::close_a_past_text` closes a text as a conversation ends and as the player comes to another
  segment, in both versions.

`ui::TextPage` (`engine/ui/text_page.h`) is the page of the Collector's Edition for [the
log](#the-quest-log-of-the-collectors-edition), a new quest and [the text of an
item](#the-text-of-an-item-in-the-collectors-edition). A game of Steam can have it too. Not as in
the game:

- The mouse wheel scrolls a page that has more than 28 lines.
- A page that would run off the lower edge of a screen of 600 is shorter, and scrolls as well. So
  the last line and the cross are always on the screen.
- The pointer stays where it is as a page opens.
- A new quest is shown whatever its number. The game gives text 10005 for a quest that no log lists,
  and no script shows one.

`ui::SteamQuestLog` (`engine/ui/steam_quest_log.h`) is [the quest log of
Steam](#the-quest-log-of-steam), and a game of Steam has it unless another part is asked for. Not as
in the game:

- 16 quests have one page, without the empty second one.
- The three quests are settled as the log opens, and not with each frame.

`ui::SteamTextPanel` (`engine/ui/steam_text_panel.h`) is Steam's panel for [a new
quest](#the-popup-of-steam) and for [the text of an item](#the-text-of-an-item-in-steam), and a game
of Steam has it unless another part is asked for. It does not free the pointer and takes no key, so
a press counts on it only while a window or a bag is open. Not as in the game:

- Escape closes it before any window.
- A press on it does not reach the window under it.

With [the folders of both versions](../rulesets.md#giving-the-game-both-folders), a game of the Collector's Edition can
have the log and the panel of Steam too. The names and the tasks of the quests are then those of Steam.

The plain windows of the quests and of a text (`Ui::show_quests` and `Ui::show_text` in
`game/ui.cpp`) are for who asks for them. Event 28 is not done, as no event of the game has it.

## Open points

- Whether key code 7 is the key that jumps, as [for the other pages](menus.md#open-points).
- How the full log of the Collector's Edition looks on a screen of 600 lines.
- Whether an item that an NPC gives shows its text. No way to the text is known in either executable.
