#pragma once

#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace odl::ui {

class CollectorsCanvas;

// The bar of the Collector's Edition at the bottom of the screen. It shows a notice or what a hit of the player did,
// and while there is neither, the name of what the use key would take (1.5C `00538290`, `00439b60`):
// docs/systems/ui/notices.md#the-bar-of-the-collectors-edition.
class MessageBar {
public:
    enum class Health : std::uint8_t { Green, Gold, Red };

    // From the folder of the game. The pixels of pure green show nothing, but for the divider, which is opaque.
    static constexpr const char* plate_file = "interface/HitDamageBarV2.bmp";
    static constexpr const char* divider_file = "interface/HitDamage_DIVIDER.bmp";
    // By `Health`.
    static constexpr std::array<const char*, 3> health_files{
        "interface/HitDamageGREEN.bmp", "interface/HitDamageGOLD.bmp", "interface/HitDamageRED.bmp"};
    // The slots of the bitmap fonts: one for the notices and the names, one for the damage and the name of a passage.
    static constexpr std::size_t text_font_slot = 13;
    static constexpr std::size_t number_font_slot = 11;
    // The numbers of the words in D6STRING.DAT.
    static constexpr std::uint32_t critical_string = 5179;
    static constexpr std::uint32_t dies_string = 5180;

    // All texts are in UTF-8.
    struct Damage {
        // Of the target.
        std::string name{};
        int amount = 0;
        // What the target has left after the hit.
        int hit_points = 0;
        int max_hit_points = 0;
        bool killing_blow = false;
    };
    struct InteractableName {
        // Empty when nothing is ahead.
        std::string_view name{};
        // A door, a gate or a stair that is named after where it leads.
        bool is_passage = false;
    };

    Texture plate;
    Texture divider;
    std::array<Texture, health_files.size()> health;
    Font text_font;
    Font number_font;
    std::string critical_word;
    std::string dies_word;

    // A notice shows at once in place of any other text. One that `waits` shows after the text that is there, in place
    // of any other that waits.
    void push(std::string notice, bool waits = false);
    void push(Damage damage);
    void clear() {
        shown_.reset();
        waiting_.reset();
    }
    // To be called once a frame, with the seconds since the last call.
    void advance(float seconds);
    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels.
    void add(std::vector<Sprite>& sprites, const InteractableName& interactable, float screen_width,
             float screen_height) const;

private:
    void add_line(const CollectorsCanvas& canvas, const Font& font, std::string_view text, float min_width,
                  float middle) const;
    void add_damage(const CollectorsCanvas& canvas, const Damage& damage, float middle) const;

    std::optional<std::variant<std::string, Damage>> shown_;
    float seconds_left_ = 0;
    std::optional<std::string> waiting_;
};

} // namespace odl::ui
