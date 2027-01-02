# How to play

`open-dlords` plays your installed copy of the game. It opens with a main menu, where you begin a new game or
load one. For now you play one character.

## Starting the game

```sh
open-dlords
```

The first start opens [the start screen](#the-start-screen), where you choose the folders of your games. After that the
same command goes straight to the main menu. You can also give the folders yourself:

```sh
open-dlords "/path/to/Dungeon Lords"
open-dlords "/path/to/Dungeon Lords" --level Inn21
open-dlords "/path/to/Dungeon Lords" "/path/to/the other version"
```

A new game starts on the overworld. The second folder is only needed for [the rules that use
files of both versions](systems/rulesets.md#giving-the-game-both-folders), and for [the look of
Steam](systems/ui/README.md#what-this-engine-does) in a game of the Collector's Edition. The first start takes longer, because it
[imports](viewer/README.md#data-imported-from-the-game) the data inside the game's executable.

| Option | What it does |
|---|---|
| `--choose-games` | Opens the start screen again, to change the folders or the main game |
| `--load <file>` | Continues [a saved game](formats/engine-saves.md), from this program or from the original, without the main menu. `--level` and `--hour` are then ignored |
| `--level <name>` | Starts in a level, without the main menu, as a ready-made human fighter. The name is that of its file, without `.bsp` |
| `--hour <0-24>` | Sets the time of day that each new game starts at; 12 if you leave it out |
| `--doors-give-up` | A blocked door goes back and stays there, instead of trying again and again |
| `--no-encounters` | Turns off [random encounters](systems/random-encounters.md#what-this-engine-does) |
| `--size <W>x<H>` | Plays in a window of this size, whatever the settings say |
| `--import-dir <dir>` | Where to keep the imported data |
| `--device <name>` | Which GPU to use, by a part of its name |
| `--validate` | Checks every Vulkan call with the validation layer |
| `--frames <n>` | Quits after that many frames, and leaves out the films at the start |

### The start screen

There is a field for the folder of each version, the Collector's Edition and Steam. Type the path, or press Browse to
pick the folder. A red line says what is wrong with a folder, for example that it has the other version.

- One version is enough. Leave the other field empty.
- **Main game** is the version that you play. If you have both, the main game can use parts of the other one, as with two
  folders on the command line.
- **Play** loads the main game. If that fails, the screen says why and you can choose again.

Your choice is kept in [`settings.json`](formats/configuration.md#what-this-engine-does) once the game has loaded. The
screen comes back by itself when a folder is no longer there, for example on a disk that is not connected. Folders on the
command line are used for that start only, and do not change your choice.

To change the main game later, press **change the main game...** at the top of [the window that Pause or MORE
opens](#settings). It works from the main menu only, so that you do not lose a game that you are playing. The start
screen opens with your folders filled in, and Play starts the version that you pick.

### The films

Before the main menu you see the logos and the intro, and before a new game the story. The end of the game and the credits
are films too. If you leave the main menu alone for about a minute, it plays the credits, the intro and the story.

- **Escape** ends a film. Each film at the start needs its own Escape.
- **Space** stops a film and lets it go on.

[The page of the main menu](systems/ui/main-menu.md#the-films) lists them all.

## Keys

These are the keys that the game comes with, by their place on a QWERTY keyboard. They are in
[`settings.json`](formats/configuration.md#what-this-engine-does), which is made from the original's own settings on the
first start. You can change all but O and Pause, in the game or in that file: [Options in the main menu](#settings) has
a page for the keys. All commands for moving are in [player movement](systems/player-movement.md#the-commands).

| Key | What it does |
|---|---|
| W, A, S, D or the arrows | Move |
| Mouse | Turns the player and looks up and down; with Ctrl held it circles the camera around the player |
| Mouse wheel, Delete, End | Moves the camera closer or further away |
| Space | Jumps |
| Shift in the Collector's Edition, E in Steam | Uses what is ahead, picks up what lies there, or talks to somebody |
| Left mouse button, Numpad 1 | Attacks, or casts the spell that is ready |
| Right mouse button, Numpad 3 | Raises the guard |
| Q | Swaps between the melee and the ranged weapon |
| R | Casts the last spell again |
| 1 to 8; in Steam 1 to =, and F1 to F12 | Uses [a quick slot](systems/ui/quick-slots.md#what-this-engine-does). In the pack of the Collector's Edition, puts the item under the pointer on the key |
| F | In the Collector's Edition, makes [a spell ready](systems/ui/quick-slots.md#the-quick-keys-of-the-collectors-edition-here) or puts it away. Q puts it away too |
| Tab | In Steam, goes to [the next target](systems/ui/hud.md#who-is-the-target) |
| E in the Collector's Edition, I in Steam | What the character carries |
| C | The character page; in Steam the equipment |
| V | In Steam, classes and skills. In the Collector's Edition, the settings of the mouse |
| B | Spells |
| L | Quests |
| ?, the key with the / | In the Collector's Edition, the help |
| Z | In the Collector's Edition, keeps the mouse from looking up and down, or allows it again |
| O | Opens or closes all doors of the level (for testing) |
| Insert, Home | [Saves, and loads](formats/engine-saves.md#what-the-game-program-does) the quick save |
| Pause | Opens the settings |
| Escape | Closes a window, ends a conversation, or clears the target in Steam. Otherwise it opens the menu, where you save and quit. If you give the menu another key, that key does all of this, and Escape still closes what is open |

## Settings

Options in the main menu opens [the page of the settings](systems/ui/options.md#what-this-engine-does) of your version,
with the difficulty, the random encounters, the mouse, the resolution and the volumes. What is grey there does nothing
yet. A new difficulty holds from the next game that you begin or load. Its button MORE opens the window below.

Its button KEYBOARD opens the page of the keys. Click on a field and press the new key, or Backspace to leave it as it
was. If another command had that key, it loses it, and the page says which one. Only the menu keeps its last key. DEFAULTS
brings back the keys that the game comes with.

Pause opens a window with the settings, while the game goes on. Every change applies at once and is saved in
`settings.json`:

- [the main game](#the-start-screen), from the main menu only;
- fullscreen, the resolution and the volumes;
- how far [the mouse](formats/configuration.md#the-mouse) turns you and whether its directions are reversed. In the
  Collector's Edition also whether it looks up and down at all, and how slowly the
  [camera](systems/camera.md#following-the-player) follows you;
- the fixes for [faults of the original](original-faults.md#fixed-with-a-setting), which are all off at first;
- which version's [rules](systems/rulesets.md) to use for movement, falls and breath, healing by itself, encounters,
  locks, loot, conversations and music;
- which look each [part of the interface](systems/ui/README.md#how-a-part-is-chosen) has, and whether the
  [compass](systems/ui/hud.md#the-compass-here) and the
  [cone over the target](systems/ui/hud.md#the-marks-over-the-target-here) are shown.

It also has a button that plays any [sound](systems/audio.md) by its number, for testing.

## The windows

Not all of the game's interface is built yet. Until it is, plain windows in English stand in for the missing parts, and
you can choose them in the settings for the others too. An open window takes the mouse and the keys, except where the
list says otherwise. Behind some of them [the world stands still](systems/ui/message-box.md#pausing-in-this-engine).

- **Main menu.** Each version has [its own](systems/ui/main-menu.md), with a new game, the saved games, the options and
  the way out. In the Collector's Edition the first two are behind SINGLEPLAYER. Grey entries are not built yet. The
  options open [the settings](#settings). You come back to the menu when you quit a game and at the end of the story.
- **New character.** Each version has [its own screen](systems/ui/new-character.md), where you see the hero, and choose its
  race, its class, its looks and one of five heraldries.
  - In the Collector's Edition, MAKE NEW CHARACTER leads through the steps: the looks, 10,000 points for attributes and
    skills, the heraldry and the name. CONTINUE goes on, and GO BACK returns to the step before and gives the points back.
    PLAY THIS CHARACTER starts the game.
  - In Steam everything is on one screen, with a few points for the attributes. DONE asks for the name, and then PLAY
    starts the game.
  - EXIT and Escape lead back to the main menu.
  - The plain window asks for the same but the points, which you spend in play.
- **The menu**, which Escape opens. In the Collector's Edition it has [ten
  slots](systems/ui/menus.md#the-menu-in-play-here) for each character, where you save under a name. In Steam it has a
  list, where you save as often as you like, load, and delete a game with a right click. The plain window saves the
  quick save. Quitting leads to the main menu. In Steam the game also [saves by
  itself](systems/ui/menus.md#the-autosave-here) when you go into a town or a dungeon, when you leave it and when you
  quit. Each character has one autosave.
- **The mouse**, in the Collector's Edition. V opens a page for how far the mouse turns you and looks up and down, for
  its Y axis reversed, and for the Y lock, which Z sets too. The changes apply when you close the page, and are saved.
- **The help**, in the Collector's Edition, is the game's own. It opens when a new game begins and with ?. A left click
  or W goes back a page, a right click or S goes on, and ?, Space or Escape closes it. It always names the keys that the
  game comes with, also after you have changed some.
- **Saved games** of all characters, with their level and when they were saved. Load Game of the main menu opens the
  list, and so does Home when your character has no quick save. Click a game to choose it, and click it again to load
  it. In the Collector's Edition the mouse wheel turns the page when there are more than ten. The plain list loads a
  game with one click, and is in the plain menu in play too.
- **Conversation.** Shows what was said, and your replies or the topics you can ask about. Topics you have asked
  about are darker, and the mouse wheel scrolls a long list. By the [rules](systems/rulesets.md) of the Collector's
  Edition you stand still, W and S scroll too, Space or Shift ends the conversation, and L alone opens a window. By those
  of Steam you can still move, and walking away or opening a window other than the bags and the equipment ends the
  conversation.
- **Quests**, as [the version you play lists them](systems/ui/quests.md#which-quests-are-listed), in the look of that version. A
  quest that an NPC gives you is shown at once.
- **What you carry.** The game shows [the pack or the bags](systems/ui/pages.md) of its version. The plain window lists everything with
  buttons to [use it or put it on](systems/inventory.md). At a lock or a trap you can also choose a lockpick there.
- **Spells** that you can [cast](systems/spells.md#what-a-cast-takes), from your book, scrolls, crystals, runes and gear, with
  their cost or the reason why you cannot cast them now. In the Collector's Edition you also mix potions here. A game of
  Steam shows [its spellbook](systems/ui/loot-and-spells.md#the-spellbook) instead: point at a spell to read what it
  does, and right-click it to cast it.
- **A letter** or a book. Shows its text when you pick it up, and again when you press it in the pack or the bags.
- **A body** that you search, with [what is on it](systems/treasure.md#what-the-dead-leave), under the rules of Steam for the
  loot. A game of Steam shows [its own window](systems/ui/loot-and-spells.md#the-loot-window). Click a thing to take it. Press
  Take All, or use the body again, to take everything. You can still move, and the window stays open until you press
  Escape or its cross, or the body is empty.
- **A lock or a trap.** The game shows [the lock screen](systems/ui/lock-screen.md) of its version. The plain window has the same
  [attempt](systems/scene-logic.md#the-screen-of-a-lock-or-a-trap) as text and buttons.
- **A Moon Bridge.** With the Moonstone in your pack, use the platform while you stand on it. The game shows [the
  page of the Moon Bridge](systems/ui/moon-bridge.md) of its version, with the [bridges that you
  know](systems/moon-bridge.md) and their runes. Pick the three runes of a bridge to travel there. On the page of
  Steam, press Activate after the third rune. The plain window has the same choice as text and buttons, and in a game
  of Steam it has Activate too.
- **Questions and errors.** The game shows [the message box](systems/ui/message-box.md#what-this-engine-does-with-a-box) of its version.

Some things are on the screen without a window:

- What you [received or learned](systems/inventory.md#what-this-engine-does) appears on [the bar](systems/ui/notices.md#the-message-bar) at
  the bottom in the Collector's Edition, with the damage that you do and the name of what you could use. Steam has [its own
  notices](systems/ui/notices.md#the-notices-of-steam-here), and numbers that rise over whom an attack hits.
- In the Collector's Edition, [the quick keys](systems/ui/quick-slots.md#the-quick-keys-of-the-collectors-edition-here)
  are on a panel under the pack. To put a spell, a potion or a scroll on one, point at it in the pack and press a key
  from 1 to 8. Click it on the panel to use it. A spell that attacks is only made ready by its key: the attack button
  then casts it, and the panel stays on the screen until you put the spell away with F or Q.
- In Steam, [the action bar](systems/ui/quick-slots.md#the-action-bar-of-steam-here) is at the bottom. While a window or
  a bag is open, click a slot to use it, drag an item onto one, take it off with a right click, and open the windows,
  the bags and the menu with its buttons.
- Your hit points are in [the status bar](systems/ui/player-frame.md#the-status-bar) or, in Steam, [the player
  frame](systems/ui/player-frame.md#the-player-frame). The plain version is a line at the lower left.
- In Steam, [the frame beside yours](systems/ui/hud.md#the-target-frame-here) shows whom you fight or speak to. The
  colour of the level says how strong a foe is: green is weaker than you, yellow about as strong, and red stronger.
- When you are dead you cannot save. Home loads your last quick save.
- What an NPC says in passing is shown in [a box at the top](systems/ui/conversation.md#the-box-of-a-remark) until 2 seconds
  after it [has finished](systems/audio.md#speech).
