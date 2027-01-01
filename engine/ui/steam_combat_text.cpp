#include "engine/ui/steam_combat_text.h"

#include "engine/ui/steam_canvas.h"

#include <cmath>
#include <utility>

namespace odl::ui {

namespace {

constexpr float max_rise = 200.0F;

} // namespace

void SteamCombatText::push(Kind kind, std::uint32_t over, bool is_player, int amount) {
    if (texts_.size() >= max_held) {
        return;
    }
    auto look = is_player ? Look::Red : Look::Gold;
    std::string text;
    if (kind == Kind::Damage) {
        text = std::to_string(amount);
    } else if (kind == Kind::CriticalDamage) {
        text = std::to_string(amount) + " (2x)";
        look = Look::White;
    } else if (kind == Kind::Healed) {
        text = '+' + std::to_string(amount);
        look = Look::Blue;
    } else {
        text = words.at(static_cast<std::size_t>(kind));
    }
    texts_.push_back({std::move(text), look, over});
}

void SteamCombatText::advance(float seconds) {
    for (auto& text : texts_) {
        text.age += seconds;
    }
    std::erase_if(texts_, [](const Text& text) { return text.rise() > max_rise; });
}

void SteamCombatText::add(std::vector<Sprite>& sprites, const PlaceOf& place_of, float screen_width,
                          float screen_height) const {
    SteamLayout layout(screen_width, screen_height);
    // The texts go anywhere on a wide screen, not only over its middle area.
    layout.margin = 0.0F;
    const SteamCanvas canvas(sprites, layout);
    for (const auto& text : texts_) {
        if (const auto place = place_of(text.over)) {
            canvas.write_centred(fonts.at(static_cast<std::size_t>(text.look)), text.text,
                                 std::round(place->x / layout.across),
                                 std::round(place->y / layout.down) - std::trunc(text.rise()));
        }
    }
}

} // namespace odl::ui
