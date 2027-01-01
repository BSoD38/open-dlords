# Drawing the UI

How the games and this engine get the art, the text and the fonts of the interface on the screen.

Part of [the UI](README.md), which lists the other pages on the subject.

## Transparency

Both versions treat transparent pixels in the same three ways, with the same key colour:

| Way | Collector's Edition | Steam version |
|---|---|---|
| Nothing is transparent | Bitmaps loaded by `004024e0`, at 53 places | Kind 0, read by `004045f0` |
| Pixels of pure green are transparent: red 0, green 255, blue 0 | Bitmaps loaded by `004027e0`, at 85 places, 82 of which name the green | Kind 1, read by `00404760` |
| The fourth byte of each pixel sets its transparency | | Kind 2, read by `00404940`, of bitmaps of 32 bits |

The Collector's Edition keeps a bitmap in the 16 bits of its screen. There, a pixel of 0 shows nothing, so a pixel that
is not of the key colour and would be 0 becomes 1. Both of its loaders brighten the colours by the brightness setting,
as [the palettes of the fonts](../../formats/fonts.md#palettes) are brightened. Steam's three loaders leave the colours
as they are.

## Size on the screen

- **The Collector's Edition draws one texel as one pixel**, whatever the size of the screen (1.5C `0048bca0`, which
  copies every pixel that is not 0). So its interface looks smaller on a larger screen. A piece is placed from an edge
  of the screen. For example, the right and lower edges of the page of a conversation are 8 pixels inside those of the
  screen (1.5C `0043de40`), and the status bar of a player starts at the left edge (1.5C `00438ba0`).
