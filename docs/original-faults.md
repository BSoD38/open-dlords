# Faults of the original games

What is broken, unfair or awkward in the original, and what this engine does about it.

The engine plays like the original by default, faults included. A fix is a setting that is off until
the player turns it on. The last two sections are the exceptions. Most of these faults were found by reading
the code, and have not been confirmed in the running game yet.

When you come across a new one, add a line here and explain it on the page of its system.

## Fixed, with a setting

| Setting | What is wrong without it | Version |
|---|---|---|
| `run_diagonally` | Holding forward and a sideways key makes the player run almost straight ahead and slide sideways. With the setting the body turns 45 degrees, as in Steam ([details](systems/player-movement.md#what-this-engine-does)) | Collector's Edition |
| `tilt_under_water` | A player who hovers and fights under water does not lean towards where they look ([details](systems/player-movement.md#what-this-engine-does)) | Both |
| `orbit_camera` | The camera cannot circle a player who stands still ([details](systems/camera.md#the-two-settings)) | Both |
| `stiff_camera` | The camera lags behind the mouse ([details](systems/camera.md#the-two-settings)) | Both |
| `damage_stops_healing` | Players keep healing while they drown, burn or bleed, so they hardly ever drown ([details](systems/statuses.md#healing-by-itself)) | Steam |
| `attacks_break_props` | An attack often leaves the crate or barrel in front whole: when loot, a corpse or somebody to talk to is nearer, when a foe is in sight ahead, or when the swing began a step too far away ([details](systems/prop-animation.md#a-prop-that-breaks)) | Both |
| `goblin_mage_footsteps` | The goblin mage, body type 155, walks without a sound, although the game has footsteps for it ([details](formats/tables/animation-sounds.md#what-is-in-it)) | Both |

A door that crushes somebody comes back again and again, and can kill a creature that is stuck in the
doorway. The game program has the option `--doors-give-up` for it, which still has to become a setting
([details](systems/player-movement.md#doors)).

## Wrong in the Collector's Edition, right in Steam

The fix would be Steam's rule.

- A trap still goes off after the automatic attempt has opened it
  ([details](systems/scene-logic.md#the-steam-version)).
- A creature that changes weapons in the middle of a throw throws its sword
  ([details](systems/combat/README.md#oddities-of-the-original)).
- A much stronger attacker hits less often, and one random number decides both the parry and the armour
  ([details](systems/combat/README.md#oddities-of-the-original)).
- Random encounters in a level use the monster's own spacing and crowd limit only after the first creature of
  that kind has appeared ([details](systems/random-encounters.md#the-cells)).
- Blindness never wears off ([details](systems/statuses.md#oddities-of-the-original)).
- Quest 81 disappears from the quest log once its monster is dead
  ([details](systems/ui/quests.md#which-quests-are-listed)).
- The message bar shows one text at a time, and a new text replaces the one that is waiting
  ([details](systems/ui/notices.md)).

Steam also moves differently, and it is not settled which of these are fixes:

- The keys turn the player at once instead of gradually.
- Running sideways turns the body by 90 degrees instead of sidestepping, and the player can walk backwards at an
  angle ([details](systems/player-movement.md#the-steam-version)).
- A lift looks for its rider from 1 unit above the feet to 32 below, instead of 4 below
  ([details](systems/scene-logic.md#the-steam-version)).

## Wrong in the Collector's Edition

- The player gains a level only when they open the character page
  ([details](systems/character-growth.md#oddities-of-the-original)).
- Healing builds up while the player is at full health
  ([details](systems/statuses.md#oddities-of-the-original)).
- 33 spells use up their charge and do nothing, and Unpetrify does not cure petrification
  ([details](systems/spells.md#oddities-of-the-original)).

## Wrong in Steam

- A single slowness or fire uses up all of Divine Aura
  ([details](systems/statuses.md#oddities-of-the-original)).
- Healing and mana come back faster at a low rate than at a slightly higher one
  ([healing](systems/statuses.md#oddities-of-the-original), [mana](systems/spells.md#oddities-of-the-original)).
- Two bonuses on gear are shown or stored but never used ([details](systems/combat/README.md#oddities-of-the-original)).
- A bonus to the attack delay makes the weapon slower ([details](systems/inventory.md#oddities-of-the-original)).
- The Sword of Flame can be returned for 500 gold again and again until the conversation ends
  ([details](systems/npc-scripts.md#instructions)).
- Texts with marked words have an empty line before every line after the first paragraph mark
  ([details](systems/ui/quests.md#how-a-text-is-broken-into-lines)).
- The scroll thumb beside the topics of a conversation never moves
  ([details](systems/ui/conversation.md#the-window-of-steam)).
- The page of the keys does not scroll, so seven commands cannot get other keys there
  ([details](systems/ui/options.md#the-keys-in-steam)).
- The slider for the camera smoothing does nothing ([details](systems/camera.md#the-two-versions)).

## Wrong in both

- Missiles have no weight, and sink at a steady rate once they have missed. Arrows fly on through the armour
  that stopped them, and monsters shoot each other
  ([details](systems/combat/README.md#oddities-of-the-original)).
- A creature still lets go of its arrow after it has been knocked back. Nobody runs out of arrows or throwing
  weapons. The goblin ballista looks unloaded until its target is in range
  ([details](systems/combat/README.md#oddities-of-the-original)).
- Five body types attack with an action that they have no animation for
  ([details](systems/combat/README.md#oddities-of-the-original)).
- A creature leaps lower while the player it follows is not holding the forward key
  ([details](systems/creature-behaviour.md#leaping)).
- A thief that steals 501 to 1,000 gold carries a scroll instead of a pile of gold
  ([details](systems/creature-behaviour.md#stealing)).
- An explosion pushes less far at a higher frame rate ([details](systems/event-instructions.md#pushing-creatures-away)).
- The event that needs the Totem of the Tree may not find it again after the player has been away
  ([details](systems/event-instructions.md#items)).
- Closing a conversation at a question picks an answer for the player: the last one in the Collector's Edition,
  the first one in Steam ([details](systems/ui/conversation.md#when-it-opens-and-closes)).
- Quests 4, 71 and 73 end only when the player opens the quest log after reaching the goal, and two NPCs talk
  differently until then ([details](systems/ui/quests.md#opening-the-log-changes-three-quests)).
- A conversation cannot be scrolled back ([details](systems/ui/conversation.md#what-was-said)).
- The eighth race, Grendol, which no player can choose, has no cries: its sounds would come after the end of the
  list. Here they are silent too ([details](systems/audio.md#the-players-voice)).

## Drawn wrongly

Each of these would be a setting too.

- Transparent triangles are sorted front to back instead of back to front. The renderer can already sort them
  correctly ([details](systems/model-drawing.md#drawing-transparent-groups)).
- Lightmaps are shifted by a quarter of a sample. The renderer can already correct it
  ([details](systems/level-drawing.md#lightmap-coordinates)).
- The light that a prop paints on walls also reaches the far side of the wall, and is off by half a step
  ([details](systems/level-drawing.md#the-light-that-props-paint)).
- Levels under the open sky have no moon and no stars in the Collector's Edition, and their clouds are not lit by
  the daylight ([details](systems/sky-drawing.md#where-there-is-a-sky)).
- After 13 actions of creatures, and when props talk, the model sinks towards its rest pose for a moment
  before the next animation ([details](systems/creature-animation.md#blending)).

## Already better here

These shortcomings of the interface and of the Moon Bridges are not copied, in either version, and there is no setting
for them. Some of the windows are not built yet, so check this list when they are.

- Behind a page or a menu only the decisions of the creatures stop: one that was running runs on the spot, missiles fly
  on, and poison and fire still hurt. Here the whole world stops
  ([details](systems/ui/message-box.md#pausing-in-this-engine)).
- The quest log of the Collector's Edition cuts off everything after line 28. Here the mouse wheel scrolls it
  ([details](systems/ui/quests.md#the-quest-log-of-the-collectors-edition)).
- The quest log of Steam has an empty second page when there are exactly 16 quests. Here it does not
  ([details](systems/ui/quests.md#what-a-click-does)).
- Escape does not close Steam's quest popup or the text of an item. Here it does
  ([details](systems/ui/quests.md#the-popup-of-steam)).
- No key closes Steam's page of the Moon Bridge, which has only LEAVE and its cross for that. Here Escape closes it
  ([details](systems/ui/moon-bridge.md#what-this-engine-does)).
- Where Steam's loot window lies over a slot of a bag, the hidden slot takes the click. Here the window on top takes it
  ([details](systems/ui/loot-and-spells.md#how-it-shares-the-screen)).
- A click in a conversation, or leaving it, does not stop the voice. The next lines of the NPC wait for it, and the
  remarks of all others wait with them: the guard at the gate of Fargrove holds up the goblin for 9 seconds. Here the
  click cuts the voice off ([details](systems/audio.md#speech)).
- The mouse wheel does nothing on the topics of a conversation. Here it scrolls them
  ([details](systems/ui/conversation.md#the-window-of-the-collectors-edition)).
- The menu of the Collector's Edition overwrites a saved game, or quits, without asking. Here it asks
  ([details](systems/ui/menus.md#what-a-click-does)).
- All characters of the Collector's Edition share ten saved games. Here each character has ten
  ([details](systems/ui/menus.md#the-menu-in-play-of-the-collectors-edition)).
- Steam deletes the old saved game before it writes the new one, so a crash can lose both. Here the new file is
  complete before the old one goes ([details](systems/ui/message-box.md#every-use-of-it)).
- The mouse pointer is 32 pixels wide on every screen. Here it grows with the screen
  ([details](systems/ui/hud.md#the-mouse-pointer)).
- A departure from the Moon Bridge of Fargrove has its effect and its two sounds some 229,000 units away from the
  bridge, where nobody sees or hears them: inferred from the code. Here they are at the bridge
  ([details](systems/moon-bridge.md#the-departure)).

## Planned for multiplayer

At each new session the original loses what the other players have seen of the maps, and the Collector's Edition
loses their quick keys too
([details](formats/saved-games.md#what-the-other-players-of-a-network-game-lose)). Here the host will
keep both ([multiplayer](systems/multiplayer.md)).
