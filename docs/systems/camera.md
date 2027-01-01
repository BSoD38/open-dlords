# The camera

This page explains how the game's camera sees the world and how it follows the player. `odl::camera` implements this
page, for [the viewer](../viewer/README.md#the-camera) and [the game](../playing.md).

**Source:** the code of the Collector's Edition (1.5C), and the addresses belong to it. What is known to differ in Steam
is under [the two versions](#the-two-versions).

## The perspective

The game projects a point with its own arithmetic. Take a point that is `x` to the right of the camera, `y` above it and
`z` in front of it. It appears on the screen at this position (`0040cb70`):

```
centre x + x / z × s        centre y − y / z × s        s = max(width, height) / zoom
```

Here width and height are the size of the view in pixels. `s` is the focal length in pixels, which is the distance of
the screen from the camera. The game computes `s` whenever the zoom is set: it divides the width and the height by the
zoom and keeps the larger result (`00460ab0`).

So the zoom alone fixes the horizontal field of view, the width of the view, whatever the aspect ratio of the screen:

```
width of the view  = 2 × atan(zoom / 2)
height of the view = 2 × atan(zoom / 2 × height / width)
```

These formulas are for a screen that is wider than high. On a screen that is higher than wide the two are swapped.

## The zoom

The zoom is 1.6. The loader sets it with every segment it loads (`0043a630`, by way of `0040cbf0`). The routines that
set up a camera of their own set it too, such as the routine that draws [the sky](sky-drawing.md#drawing-order)
(`0051b5c0`).

The game keeps a copy of the zoom at `00604a58`. Only one routine writes there (`0049ca10`). This routine answers the
keys that change settings of the view in steps. While a flag is set (`006a3470`), two of these keys change the zoom:

- one takes a tenth off, down to a tenth at the lowest,
- the other adds a tenth.

No routine was found that sets the flag. The [commands](../formats/configuration.md#commands) of the two keys,
`+cam_zoomin` and `+cam_zoomout`, also have no key unless the player binds one by hand. So the zoom does not change in
play.

| Aspect ratio | Horizontal field of view | Vertical field of view |
|---|---|---|
| 4 to 3 | 77.3° | 61.9° |
| 5 to 4 | 77.3° | 65.2° |
| 16 to 10 | 77.3° | 53.1° |
| 16 to 9 | 77.3° | 48.5° |

## Following the player

While the player walks, the camera stays behind the player and above them (`0051c1c0`). Lengths are in world units.
Angles are in units of 1024 to the full turn. This section is about the Collector's Edition. [The camera of
Steam](#the-two-versions) moves at other speeds.

The camera goes round a **focus**, a point 1580 above the player's feet:

- The camera is at the distance that the player has set. The distance is 2432 each time a segment has loaded
  (`0043a630`), and can be from 1024 to 8192. A press of Delete or End, or a notch of the mouse wheel, changes it by 256
  (`0049c910`).
- The camera is behind the player, as given by the player's heading.
- The camera is above the focus, as given by the player's pitch. When the player looks up, the camera goes down by only
  half of that angle, so that it does not end up in the ground.
- The camera looks at the player, at 0.825 of the player's height.

The camera does not reach its new position at once. Each part of the position closes in on its target value. The
difference shrinks by a factor of e in this many seconds:

| Part | Seconds |
|---|---|
| The direction the camera stands in | 0.125 |
| How high the camera stands | 0.083 |
| The distance the player sets | 0.13 |
| The distance the camera has | 0.25; 0.07 on a lift |
| The camera's place | 0.07; 0.036 on a lift |
| How far up or down the camera looks | 0.04; 0.25 on the overworld's ground |

On its first frame the camera takes its target position at once. It does the same when the player is more than 16,384
from where the player was.

The player can set how slowly the camera follows, with the option [camera
smoothing](../formats/configuration.md#options) from 0 to 100. The times in the table apply at 50, the value that the
game ships with. Let `s` = (100 − smoothing) / 50. Then the smoothing changes the times like this:

- From 50 up, the times of the first two rows are divided by (1 + `s`) / 2. At 100 they are twice as long.
- Below 50, the times of the first two rows are divided by `s`⁵. At 0 they are next to nothing.
- Below 50, the time of the last row is also divided by 1 + 4 × (50 − smoothing) / 50.

The camera also reacts to its surroundings:

- **Something in the way.** The game checks five lines from the focus to the camera's place: one to the middle of what
  the camera sees and one to each of its corners, 200 off. The lines go 200 past that place (`0050c4d0`). Walls, doors
  and props stop the lines, and the camera stays 200 in front of the nearest hit. When the camera is nearer than it
  should be, the camera and its focus go up, so that the camera looks over the player's shoulder and not into the
  player's back. The nearer the camera is, the higher they go, by 768 at most.
- **A ceiling** over the player lowers the focus. The game checks the way up to the focus, starting 512 above the feet.
- **The ground** of the overworld keeps the camera 256 above it.
- **Water.** The camera and its focus stay 200 away from the surface of the water. They are under the surface once the
  whole player is under it, and above the surface until then.
- **Swinging.** Moving the mouse with Control held turns the camera round the player. When the player lets go of
  Control, the camera swings back, by a tenth a frame. While the camera swings it is farther away, by 1024 at most.

## The two versions

The Steam version has the same arithmetic (`00476e40`) and a zoom of 1.3. Its loader passes the kept copy of the zoom
(`00786474`), not a number of its own. The routine of the view keys (`004b4aa0`) changes that copy only in a mode that
is never set, so the zoom stays 1.3.

| Aspect ratio | Horizontal field of view | Vertical field of view |
|---|---|---|
| 4 to 3 | 66.0° | 52.0° |
| 5 to 4 | 66.0° | 54.9° |
| 16 to 10 | 66.0° | 44.2° |
| 16 to 9 | 66.0° | 40.2° |

When the Steam version finds no `config.dat`, it uses the size of the desktop as its screen size, as a line of its log
says. On a wide screen it therefore shows less of the world from top to bottom than on a 4 to 3 screen, and no more from
side to side.

The camera that follows the player has speeds of its own in Steam (`00540370`). The direction it stands in and how high
it stands both close in on their targets by a factor of e in 0.2 seconds.

**The camera smoothing does nothing in Steam.** The options have a slider for it, and the camera works out a speed from
its value with the formula of the Collector's Edition. But no instruction reads the result (`0078cf6c`).

## What this engine does

`odl::camera::vertical_field_of_view` gives the vertical field of view for a zoom and the aspect ratio of a frame.
`collectors_zoom` and `steam_zoom` are the two zoom values.

Nothing here widens the field of view on a wide screen. A setting that keeps the vertical field of view of a 4 to 3
screen and shows more at the sides is for [later](../roadmap.md#phase-4-beyond-the-original).

`odl::camera::FollowCamera` follows a player character. It is the camera of the Collector's Edition, in a game of Steam
too. The follow camera works by elapsed time, where parts of the game's camera work by frames. It therefore moves the
same at any frame rate. It does not yet know that a player is on a lift. The distance that the player has set goes back
to 2432 when a game begins or is loaded, but not when the player goes to another segment.

`odl::camera::Handling` has the camera smoothing and the two settings below. A change applies from the next frame on. A
game of Steam always has the speeds of a smoothing of 50.

When something is in the way, the follow camera decides how far to raise itself from the room that it would have without
being raised. The game uses the distance that the camera actually has. With the game's rule, the camera jumps to and fro
at a wall that it can see over only when raised: it moves back over the wall, comes down as it does so, and is cut off
again.

### The two settings

Two of the fixes in [`settings.json`](../formats/configuration.md#what-this-engine-does) make the camera behave like
the camera of a present-day game. Each fix is off unless the player turns it on, applies to both versions, and works
without the other.

- **`orbit_camera`.** The mouse turns the camera round a player who stands still, and the player keeps their heading.
  The camera stays where it was turned to, at the same distance.
  - Once the player moves or jumps, the player faces away from the camera at once, and from then on the mouse turns
    both. The keys to the side and back do what they always do from that heading.
  - An attack, a raised guard, a cast and the key that uses things turn the player the same way, as each of them goes by
    the player's heading. A player who cannot turn, as in a jump or while staggering, turns once they can.
  - With Control held, the camera goes round a moving player without turning the player.
  - The camera smoothing works as it does without this fix, also while the camera goes round a player who stands still.
- **`stiff_camera`.** These take their target values at once: the direction the camera stands in, how high it stands,
  its place and how far up or down it looks. The distance that the player sets, the way back from an obstacle and the
  raise over it are eased as before. The camera smoothing changes nothing then, whatever its value. Without this fix it
  does not go that far: at a smoothing of 0 the place is still eased.

## Open points

- Of the camera of Steam, only what the smoothing does and the two speeds above were read. How it deals with the
  distance, walls, ceilings and water was not compared.
