#pragma once

#include "engine/ui/pack_icon.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The panel of the quick keys of the Collector's Edition, at the lower right (1.5C `004de9d0`):
// docs/systems/ui/quick-slots.md#the-panel.
struct QuickKeys {
    static constexpr std::size_t key_count = 8;
    // What `under` gives for the large field.
    static constexpr std::size_t large_field = key_count;
    // From the folder of the game. The pixels of pure green show nothing. The plate and the divider are those of
    // `MessageBar`.
    static constexpr const char* panel_file = "interface/MagicHotMenu06.bmp";
    // The slot of the bitmap fonts.
    static constexpr std::size_t font_slot = 13;

    struct Key {
        Region icon{};
        // Shown above 0 alone.
        int count = 0;
    };
    struct Large {
        PackIcon icon{};
        // In UTF-8.
        std::string name{};
        int count = 0;
    };
    struct State {
        // Nothing for a key without an item.
        std::array<std::optional<Key>, key_count> keys{};
        std::optional<Large> large{};
    };

    Texture panel;
    Texture plate;
    Texture divider;
    // Of one opaque white texel.
    Texture white;
    Font font;

    // The key, or the large field, whose item is at a point of a screen of `screen_width` by `screen_height` pixels.
    static std::optional<std::size_t> under(const State& state, float x, float y, float screen_width,
                                            float screen_height);
    void add(std::vector<Sprite>& sprites, const State& state, float screen_width, float screen_height) const;

private:
    void add_name(const CollectorsCanvas& canvas, const Large& large, float left) const;
};

} // namespace odl::ui
