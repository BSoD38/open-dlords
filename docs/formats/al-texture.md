# AL8 and AL4 textures

The game uses these textures for effects, billboards and the moon. They are in `efxgfx/`, `sprites/`, `sky/` and
`roadway/`. One file holds an array of frames that all have the same size: the animation frames of an effect, or the
phases of the moon.

| Offset | Type | Meaning |
|---|---|---|
| 0 | char[4] | `" 8LA"` or `" 4LA"` (the bytes `20 38 4C 41` / `20 34 4C 41`) |
| 4 | u32 | Frame count `n` |
| 8 | u32 | Width |
| 12 | u32 | Height |
| 16 | `n` × u32 | Offset of each frame from the start of the file |
| 16 + 4`n` | bytes | Frames, back to back, rows top to bottom |

Pixels:

- **AL8**: 4 bytes per pixel in B, G, R, A order (Direct3D `A8R8G8B8`).
- **AL4**: one u16 per pixel, `A4R4G4B4` (alpha in the top nibble).

There are no mipmaps and no compression.
