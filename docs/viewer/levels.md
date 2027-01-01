# Levels in the viewer

```sh
dlview "/path/to/Dungeon Lords" --level Inn21
```

`--level` names a level by its `.bsp` file in the install, with or without `.bsp` and case-insensitively. The viewer
shows:

- the walls of the level, with their textures and the light of the level's lightmaps, both mapped as the game maps them
  ([systems/level-drawing.md](../systems/level-drawing.md));
- the light that props such as torches paint on the walls
  ([systems/level-drawing.md](../systems/level-drawing.md#the-light-that-props-paint));
- the props that the level's object file places in it, each with the transform that the game gives it
  ([systems/model-drawing.md](../systems/model-drawing.md#the-transform-of-a-prop)) and lit by all the lights of the
  level that reach it ([systems/model-drawing.md](../systems/model-drawing.md#what-this-engine-does));
- the level's monsters and items;
- a camera that flies through all of it.

The props need [the import](README.md#data-imported-from-the-game). With `--no-props` the viewer needs nothing from the import, and shows
the walls as the level's files light them. A level can be in several
[segments](../formats/tables/segment-table.md#the-segments). The viewer then shows the segment with the object file of
the same name, or else the first segment.

The level's doors start shut, as its files have them, until F opens them. Each door then slides or rotates the way the
game moves it ([systems/level-drawing.md](../systems/level-drawing.md#doors)), and a prop is lit by a light that an open
door no longer occludes. In the game an event moves a door, at the speed that its trigger gives it. The events that the
viewer runs also move doors, as the camera sets them off. F moves all the doors of a level together, at the speed that
most of the game's triggers give. A door that rotates without end rotates for as long as the doors are open.

A prop starts switched off, as the game makes it: a chest is shut and a lever is up. It loops the animation that it
starts in ([systems/prop-animation.md](../systems/prop-animation.md)): the blades of a trap swing, a water wheel turns.

U uses the prop ahead of the camera. That turns the prop on, and using it again turns it off: a chest opens, a lever
goes down and comes back up, and a crate or a barrel falls apart as its second model. Using a prop also sets off what
the game's [scene logic](../systems/scene-logic.md) makes of it: other levers move with the first, and creatures wake. A
switch that has no animation to show for it, or is not drawn at all, such as the lock of a door, works too. No switch
needs its key. A prop that nothing comes of in the game, or that is done with, such as an open chest, still turns on and
off.

K turns on every prop of the level that can be turned on, and `--props-on` shows a level with all of these on. Both only
show the props that way, and nothing comes of it. The viewer puts a broken crate back together, which the game never
does.

Water and lava are drawn as the game's shaders draw them
([systems/level-drawing.md](../systems/level-drawing.md#water)):

- a reflection of an environment map, which the level's segment names in the install's `waterart` folder,
- perturbed by a bump map of waves that scrolls and rotates,
- lit by the level's lightmap,
- and alpha-blended over what is under it.

Which segment a level is in comes from [the import](README.md#data-imported-from-the-game). With `--no-props`, which imports nothing, the
water reflects the sky image that the game starts with. If an image cannot be read, the viewer says so and shows the
level without its water.

The camera carries the light that a player character carries
([systems/level-drawing.md](../systems/level-drawing.md#the-light-the-player-carries)), as if it were the eyes of a
character who looks where the camera looks. One warm light falls on the walls and the water a little ahead, and a wall
stops it. A second light over the head lights the props. The light flickers as the game's does, sixty times a second.

The level lies in its fog ([systems/level-drawing.md](../systems/level-drawing.md#fog)). The fog is black in a closed
level and has the colour of the hour in a level under the sky. Where nothing is drawn, the window has the colour of the
fog. The colour of the player's light and the end of the walls' fog range are those of the version being shown. The
viewer takes it to be the Steam version where the install has `DLSteamEdition.exe`, a file that it looks for and does
not open. The fog comes from [the import](README.md#data-imported-from-the-game), so with `--no-props` there is no fog.

A level under the sky has [the sky](README.md#the-sky) over it, where its walls leave the view open.
Which levels those are comes from the import too.

The monsters that the level's object file places are where the game puts them
([systems/monsters-and-items.md](../systems/monsters-and-items.md)). Each monster is the body type of its kind, has the
heading that it is placed with, and is set down on the floor under it unless its record keeps it where it is. A monster
plays the animation that the game starts a creature in, and all monsters of one body type are in the same pose.

A monster that is awake then wanders by the level's waypoints, or goes where its script sends it, as an innkeeper does
behind the counter ([systems/creature-behaviour.md](../systems/creature-behaviour.md)). On its way it goes
[around the props and the other creatures](../systems/creature-behaviour.md#going-around-obstacles). The light on it changes
smoothly as it moves. What the monsters do is the same each time a level is shown first, and in a `--shot` after the
same `--seconds`.

The items lie at their stored positions, each shown as the model of its item. Monsters and items are lit by the level's
lights in the same way as a prop that has no light factors of its own. A monster that the game spawns unseen is skipped
until it comes out.

The creatures treat the camera as a player character who stands under it, with the camera 144 level units above the
character's feet. A monster that [notices](../systems/creature-behaviour.md#noticing) the camera comes after it, stops
where it could strike, and stays with it. It does nothing else, because there is no fighting yet. The camera can fly and
go through walls, so a monster may have no way to reach it.

Dormant monsters [wake as in the game](../systems/creature-behaviour.md#waking):

- by the events that the camera sets off as it enters an area or uses a prop,
- out of the ground as the camera comes near,
- or by their scripts.

Characters greet the camera as far as they can without words, and U speaks to the character ahead, which turns a chest
that is a mimic into what it really is. 0, or `--unnoticed`, makes all creatures go about as if nobody were there.

A monster wears and holds what the gear of its record gives it
([systems/monsters-and-items.md](../systems/monsters-and-items.md#what-a-monster-wears-and-holds)):

- Each piece is at the bone of the body that the game attaches it to.
- A head piece is worn in place of hair on the body's own skeleton.
- A body that the game dresses like the player has the hair of its body type, and the textures of the armour that it
  wears in place of its own textures.
- An ogre with hair has a head with hair, and a marked man has his scar.

Every second monster is drawn mirrored, as the game draws it. The game rolls for each piece of gear. The viewer makes
its own rolls, which come out the same each time, so a monster may wear a different one of the items that its record
allows than it does in a particular game.

| Option | Does |
|---|---|
| `--waypoint <number>` | Places the camera at that waypoint of the level, a little above it, looking along its first link. Without it the viewer takes the first waypoint that leads to another; some levels begin with waypoints outside their walls that lead nowhere |
| `--at <x>,<y>,<z>` | Places the camera at that position, in the level's units |
| `--yaw <degrees>`, `--pitch <degrees>` | Looks that way: from the level's Z towards its X, and above the horizon |
| `--fov <degrees>` | The vertical field of view of [the camera](README.md#the-camera), from 1 to 179. Without it, the game's |
| `--unlit` | Shows the walls without their light, and the props in one distant light of the viewer's own |
| `--light-alone` | Shows the light on white walls |
| `--light-where-taken` | Offsets the lightmap by a quarter of a sample, to where the level compiler computed it ([systems/level-drawing.md](../systems/level-drawing.md#lightmap-coordinates)). The game draws it without that offset |
| `--no-props` | Shows the walls alone, and imports nothing |
| `--no-monsters`, `--no-items` | Shows every level without its monsters or without its items |
| `--no-gear` | Shows the monsters without what they wear and hold, their bodies as the models have them |
| `--unnoticed` | Has the creatures go about as if nobody were there |
| `--doors <0-1>` | Shows every level with its doors that far open: 0 for shut, 1 for open |
| `--props-on` | Shows every level with all props on that can be turned on: chests are open, levers are down, crates are broken |
| `--no-water` | Shows every level without its water |
| `--no-player-light` | Shows every level without the light the player carries |
| `--launch <effect>` | Launches an [effect](effects.md) from the camera as the level is shown: `fire`, `bolt`, `shadow`, `orb` or `swirl`, or the game's number of a kind. Not with `--no-props`: an effect needs [the import](README.md#data-imported-from-the-game) |
| `--emit <kind>` | Makes a [particle emitter](effects.md) of a kind of the effect table ahead of the camera as the level is shown. Not with `--no-props` |
| `--no-fog` | Shows every level without its fog, on the viewer's own background |
| `--no-sky` | Shows a level under the sky without its sky |
| `--hour <0-24>` | The hour that sets the fog colour and the sky of a level under the sky. Noon without it |
| `--weather <0-3>` | The weather of the Steam version's [sky](README.md#the-sky), from fair to overcast. Fair without it |
| `--seconds <s>` | With `--shot`: how long the level has run, for its water, the animations and the scrolling textures of its props, the clouds over it, an effect of `--launch` and, with `--doors`, a door that rotates without end. 3,600 at most |

`--shot`, `--size`, `--device`, `--devices`, `--validate` and `--frames` work as for a model.

| Input | Does |
|---|---|
| The keys where W, A, S and D are on a QWERTY keyboard | Forwards, left, backwards, right, whatever the keyboard's layout |
| Those of Q and E | Down, up |
| Shift | Four times as fast |
| Wheel | Faster, slower |
| Drag with the left button, the arrows | Looks around |
| N, P | Moves the camera to the next or the previous waypoint |
| Page Up, Page Down | The previous or the next level, skipping those that cannot be shown |
| R | Back to where the camera entered the level |
| L | The walls with their light, without it, the light alone. Without it the props are lit by one distant light of the viewer's own |
| M | Offsets the lightmap to where it was computed, or back |
| O | The props, shown and hidden |
| X | The monsters, shown and hidden |
| J | What the monsters wear and hold, with the texture swaps on their bodies, shown and hidden |
| I | The items, shown and hidden |
| F | Opens the level's doors, or shuts them |
| 0 | Makes the creatures stop noticing the camera, or notice it again |
| U, Enter | Uses the nearest prop that the camera looks at from within 640 level units, which turns the prop on or off. If an NPC is nearer, speaks to the NPC |
| K | Turns on every prop that can be turned on, or turns them all off once they are all on |
| H | The water, hidden and shown |
| T | The light the player carries, off and on |
| 1, 2, 3, 4, 5 | Launches an [effect](effects.md) from the camera: a fire missile, a bolt, a shadow missile, an orb, a swirl |
| G | The fog, off and on |
| Y | The sky of a level under it, hidden and shown |
| Home, End | The previous or the next weather of the Steam version |
| Escape | Leaves |

The window's title shows:

- the level's name and the number of faces drawn;
- what is shown of the light, when that is not what the game shows;
- how many of the props were visible in the last frame, and how many of the props that can be turned on are on;
- the number of monsters and of items, and whether they are hidden;
- how many monsters have noticed the camera, or that the creatures do not notice it;
- whether the monsters are without their gear;
- the number of doors and whether they are open;
- whether the level has water, and whether the player's light or the fog is off;
- how many effects are alight and how many particles there are;
- whether the level is under the sky and, with the Steam version, the weather;
- the camera position, which `--at` takes.

What is not there yet:

- The gamma that the game sets on the display. Away from the player's light, a level is only as bright as its lightmaps
  make it.
- The lights of the objects that the game's events set circling.
- Things in a door's way: the viewer's doors go through anything.
- What a chest holds, what a trap does, and most of what events do. Of the scene logic, the viewer only runs what
  [wakes creatures and moves switches and doors](../systems/scene-logic.md#what-this-engine-does).
- The sprites that go with a prop. A prop's flame is drawn, as the [emitter](effects.md) that the prop carries, and so
  are the leaves of a tree in a pot.
- What a monster does once it has reached somebody, what an NPC has to say, and creatures noticing each other.

Props that the game makes without drawing them, or that are switched off, are not drawn. The emitter of a switched-off
prop is still drawn. An [event](../systems/effects/carried-emitters.md#an-event-changes-a-prop) shows a prop that was
made without being drawn, and hides it again. A prop whose model the install has no file for is skipped, and the viewer
says how many props were skipped. The Steam version has such props in its level `BSP_BLANK`.

Monsters and items that the viewer cannot make or draw are also left out and counted.
