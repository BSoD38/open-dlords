#include "engine/ui/steam_target_frame.h"

#include "engine/ui/player_frame.h"
#include "engine/ui/steam_frame.h"

#include <string>

namespace odl::ui {

namespace {

// In texels of the texture. Only the frame of an NPC has a crest.
constexpr Rect npc_frame{9.0F, 275.0F, 275.0F, 120.0F};
constexpr Rect monster_frame{22.0F, 156.0F, 262.0F, 102.0F};
constexpr Rect hit_point_bar{328.0F, 41.0F, 152.0F, 10.0F};
constexpr Rect mana_bar{328.0F, 55.0F, 152.0F, 10.0F};
// In the layout.
constexpr float bars_x = 325.0F;
constexpr float icons_end = 471.0F;
constexpr float name_x = 398.0F;

std::size_t level_font_of(const SteamTargetFrame::Creature& creature) {
    if (creature.is_npc && !creature.is_hostile) {
        return 0;
    }
    if (creature.level < creature.level_of_the_player - 1) {
        return 1;
    }
    return creature.level <= creature.level_of_the_player + 2 ? 2 : 3;
}

} // namespace

void SteamTargetFrame::add(std::vector<Sprite>& sprites, const Creature& creature, float screen_width,
                           float screen_height) const {
    const SteamCanvas canvas(sprites, steam_frame::layout_at_the_left(screen_width, screen_height));
    if (creature.has_portrait) {
        canvas.put(portrait.number, {0.0F, 0.0F, portrait.width, portrait.height}, 500.0F, 46.0F);
    }
    if (creature.is_npc) {
        canvas.put(texture.number, npc_frame, 303.0F, 16.0F);
    } else {
        canvas.put(texture.number, monster_frame, 315.0F, 34.0F);
    }
    steam_frame::put_bar(canvas, texture, hit_point_bar, bars_x, 70.0F, creature.hit_points, creature.max_hit_points);
    steam_frame::put_bar(canvas, texture, mana_bar, bars_x, 84.0F, creature.mana, creature.max_mana);
    steam_frame::put_icons(canvas, texture, icons_end, creature.poisoned, creature.afraid);
    canvas.write_centred(name_font, PlayerFrame::shown_name(creature.name), name_x, steam_frame::name_line);
    canvas.write_centred(level_fonts[level_font_of(creature)], std::to_string(creature.level),
                         creature.is_npc ? 532.0F : 531.0F, steam_frame::level_line);
}

} // namespace odl::ui
