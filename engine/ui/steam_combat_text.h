#pragma once

#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The combat text of the Steam version: the numbers and the words that rise over a creature or the player (steam
// `0056ab10`): docs/systems/ui/notices.md#the-combat-text-of-steam.
class SteamCombatText {
public:
    // Those with a word of their own come first.
    enum class Kind : std::uint8_t {
        Missed,
        Dodged,
        Parried,
        Blocked,
        // An ability that the player cannot use now, or not without a target.
        CannotNow,
        NeedsTarget,
        Damage,
        // Of a critical hit or a killing blow.
        CriticalDamage,
        Healed,
    };
    static constexpr std::size_t word_count = 6;
    // The numbers of the words in D6STRING.DAT, by `Kind`.
    static constexpr std::array<std::uint32_t, word_count> word_strings{5217, 5218, 5219, 5255, 6800, 6801};
    enum class Look : std::uint8_t { Gold, Red, White, Blue };
    // The numbers of the atlas fonts, by `Look`.
    static constexpr std::array<std::size_t, 4> font_numbers{28, 29, 27, 30};
    static constexpr std::size_t max_held = 32;

    // In pixels from the top left corner of the screen.
    struct Place {
        float x = 0;
        float y = 0;
    };
    // Where the texts over a creature or the player start: three quarters of the height of its cylinder above its feet.
    // Nothing when that is off the screen, or when it is no longer in the scene.
    using PlaceOf = std::function<std::optional<Place>(std::uint32_t number)>;

    std::array<Font, font_numbers.size()> fonts;
    // In UTF-8.
    std::array<std::string, word_count> words;

    // `over` is the number of the creature or the player in the scene. `amount` is for the damage and the healing. The
    // text is dropped while `max_held` others are there.
    void push(Kind kind, std::uint32_t over, bool is_player, int amount = 0);
    // To be called when the scene changes, as another one numbers its creatures anew.
    void clear() { texts_.clear(); }
    // To be called once a frame, with the seconds since the last call.
    void advance(float seconds);
    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels.
    void add(std::vector<Sprite>& sprites, const PlaceOf& place_of, float screen_width, float screen_height) const;

private:
    struct Text {
        std::string text;
        Look look;
        std::uint32_t over;
        float age = 0;

        // How far it has risen, in pixels of Steam's layout.
        float rise() const { return 100.0F * age * age; }
    };

    std::vector<Text> texts_;
};

} // namespace odl::ui
