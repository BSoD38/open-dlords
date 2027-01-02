#pragma once

#include "engine/formats/image.h"
#include "engine/ui/sprite.h"

#include <array>
#include <cstddef>
#include <functional>
#include <span>
#include <vector>

// The parts of the UI that are this engine's own, and in neither version of the game: docs/systems/ui/player-frame.md.
namespace odl::ui::custom {

// A breath meter, which neither version of the game has in this look: a plate of the Collector's Edition
// crowded with bubbles that float about, at the top of the screen in its middle. As the breath is spent the bubbles
// burst, each time the one farthest to the right. It comes when the player goes under water and leaves when the breath
// is back: docs/systems/ui/player-frame.md.
class BreathMeter {
public:
    static constexpr std::size_t max_bubbles = 200;
    // The files of the art, from the folder of the game: a plate whose pixels of pure green show nothing, and the
    // texture of the bubbles that a player lets out under water.
    static constexpr const char* plate_file = "interface/HitDamageBarV2.bmp";
    static constexpr const char* bubble_file = "efxgfx/bubble.al8";

    // The shape of the game's bubble in white: the alpha of `effect` alone, stretched so that its most is opaque.
    static formats::Image bubble_of(const formats::Image& effect);

    // The meter with its art, from the contents of `plate_file` and of `bubble_file`. `texture` gives an image to
    // the renderer.
    static BreathMeter loaded(std::span<const std::byte> plate_bitmap, std::span<const std::byte> bubble_effect,
                              const std::function<Texture(const formats::Image&)>& texture);

    // One bubble for every half second of breath, and `max_bubbles` at the most: with more breath than that, each
    // bubble lasts longer.
    static std::size_t bubble_count(float max_seconds);

    // How many of `count` bubbles are intact with this share of the breath left, from 0 to 1. One bursts for each share
    // of 1 in `count`, at a moment of its own within that share, and the last with the last of the breath.
    static std::size_t intact_bubbles(float share, std::size_t count);

    Texture plate;
    Texture bubble;

    // To be called once a frame, with the seconds since the last call. `left` and `max_seconds` are seconds of breath.
    // The meter is there while `under_water`, which is whether the player holds its breath, and leaves after that.
    void advance(float seconds, float left, float max_seconds, bool under_water);
    // Adds its sprites for a screen of this size in pixels: none while it is away.
    void add(std::vector<Sprite>& sprites, float screen_width, float screen_height) const;

private:
    struct Bubble {
        bool intact = true;
        // From 0, just made, to 1, full grown.
        float size = 1;
        // Seconds since it burst. Negative while nothing of that shows.
        float burst_for = -1;
    };

    // How far along the hollow of the plate the middle of bubble `number` is now, in pixels from the left end.
    float along(std::size_t number) const;

    std::size_t bubbles_ = 0;
    // From 0, away, to 1, in its place.
    float shown_ = 0;
    // The share of the bubbles that the breath has left.
    float level_ = 1;
    bool low_ = false;
    bool spent_ = false;
    // Seconds, for the drift of the bubbles and the pulse.
    float clock_ = 0;
    std::array<Bubble, max_bubbles> states_{};
};

} // namespace odl::ui::custom