- **Steam's interface grows with the screen.** It is laid out on a screen of 1,280 × 1,024. This layout covers an area
  of the real screen that is as high as the screen and never wider than 4:3: the width of the area is the smaller of the
  screen's width and four thirds of its height.
  - The routine that draws a rectangle of a texture is given the middle of the rectangle (steam `00477930`).
  - It multiplies the height and the vertical position by the height of the screen over 1024, and the width and the
    horizontal position by the width of the area over 1280 (steam `00461030`, `00460ef0`). It rounds each of them to the
    nearest pixel.
  - One global places the area on a wider screen: at the left with −1, in the middle with 0, or at the right with 1
    (steam `007ec410`).
  - The text is [placed the same way](../../formats/fonts.md#how-the-game-loads-and-draws-them).
- **So Steam's art has its true shape only on a screen of 5:4.** On a screen of 4:3 or wider, everything is a fifteenth
  wider than its bitmap: at 1,920 × 1,080 a texel is 1.125 pixels wide and 1.055 high.

## How Steam blends and filters

Steam draws a rectangle of a texture (steam `00414a40`, with the states of `00413fc0` and `00411250`) and the glyphs of
a text (steam `004156f0`) in the same way:

- the texture is blended over what is already drawn by its alpha: the source times its alpha, the target times one minus
  that alpha. Pixels with an alpha of 0 are not drawn at all;
- the colour of the texture is multiplied by the colour of the vertices, which is white for
  a rectangle and the colour of the text for a glyph;
- a rectangle is filtered linearly. A text is filtered too, except when [its font is not filtered and it is drawn at its
  own size](../../formats/fonts.md#how-the-game-loads-and-draws-them);
- the depth is neither tested nor written.

## Drawing in this engine

`odl::ui` holds the code that needs no graphics device, and `odl::render::SpriteRenderer` draws the result.

- `ui::read_art` reads a bitmap of the interface in one of the three ways above, which `ui::Transparency` names. It
  gives a texture whose colours are multiplied by their alpha. A pixel that shows nothing is therefore black, and leaves
  no green at a filtered edge. `ui::premultiply_to_add` makes a texture that adds its light to what is under it.
- A `ui::Sprite` draws a rectangle of a texture, given in texels, over a rectangle of the screen, given in pixels from
  the top left corner of the screen. The texture is sampled at the nearest texel or filtered. The colour of the sprite
  multiplies each texel, and the alpha of that colour lets what is under the sprite show through.
- `SpriteRenderer::draw` draws a list of sprites in the order of the list, after the scene and whatever the depth of the
  scene. Each sprite is blended over what is there. A sprite never takes in the texels beside its rectangle, even when
  filtered, since Steam's textures hold several widgets side by side.
- Every texture has its mip levels, and a sprite of `Filter::Trilinear` blends them. This filter is for a sprite that is
  drawn smaller than its texture, which would otherwise flicker as it moves. Such a sprite does take in the texels
  beside its rectangle, so it has to be a whole texture.
- `SpriteRenderer::set_texture`, called with the number of an existing texture, puts the new image in that texture's
  place, between two frames.
- `ui::pack` (`engine/ui/atlas.h`) puts images side by side in one image, each in a cell of a grid, and says where each
  of them is. A `ui::Region` is such a rectangle of a texture. `Ui` keeps the icons of the items this way: one texture
  for all of them, and a region for each icon number.

## Text

A line of text is one sprite for each glyph, and all the sprites use the texture of the font (`engine/ui/text.h`):

- `ui::font_of` makes a `ui::Font` from either [kind of font](../../formats/fonts.md).
  - For a bitmap font the texture is `BitmapFont::sheet` without the outline, which the game leaves out of nearly all
    its text. The sheet is in the colours of the drawn row of a palette. `FontPalette::replace_drawn` puts there the
    colours that the import has for a font.
  - For an atlas font the texture is the atlas, with its colours multiplied by their alpha by `ui::premultiply`. The
    caller gives the spacing, the width of a space and the filtering of an atlas font, because they are in Steam's
    program and not in the font file. The import has them in
    [`fonts.odl`](../../formats/fonts.md#font-data-imported-from-the-executable), with the slot and the palette of each bitmap
    font, and the colours that the program gives one of them.
- `ui::add_text` adds the sprites of a line, starting at the pen. For a bitmap font the pen is at the top of the glyphs.
  For an atlas font each glyph sits as far above the pen as its ascent. The pen moves as in the game, and so does
  `ui::width_of`, which measures a line. `ui::count_fitting` tells how many bytes of a text hold the characters that fit
  in a width.
- A scale multiplies the glyphs and the moves of the pen, by one number across and another down. The glyphs are filtered
  when either number is not whole, or when the font is one that Steam filters.
- The sprites have the colour of the text. The colour shows in a bitmap font of the mask kind and in an atlas font. The
  glyphs of an indexed font have the colours of their palette, so their text is white.
- A text is UTF-8, as the texts of a player are. A character up to U+00FF gets the glyph with the same character code in
  the game: the game's texts are in Windows-1252, and [no font has a glyph](../../formats/fonts.md#bitmap-fonts) where
  that differs from Unicode. A text with a character that the font has no glyph for is drawn in [the fallback
  font](#the-fallback-font), all of it. In a font without a fallback, a character past U+00FF gets the glyph of `?`, and
  so does a byte that starts no character.

## The fallback font

A font of the game has no glyph for a character past U+00FF, nor for [many of the characters up to
U+00FF](../../formats/fonts.md#bitmap-fonts). `ui::add_fallback` (`engine/ui/fallback_font.h`) gives a `ui::Font` the
glyphs of Alegreya for every character that Alegreya has, 1,250 of them: Latin for all of Europe, Vietnamese, Greek and
Cyrillic.

- **A text is in one font.** `ui::add_text` draws a text in the font of the game when that font has a glyph for each of
  its characters. Otherwise it draws all of the text in the fallback font, so a name is never half in one font and half
  in the other.
  - `Font::lacking` has the character codes up to U+00FF that Alegreya has and that the font of the game shows nothing
    for. It also has ÿ, because the fonts of the game have a second ß in its place.
  - A character that neither font has, such as a Chinese one, is drawn as the `?` of the fallback font.
  - `ui::count_fitting` measures the characters that fit a width in the font that draws them.
- **The glyphs are made to match the size of the font of the game.** The measurements are taken from the glyphs of the
  game font:
  - how tall its H is and which row the H stands on,
  - how far right of the pen its H starts,
  - how far apart its letters are over the whole alphabet,
  - how far the pen moves for a space,
  - the colour of its letters.

  The fallback glyphs are those of Alegreya SC when the h of the game font is no taller than its x, as in a font of
  small capitals. When the h is taller, they are those of Alegreya Bold. A game font without H, h and x gets no
  fallback.
- **The fallback glyphs look like the glyphs of the game font.** In a bitmap font a pixel shows in full or not at all,
  and the same holds for the fallback glyphs of that font. Where the letters of the game font have an edge of dark
  pixels, as those of the status bar have, the fallback glyphs have an edge of the same colour. The glyphs of an atlas
  font have soft edges, and their colours are multiplied by their alpha, as in the atlas.
- **The fallback glyphs are a texture, made once.** They are drawn at the size of the game font into a texture 512 wide
  when the font is loaded, at the start of the game program. They are scaled with their part, as the glyphs of the game
  are. For the font of the status bar the texture is 362 rows high, and for that of the player frame 592.
- The two font files are built into the program. They are not in the repository: CMake fetches them, and also
  stb_truetype, which turns their outlines into pixels ([notices](../../../THIRD_PARTY_NOTICES.md#alegreya)).

The game program gives a fallback to the font of the name on the status bar and to the font of the name on the player
frame. The font of the level draws digits and has no fallback.
