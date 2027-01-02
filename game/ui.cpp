#include "rulesets.h"
#include "ui.h"

#include "engine/formats/font.h"
#include "engine/formats/io.h"
#include "engine/formats/string_table.h"
#include "engine/formats/text.h"
#include "engine/formats/text_pak.h"
#include "engine/rules/combat.h"
#include "engine/rules/growth.h"
#include "engine/rules/item_quality.h"
#include "engine/rules/pack_list.h"
#include "engine/scene/portrait.h"
#include "engine/ui/fallback_font.h"
#include "engine/ui/steam_layout.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

using namespace odl;

namespace {

// The strings of D6STRING.DAT that name the races, the classes, the sexes, the heraldries and the spells.
constexpr std::uint32_t first_attribute = 1100;
constexpr std::uint32_t first_race = 1300;
constexpr std::uint32_t first_class = 1400;
constexpr std::uint32_t first_sex = 1500;
constexpr std::uint32_t first_skill = 1800;
constexpr std::uint32_t first_heraldry = 2400;
constexpr std::uint32_t first_spell = 9000;
constexpr const char* steam_text_pak = "QUESTTEXT.PAK";
// What a new character can choose from: docs/systems/character-growth.md.
constexpr std::array<std::uint8_t, 7> races_offered{0, 1, 2, 3, 4, 5, 6};
constexpr std::array<std::uint8_t, 4> classes_offered{1, 2, 3, 4};

constexpr float overhead_text_width = 360.0F;
constexpr float text_padding = 6.0F;
constexpr float notice_seconds = 5.0F;
// Twice the preview in the menu of the Steam version, which is 200 by 160 on a screen of 1280 by 1024.
constexpr VkExtent2D screenshot_size{400, 320};
constexpr ImGuiWindowFlags fixed_window_flags = ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse |
                                                ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize;

// A text pak marks its texts: `@` begins a paragraph, `]` a line, and `%` is around a title.
std::string unmarked(std::string_view text) {
    std::string plain;
    for (const char letter : text) {
        if (letter == '@' || letter == ']') {
            plain += plain.empty() ? "" : "\n";
        } else if (letter != '%') {
            plain += letter;
        }
    }
    return plain;
}

template <typename Table>
std::map<std::uint32_t, std::string> names_in(const assets::Install& install, std::string_view file,
                                              bool with_marks = false) {
    std::map<std::uint32_t, std::string> names;
    try {
        for (const auto& entry : Table::parse(install.read(file)).entries) {
            auto text = formats::utf8_of(entry.text);
            names[entry.id] = with_marks ? std::move(text) : unmarked(text);
        }
    } catch (const std::exception& error) {
        install.report("the windows have numbers for names: " + std::string(error.what()));
    }
    return names;
}

// A combo box for choices whose names have the string ids from `first_name` on.
void choose(const char* label, std::uint8_t& chosen, std::span<const std::uint8_t> offered,
            const std::map<std::uint32_t, std::string>& names, std::uint32_t first_name) {
    if (!ImGui::BeginCombo(label, name_of(names, first_name + chosen).c_str())) {
        return;
    }
    for (const auto one : offered) {
        if (ImGui::Selectable(name_of(names, first_name + one).c_str(), one == chosen)) {
            chosen = one;
        }
    }
    ImGui::EndCombo();
}

void choose_look(const char* label, std::uint8_t& chosen, std::size_t count) {
    int shown = chosen + 1;
    if (ImGui::SliderInt(label, &shown, 1, static_cast<int>(count), "%d", ImGuiSliderFlags_AlwaysClamp)) {
        chosen = static_cast<std::uint8_t>(shown - 1);
    }
}

constexpr std::array all_skins{data::UiSkin::Plain, data::UiSkin::Collectors, data::UiSkin::Steam,
                               data::UiSkin::Custom};

void choose_skin(const std::string& label, std::optional<data::UiSkin>& chosen,
                 std::span<const data::UiSkin> offered) {
    constexpr const char* unset = "(not set)";
    if (!ImGui::BeginCombo(label.c_str(), chosen ? std::string(name_of(*chosen)).c_str() : unset)) {
        return;
    }
    if (ImGui::Selectable(unset, !chosen)) {
        chosen.reset();
    }
    for (const auto skin : offered) {
        if (ImGui::Selectable(std::string(name_of(skin)).c_str(), chosen == skin)) {
            chosen = skin;
        }
    }
    ImGui::EndCombo();
}

void choose_rules(data::RuleGroup group, const char* covers, data::RuleChoice& rules, data::GameVersion in_play,
                  bool has_both) {
    const std::string unset = "(as the game: " + std::string(name_of(in_play)) + ")";
    const auto chosen = rules.find(group);
    const bool is_set = chosen != rules.end();
    const auto shown = is_set ? std::string(name_of(chosen->second)) : unset;
    const bool applies = !is_set || can_use_rules(group, chosen->second, in_play, has_both);
    if (ImGui::BeginCombo((std::string(name_of(group)) + ": " + covers).c_str(), shown.c_str())) {
        if (ImGui::Selectable(unset.c_str(), !is_set)) {
            rules.erase(group);
        }
        for (const auto version : {data::GameVersion::Collectors, data::GameVersion::Steam}) {
            const bool can = can_use_rules(group, version, in_play, has_both);
            const auto label = std::string(name_of(version)) + (can ? "" : " (needs its game folder too)");
            const auto flags = can ? ImGuiSelectableFlags_None : ImGuiSelectableFlags_Disabled;
            if (ImGui::Selectable(label.c_str(), is_set && shown == name_of(version), flags)) {
                rules[group] = version;
            }
        }
        ImGui::EndCombo();
    }
    if (!applies) {
        ImGui::TextDisabled("  not in use: start the game with the folders of both versions");
    }
}

void choose_resolution(data::Display& display, SDL_Window* window) {
    const auto label = [](std::uint32_t width, std::uint32_t height) {
        return std::to_string(width) + " x " + std::to_string(height);
    };
    if (!ImGui::BeginCombo("resolution", label(display.width, display.height).c_str())) {
        return;
    }
    auto sizes = display_sizes(window);
    // The display need not have a mode of the default size.
    sizes.emplace(data::Display().width, data::Display().height);
    for (const auto& [width, height] : std::views::reverse(sizes)) {
        if (ImGui::Selectable(label(width, height).c_str(), width == display.width && height == display.height)) {
            display.width = width;
            display.height = height;
        }
    }
    ImGui::EndCombo();
}

// The names of the item bonuses. The first one is for kind 1.
constexpr std::array<const char*, 20> bonus_names{
    "strength", "intellect", "dexterity", "agility", "vitality", "honor", "armour", "parry", "strike",
    "critical hits", "attack delay", "damage", "power", "influence", "magic resistance", "fire resistance",
    "ice resistance", "poison resistance", "petrify resistance", "gas resistance"};

std::string condition_and_make(const data::Character::Carried& carried, const data::ItemTable& items) {
    std::string text;
    const auto number = static_cast<std::size_t>(std::max(carried.item, 0));
    if (number != 0 && number <= items.count() && rules::can_wear(items.item(number))) {
        const auto& item = items.item(number);
        text = "condition " + std::to_string(rules::condition_of(item, carried.condition)) + " of " +
               std::to_string(item.durability);
    }
    if (carried.make) {
        text += std::string(text.empty() ? "" : ", ") + "quality " + std::to_string(carried.make->quality) + ", grade " +
                std::to_string(carried.make->grade);
        for (const auto& [kind, amount] : carried.make->bonuses) {
            const bool known = kind >= 1 && static_cast<std::size_t>(kind) <= bonus_names.size();
            text += ", " + std::to_string(amount) + ' ' +
                    (known ? std::string(bonus_names[static_cast<std::size_t>(kind) - 1])
                           : "of kind " + std::to_string(kind));
        }
    }
    return text;
}

const char* reason_of(rules::Refusal refusal) {
    using rules::Refusal;
    switch (refusal) {
    case Refusal::None: return "";
    case Refusal::Dead: return "dead";
    case Refusal::Held: return "cannot move";
    case Refusal::Busy: return "busy";
    case Refusal::Silenced: return "silenced";
    case Refusal::Ill: return "ill";
    case Refusal::NotWorn: return "not worn";
    case Refusal::NoCharge: return "nothing left";
    case Refusal::NoMana: return "too little mana";
    case Refusal::NoReagent: return "no reagent";
    case Refusal::NoWeapon: return "no melee weapon in hand";
    case Refusal::NoTarget: return "no target";
    case Refusal::OutOfReach: return "out of reach";
    case Refusal::OnCooldown: return "not ready";
    case Refusal::InCombat: return "in a fight";
    case Refusal::NeedsTarget: return "needs a target";
    }
    return "";
}

struct WindowKey {
    data::UiRole window;
    std::size_t page = 0;
};

// The window that the key of an action opens and shuts.
std::optional<WindowKey> window_of(Controls::Action action) {
    using Action = Controls::Action;
    switch (action) {
    case Action::QuestLog: return WindowKey{data::UiRole::Quests};
    case Action::Inventory: return WindowKey{data::UiRole::Inventory};
    case Action::Spellbook: return WindowKey{data::UiRole::Spells};
    case Action::Character: return WindowKey{data::UiRole::Character};
    case Action::ClassesAndSkills: return WindowKey{data::UiRole::Character, OpenWindows::classes_and_skills};
    default: return std::nullopt;
    }
}

ui::SteamNotices::Kind steam_kind_of(simulation::Notice::Kind kind) {
    using enum simulation::Notice::Kind;
    const bool is_great = kind == Level || kind == BonusPoints || kind == SkillPoints || kind == NewSpell;
    return is_great ? ui::SteamNotices::Kind::Great : ui::SteamNotices::Kind::Everyday;
}

// 1.5C `005380d0`. Of the kinds that only Steam has, those that come with a new level wait for its own line.
bool is_queued_on_bar(simulation::Notice::Kind kind) {
    using enum simulation::Notice::Kind;
    return kind == Experience || kind == Stolen || kind == BonusPoints || kind == SkillPoints || kind == NewSpell;
}

bool has_female(std::uint8_t race) { return data::player_body_type(race, true) != data::player_body_type(race, false); }

} // namespace

std::string name_of(const std::map<std::uint32_t, std::string>& names, std::uint32_t number) {
    const auto found = names.find(number);
    return found != names.end() ? found->second : "#" + std::to_string(number);
}

std::string text_of(const simulation::Notice& notice, std::string_view name, std::int32_t gold,
                    const std::map<std::uint32_t, std::string>& strings) {
    const auto amount = std::to_string(notice.amount);
    const auto line = [&](std::uint32_t string, std::initializer_list<std::string_view> values = {}) {
        return formats::filled(name_of(strings, string), values);
    };
    using enum simulation::Notice::Kind;
    switch (notice.kind) {
    case Item: return line(5008, {name});
    case Gold: return line(5007, {amount, std::to_string(gold)});
    case PackFull: return line(5009);
    case Discarded: return line(5006, {name});
    case Experience: return line(5005, {amount});
    case Stolen: return ui::to_ascii_upper(line(5192, {name}));
    case KeyMissing: return line(5000);
    case KeyUsed: return line(5001, {name});
    case Level: return line(5222, {amount});
    case BonusPoints: return line(5223, {amount});
    case SkillPoints: return line(5224, {amount});
    case NewSpell: return line(5245, {name});
    case MoonBridgeDestination: {
        const auto bridge = rules::MoonBridgeChoice::first_name_string + static_cast<std::uint32_t>(notice.amount);
        return line(5068, {name_of(strings, bridge)});
    }
    case MoonBridgeUnknown: return line(5069);
    case MoonBridgeBlocked: return line(5070);
    }
    return {};
}

std::string text_of(const simulation::NpcScript::Line& line, std::string_view item,
                    const std::map<std::uint32_t, std::string>& strings) {
    const auto amount = std::to_string(line.number);
    using enum simulation::NpcScript::Line::Kind;
    switch (line.kind) {
    case Npc:
    case Player: return line.text;
    case ItemGiven: return std::string(item) + name_of(strings, 5086);
    case ItemTaken: return std::string(item) + name_of(strings, 5087);
    case GoldGiven: return formats::filled(name_of(strings, 5088), {amount});
    case GoldTaken: return formats::filled(name_of(strings, 5089), {amount});
    case Experience: return formats::filled(name_of(strings, 5191), {amount});
    case AttributeGained:
    case AttributeLost:
        return formats::filled(name_of(strings, line.kind == AttributeGained ? 5096 : 5097),
                               {name_of(strings, 1100 + static_cast<std::uint32_t>(line.number)),
                                std::to_string(line.value)});
    case HeraldryGained:
        return formats::filled(name_of(strings, 5098),
                               {name_of(strings, 2400 + static_cast<std::uint32_t>(line.number))});
    case Cleared: break;
    }
    return {};
}

std::string text_of(const std::exception& error, const std::filesystem::path& file,
                    const std::map<std::uint32_t, std::string>& strings) {
    constexpr std::uint32_t cannot_open = 3001;
    constexpr std::uint32_t other_version = 3002;
    return dynamic_cast<const data::SaveVersionError*>(&error) != nullptr
               ? name_of(strings, other_version)
               : formats::filled(name_of(strings, cannot_open), {formats::text_of(file.filename())});
}

Ui::Ui(const Game& game, const render::Device& device, VkRenderPass render_pass, data::UiChoice skins,
       VkFormat colour_format)
    : game_(&game), item_table_(&game.tables.items), character_rules_(&game.tables.character_rules),
      spells_(&game.tables.spells), tables_(&game.tables), steam_version_(game.install.is_steam_version()),
      has_both_versions_(game.other_version.has_value()),
      strings_(names_in<formats::StringTable>(game.install, "D6STRING.DAT")),
      strings_with_places_(names_in<formats::StringTable>(game.install, "D6STRING.DAT", true)),
      items_(names_in<formats::StringTable>(game.install, "iname.dat")),
      monsters_(names_in<formats::StringTable>(game.install, "mname.dat")),
      quests_(names_in<formats::TextPak>(game.install, steam_version_ ? steam_text_pak : "TEXTPAK.000", true)),
      steam_strings_(steam_version_ || !has_both_versions_
                         ? strings_
                         : names_in<formats::StringTable>(game.other_version->install, "D6STRING.DAT")),
      steam_quests_(steam_version_ || !has_both_versions_
                        ? quests_
                        : names_in<formats::TextPak>(game.other_version->install, steam_text_pak, true)),
      descriptions_(steam_version_, *item_table_, *spells_, strings_with_places_, items_),
      spell_descriptions_(*item_table_, *spells_, strings_with_places_, descriptions_),
      renderer_(device, render_pass), device_(&device), render_pass_(render_pass), colour_format_(colour_format),
      portrait_target_(device, VkExtent2D{scene::portrait_size, scene::portrait_size}, colour_format),
      screenshots_(device, screenshot_size, colour_format) {
    if (!film_files(game, {Film::Tutorial}).empty()) {
        steam_main_menu_state_.unavailable.erase(ui::MainMenuEntry::Tutorial);
    }
    set_skins(game, std::move(skins));
}

void Ui::set_skins(const Game& game, data::UiChoice skins) {
    skins_ = std::move(skins);
    status_bar_.reset();
    player_frame_.reset();
    compass_.reset();
    breath_meter_.reset();
    steam_notices_.reset();
    portrait_ = {};
    figure_ = {};
    textures_ = 0;
    if (skin_of(Role::Vitals) == data::UiSkin::Collectors) {
        status_bar_ = read_status_bar(game);
    }
    if (skin_of(Role::Vitals) == data::UiSkin::Steam) {
        using ui::PlayerFrame;
        frame_art_ = ui::read_art(game.read(PlayerFrame::texture_file), ui::Transparency::Alpha);
        player_frame_ = PlayerFrame{.texture = texture(frame_art_),
                                    .portrait = {},
                                    .class_icons = art(game, PlayerFrame::class_icons_file, ui::Transparency::Alpha),
                                    .white = texture({1, 1, false, std::vector(4, std::byte{255})}),
                                    .name_font = atlas_font(game, PlayerFrame::name_font_number, true),
                                    .level_font = atlas_font(game, PlayerFrame::level_font_number, false)};
    }
    if (skin_of(Role::Compass) == data::UiSkin::Collectors) {
        ui::Compass compass;
        compass.dial = art(game, ui::Compass::dial_file, ui::Transparency::GreenKey);
        for (std::size_t needle = 0; needle < compass.needles.size(); ++needle) {
            compass.needles[needle] = art(game, ui::Compass::needle_file(needle), ui::Transparency::Opaque);
        }
        compass_ = std::move(compass);
    }
    load_pages(game);
    if (skin_of(Role::Breath) == data::UiSkin::Custom) {
        using ui::custom::BreathMeter;
        breath_meter_ = BreathMeter::loaded(game.install.read(BreathMeter::plate_file),
                                            game.install.read(BreathMeter::bubble_file),
                                            [&](const formats::Image& image) { return texture(image); });
    }
    if (skin_of(Role::Notices) == data::UiSkin::Steam) {
        using ui::SteamNotices;
        steam_notices_.emplace();
        std::ranges::transform(SteamNotices::font_numbers, steam_notices_->fonts.begin(),
                               [&](std::size_t number) { return atlas_font(game, number, true); });
    }
    load_hits(game);
    if (steam_version_) {
        using ui::SteamCastBar;
        steam_cast_bar_ = SteamCastBar{.texture = art(game, SteamCastBar::texture_file, ui::Transparency::Alpha),
                                       .name_font = atlas_font(game, SteamCastBar::name_font_number, true)};
        load_target_frame(game);
        load_tooltip(game);
        load_action_bar(game);
    } else {
        load_quick_keys(game);
    }
}

ui::StatusBar Ui::read_status_bar(const Game& game) {
    using ui::StatusBar;
    using ui::Transparency;
    StatusBar bar;
    bar.background = art(game, StatusBar::background_file, Transparency::GreenKey);
    for (std::size_t frame = 0; frame < bar.hit_points.size(); ++frame) {
        bar.hit_points[frame] = art(game, StatusBar::hit_point_frame_file(frame), Transparency::Opaque);
    }
    for (std::size_t frame = 0; frame < bar.experience.size(); ++frame) {
        bar.experience[frame] = art(game, StatusBar::experience_frame_file(frame), Transparency::Opaque);
    }
    bar.poison = art(game, StatusBar::poison_file, Transparency::GreenKey);
    bar.name_font = bitmap_font(game, StatusBar::name_font_slot);
    for (std::size_t race = 0; race < data::CharacterRules::race_count; ++race) {
        for (const bool is_female : {false, true}) {
            const auto body_type = data::player_body_type(race, is_female);
            if (!bar.portraits.contains(body_type)) {
                bar.portraits[body_type] = art(game, StatusBar::portrait_file(body_type), Transparency::GreenKey);
            }
        }
    }
    return bar;
}

ui::StatusBar::Player Ui::shown_status(const data::Character& character) const {
    const rules::Growth growth(steam_version_, *character_rules_);
    // Of what Steam asks for and what it shows, the bar goes by what it asks for: it is full when the player rises.
    return {.name = character.name,
            .hit_points = character.hit_points,
            .max_hit_points = rules::CombatRules(steam_version_).max_hit_points(character),
            .experience = character.experience,
            .experience_of_level = growth.experience_of_level(character.level).asked,
            .experience_of_next_level = growth.next_level(character).asked,
            .poisoned = character.status_effects.poison > 0,
            .body_type = data::player_body_type(character.race, character.is_female)};
}

ui::Font Ui::bitmap_font(const Game& game, std::size_t slot) {
    const auto* imported = game.tables.fonts.bitmap_font(slot);
    if (imported == nullptr) {
        throw std::runtime_error("the game has no bitmap font in slot " + std::to_string(slot));
    }
    const auto font = formats::BitmapFont::parse(game.install.read(imported->file));
    auto palette = imported->palette.empty() ? formats::FontPalette::shades_of(game.install.read("DEEP6.PAL"))
                                             : formats::FontPalette::parse(game.install.read(imported->palette));
    if (!imported->colours.empty()) {
        palette.replace_drawn(data::FontTable::first_made_colour, imported->colours);
    }
    renderer_.set_texture(textures_, font.sheet(palette, false));
    auto made = ui::font_of(font, textures_++);
    if (const auto fallback = ui::add_fallback(made, font, palette, textures_); fallback.width != 0) {
        renderer_.set_texture(textures_++, fallback);
    }
    return made;
}

ui::Font Ui::atlas_font(const Game& game, std::size_t number, bool with_fallback) {
    // Only Steam has atlas fonts.
    const auto& tables = steam_version_ || !has_both_versions_ ? game.tables : game.other_version->tables;
    const auto* imported = tables.fonts.atlas_font(number);
    if (imported == nullptr) {
        throw std::runtime_error("the game has no atlas font of number " + std::to_string(number));
    }
    auto font = formats::AtlasFont::parse(game.read(imported->file));
    ui::premultiply(font.atlas);
    auto made = ui::font_of(font, texture(font.atlas).number, imported->spacing, imported->space_width,
                            imported->filtered);
    if (with_fallback) {
        if (const auto fallback = ui::add_fallback(made, font, textures_); fallback.width != 0) {
            renderer_.set_texture(textures_++, fallback);
        }
    }
    return made;
}

ui::Texture Ui::art(const Game& game, std::string_view file, ui::Transparency transparency) {
    return texture(ui::read_art(game.read(file), transparency));
}

ui::Texture Ui::texture(const formats::Image& image) {
    renderer_.set_texture(textures_, image);
    return {textures_++, static_cast<float>(image.width), static_cast<float>(image.height)};
}

void Ui::ask(OpenWindows::Message message, std::function<void(OpenWindows::Answer)> answered) {
    if (!message.asks) {
        sounds_.told();
    }
    windows_.ask(std::move(message), std::move(answered));
}

void Ui::tell_not_saved(const std::filesystem::path& file) {
    constexpr std::uint32_t cannot_write = 3003;
    ask({.text = formats::filled(name_of(strings_with_places_, cannot_write), {formats::text_of(file.filename())})});
}

void Ui::advance(float seconds, const Play& play) {
    const bool stopped = is_play_stopped();
    windows_.advance(seconds);
    if (is_new_character_open()) {
        new_character_->hero.advance(seconds);
        if (new_character_->typed) {
            new_character_->typed->advance(seconds);
        }
        if (new_character_->collectors) {
            new_character_->collectors->page.advance(seconds);
        }
    }
    if (is_main_menu_open()) {
        advance_main_menu(seconds);
    }
    wait_for_films(seconds);
    if (stopped) {
        return;
    }
    std::erase_if(notices_, [seconds](Notice& notice) { return (notice.seconds_left -= seconds) <= 0.0F; });
    if (steam_notices_) {
        steam_notices_->advance(seconds);
    }
    advance_hits(seconds);
    if (used_slot_ && (used_slot_->seconds_left -= seconds) <= 0.0F) {
        used_slot_.reset();
    }
    pack_.scroll.advance(seconds);
    pack_.slider.advance(seconds);
    talk_scroll_.advance(seconds);
    if (breath_meter_) {
        const auto& character = play.character();
        const auto max_breath = static_cast<float>(play.max_breath());
        breath_meter_->advance(seconds, max_breath - character.under_water_for, max_breath,
                               character.under_water_for > 0.0F && !play.player().dead());
    }
    if (character_page_) {
        character_page_->advance(seconds);
    }
    if (mouse_settings_) {
        mouse_settings_->advance(seconds);
    }
    if (menu_.typed) {
        menu_.typed->advance(seconds);
    }
}

void Ui::prepare(Play& play, VkExtent2D screen) {
    if (is_new_character_open()) {
        new_character_->hero.show(choice_.race, choice_.is_female, choice_.look);
    }
    if (is_in_menu()) {
        return;
    }
    take_target_portrait(play);
    // shortcut: an image is stale by what the scene dresses the player by alone; when its model can change otherwise
    // (another player, another shape), have the scenes say when they rebuild it.
    const auto* dress = play.shown_dress();
    if (dress == nullptr || screen.width == 0 || screen.height == 0) {
        return;
    }
    if (player_frame_ && !portrait_.is_of(*dress, screen)) {
        take_portrait(play, screen);
        portrait_ = {*dress, screen};
    }
    if ((is_gear_shown(play) || is_steam_equipment_open()) && !figure_.is_of(*dress, screen)) {
        take_figure(play, screen);
        figure_ = {*dress, screen};
    }
}

void Ui::take_portrait(Play& play, VkExtent2D screen) {
    const auto take = scene::portrait_on(static_cast<float>(screen.width), static_cast<float>(screen.height));
    const auto image = portrait_target_.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) { play.draw_portrait(commands, extent, take); },
        {0.0F, 0.0F, 0.0F, 1.0F});
    show_image(player_frame_->portrait, ui::PlayerFrame::shown_portrait(image, frame_art_));
}

void Ui::take_figure(Play& play, VkExtent2D screen) {
    const bool is_steam_skin = steam_equipment_.has_value();
    const auto& area = is_steam_skin ? ui::SteamEquipment::figure_area : ui::GearPage::figure_area;
    const float scale =
        static_cast<float>(screen.height) / (is_steam_skin ? ui::SteamLayout::height : ui::CollectorsLayout::height);
    const auto pixels = [scale](float length) { return static_cast<std::uint32_t>(std::ceil(length * scale)); };
    const VkExtent2D size{pixels(area.width), pixels(area.height)};
    if (!figure_target_ || figure_target_->extent().width != size.width ||
        figure_target_->extent().height != size.height) {
        figure_target_ = std::make_unique<render::OffscreenTarget>(*device_, size, colour_format_);
    }
    const auto take = scene::figure_in(is_steam_skin ? scene::steam_figure : scene::collectors_figure,
                                       {area.x, area.y, area.width, area.height});
    const auto over = [&](float grey) {
        return figure_target_->render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { play.draw_portrait(commands, extent, take); },
            {grey, grey, grey, 1.0F});
    };
    show_image(is_steam_skin ? steam_equipment_->figure : pack_pages_->gear.figure,
               ui::cut_out(over(0.0F), over(1.0F)));
}

void Ui::show_image(ui::Texture& shown, const formats::Image& image) {
    if (shown.width > 0.0F) {
        renderer_.set_texture(shown.number, image);
        shown = {shown.number, static_cast<float>(image.width), static_cast<float>(image.height)};
    } else {
        shown = texture(image);
    }
}

void Ui::draw(VkCommandBuffer commands, VkExtent2D extent, const Play& play) {
    sprites_.clear();
    if (is_in_menu()) {
        if (is_new_character_open()) {
            draw_new_character(commands, extent);
        } else if (is_menu_open()) {
            add_menu(static_cast<float>(extent.width), static_cast<float>(extent.height));
        } else if (is_main_menu_open()) {
            add_main_menu(static_cast<float>(extent.width), static_cast<float>(extent.height));
        } else if (is_settings_page_open()) {
            add_settings_page(static_cast<float>(extent.width), static_cast<float>(extent.height));
        }
        add_message_box(static_cast<float>(extent.width), static_cast<float>(extent.height));
        drawn_extent_ = extent;
        renderer_.draw(commands, extent, sprites_);
        return;
    }
    if (steam_action_bar_) {
        add_action_bar(play, static_cast<float>(extent.width), static_cast<float>(extent.height));
    }
    add_hits(play, static_cast<float>(extent.width), static_cast<float>(extent.height));
    if (steam_notices_) {
        steam_notices_->add(sprites_, static_cast<float>(extent.width), static_cast<float>(extent.height));
    }
    if (status_bar_) {
        status_bar_->add(sprites_, shown_status(play.character()), static_cast<double>(SDL_GetTicksNS()) * 1e-9,
                         static_cast<float>(extent.height));
    }
    if (player_frame_) {
        const auto& character = play.character();
        // Steam's part for the breath is on the frame.
        const bool has_breath_meter = skin_of(Role::Breath) == data::UiSkin::Steam;
        player_frame_->add(sprites_,
                           {.name = character.name,
                            .level = character.level,
                            .classes = character.classes,
                            .hit_points = character.hit_points,
                            .max_hit_points = play.max_hit_points(),
                            .mana = character.mana,
                            .max_mana = play.max_mana(),
                            .experience = character.experience,
                            .experience_of_level = play.growth().experience_of_level(character.level).shown,
                            .experience_of_next_level = play.growth().next_level(character).shown,
                            .poisoned = character.status_effects.has(data::Condition::Poisoned),
                            .afraid = character.status_effects.has(data::Condition::Afraid),
                            .breath = play.breath(),
                            .max_breath = has_breath_meter ? play.max_breath() : 0},
                           static_cast<float>(extent.width), static_cast<float>(extent.height));
    }
    add_target_frame(play, static_cast<float>(extent.width), static_cast<float>(extent.height));
    if (compass_ && options_.compass) {
        compass_->add(sprites_, play.player().movement.heading(), static_cast<float>(extent.width),
                      static_cast<float>(extent.height));
    }
    if (breath_meter_) {
        breath_meter_->add(sprites_, static_cast<float>(extent.width), static_cast<float>(extent.height));
    }
    if (const auto cast = play.player().casting().progress(); cast && steam_cast_bar_) {
        steam_cast_bar_->add(sprites_, name_of(strings_, first_spell + cast->spell), cast->done,
                             static_cast<float>(extent.width), static_cast<float>(extent.height));
    }
    add_remark_box(play, static_cast<float>(extent.width), static_cast<float>(extent.height));
    add_pages(play, static_cast<float>(extent.width), static_cast<float>(extent.height));
    add_message_box(static_cast<float>(extent.width), static_cast<float>(extent.height));
    drawn_extent_ = extent;
    renderer_.draw(commands, extent, sprites_);
}

bool Ui::toggle(Role window, std::size_t page, Play& play) {
    if (talk_keeps_shut(window, page, play)) {
        return true;
    }
    if (!windows_.toggle(window, page)) {
        return false;
    }
    if (window == Role::Character && windows_.window() == Role::Character) {
        sounds_.raised(play.open_character_page());
    }
    if (window == Role::Spells && is_steam_spellbook_open()) {
        leave_empty_school(play);
    }
    return true;
}

bool Ui::handle(const SDL_Event& event, Play& play, Controls::Action action) {
    const bool had_mouse = is_open();
    const bool had_keys = has_keyboard_focus();
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        idle_seconds_ = 0;
    }
    if (windows_.box() == nullptr && !ImGui::GetIO().WantTextInput &&
        (use_menu_key(event, play) || use_new_character_key(event))) {
        return true;
    }
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && !ImGui::GetIO().WantTextInput) {
        const auto key = event.key.scancode;
        // Escape closes even when it is the key of another action.
        const bool closes = key == SDL_SCANCODE_ESCAPE || action == Controls::Action::Menu;
        const auto requested = window_of(action);
        if (key == SDL_SCANCODE_PAUSE || (closes && settings_open_)) {
            settings_open_ = !settings_open_;
            return true;
        }
        if (windows_.box() != nullptr) {
            // The one key that answers a box: steam `0050b8a0`.
            if (closes && is_steam_question()) {
                windows_.answer_message_box(OpenWindows::Answer::No);
            }
            return true;
        }
        if (is_in_menu()) {
            if (closes) {
                windows_.escape();
            }
            return true;
        }
        // 1.5C `004e8380`: no key closes the page, which asks for a choice.
        if (is_heraldry_page_open()) {
            return true;
        }
        const bool is_search_covered = is_page_open() || is_text_page_open() || windows_.text();
        if (closes && searched_ && !is_search_covered) {
            play.end_search();
            return true;
        } else if (closes && windows_.escape()) {
            return true;
        } else if (closes && is_at_lock_) {
            play.leave_lock();
            return true;
        } else if (is_at_moon_bridge_) {
            // 1.5C `004ea740`: Escape and the key that jumps leave the page. In the game the page of Steam reads no
            // key (`0050c740`): here Escape leaves it too.
            const bool is_steam_page = skin_of(Role::MoonBridge) == data::UiSkin::Steam;
            if (closes || (action == Controls::Action::Jump && !is_steam_page)) {
                play.leave_moon_bridge();
            }
            return true;
        } else if (closes && talks_) {
            play.end_talk();
            return true;
        } else if (requested && toggle(requested->window, requested->page, play)) {
            return true;
        }
        press_conversation_key(action, play);
    }
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        held_item_.let_go();
    }
    if (const auto pointer = pointer_after(pointer_, event, ImGui::GetIO().WantCaptureMouse)) {
        pointer_ = pointer->at_rest();
        use_pointer(*pointer, play);
    }
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_TEXT_INPUT: return had_keys;
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL: return had_mouse;
    default: return false;
    }
}

// 1.5C `00443e00`, `004dd550`, Steam `00453d80`.
void Ui::press_quick_slot(std::size_t slot, Play& play) {
    if (is_pack_open() && windows_.box() == nullptr) {
        assign_quick_key(slot, play);
    } else if (!is_page_open() && !is_at_lock_ && !is_at_moon_bridge_ && !is_held_by_conversation_ &&
               !ImGui::GetIO().WantTextInput) {
        play.press_quick_slot(slot);
    }
}

void Ui::show(Play& play) {
    if (play.is_over() && !is_in_menu()) {
        open_main_menu();
        if (play.has_ending_films()) {
            films_ = {.films = {Film::End, Film::Credits}};
        }
    }
    tell_hits(play);
    // The plain windows are drawn over the sprites, so they wait for the box to close.
    if (windows_.box() != nullptr) {
        if (plain(Role::MessageBox)) {
            show_message_box();
        }
        return;
    }
    if (menu_.steam && is_menu_open()) {
        show_preview();
    }
    if (is_in_menu()) {
        if (is_main_menu_open()) {
            apply_main_menu_choice();
        }
        show_plain_window(play);
        return;
    }
    const auto refusal = play.use_pressed_quick_slot();
    sounds_.cast(refusal);
    tell_why_not(refusal);
    take_texts(play);
    sync_heraldries(play);
    // Whatever closed the window: a key, its cross, another window, a change of the skins.
    if (is_steam_equipment_open() != play.bonus_points().has_value()) {
        is_steam_equipment_open() ? play.open_equipment_window() : play.close_equipment_window();
    }
    held_item_.check(play.character());
    if (windows_.bags().empty() && !is_steam_equipment_open() && !action_bar_answers()) {
        held_item_.let_go();
    }
    if (windows_.text() && plain(Role::Quests)) {
        show_text();
    }
    // The plain windows are drawn over the sprites.
    const bool is_under_page = is_text_page_open();
    const auto* talk = play.talk();
    sync_conversation(play);
    if (plain(Role::OverheadTexts)) {
        show_overhead_texts(play);
    }
    if (plain(Role::Vitals) || plain(Role::Breath)) {
        show_vitals(play);
    }
    bool has_risen = false;
    for (const auto& notice : play.take_notices()) {
        has_risen = has_risen || notice.kind == simulation::Notice::Kind::Level;
        // The notices of a new level come before those of its spells.
        has_new_spell_ = has_new_spell_ || (has_risen && notice.kind == simulation::Notice::Kind::NewSpell);
        const auto name = notice.kind == simulation::Notice::Kind::Stolen ? name_of(monsters_, notice.thief)
                                                                          : descriptions_.name(notice.item);
        tell(steam_kind_of(notice.kind), text_of(notice, name, play.character().gold, strings_with_places_),
             is_queued_on_bar(notice.kind));
    }
    if (plain(Role::Notices)) {
        show_notices();
    }
    const auto* body = play.searched();
    const auto searched = body != nullptr ? std::optional(body->creature.number) : std::nullopt;
    if (std::exchange(searched_, searched) != searched) {
        loot_page_ = 0;
    }
    if (body != nullptr && plain(Role::Loot) && !is_under_page) {
        show_body(*body, play);
    }
    const auto* lock = play.lock();
    is_at_lock_ = lock != nullptr;
    // 1.5C `0043f9c0`: a pack that closes without a press on a lockpick leaves none chosen.
    if (is_at_lock_ && is_pack_open()) {
        play.choose_for_lock({});
    }
    if (lock != nullptr && plain(Role::Lock) && !is_under_page) {
        show_lock(*lock, play);
    }
    const auto* moon_bridge = play.moon_bridge();
    is_at_moon_bridge_ = moon_bridge != nullptr;
    if (moon_bridge != nullptr && plain(Role::MoonBridge) && !is_under_page) {
        show_moon_bridge(*moon_bridge, play);
    }
    if (talk == nullptr) {
        lines_shown_ = 0;
    } else if (plain(Role::Conversation) && !is_under_page) {
        show_talk(*talk, play);
    }
    if (plain(Role::Conversation) && is_choosing_heraldry()) {
        show_heraldries(play);
    }
    const auto window = windows_.window();
    has_new_spell_ = has_new_spell_ && window != Role::Spells;
    if (window != Role::Quests) {
        quest_log_.reset();
    } else if (!quest_log_) {
        quest_log_ = play.open_quest_log();
        text_scroll_ = 0;
        chosen_quest_.reset();
    }
    show_plain_window(play);
}

void Ui::show_plain_window(Play& play) {
    const auto window = windows_.window();
    if (!window || !plain(*window)) {
        return;
    }
    switch (*window) {
    case Role::MainMenu: show_plain_main_menu(); break;
    case Role::NewCharacter: show_character_creation(play); break;
    case Role::SavedGames: show_saves(play); break;
    case Role::Quests: show_quests(); break;
    case Role::Inventory: show_items(play); break;
    case Role::Spells: show_spells(play); break;
    case Role::Character: show_character(play); break;
    default: break;
    }
}

std::optional<data::Settings> Ui::show_settings(const data::Settings& settings, SDL_Window* window) {
    take_mouse_settings();
    const ScreenSize present{settings.display.width, settings.display.height};
    const auto size = std::exchange(chosen_size_, std::nullopt).value_or(present);
    sync_settings_page(size, window);
    if (!settings_open_ && options_ == settings.options && keys_ == settings.keys && size == present) {
        return std::nullopt;
    }
    auto edited = settings;
    edited.options = options_;
    edited.keys = keys_;
    std::tie(edited.display.width, edited.display.height) = size;
    if (!settings_open_) {
        return edited;
    }
    ImGui::SetNextWindowPos({ImGui::GetIO().DisplaySize.x - 16.0F, 16.0F}, ImGuiCond_Always, {1.0F, 0.0F});
    ImGui::Begin("Settings (settings.json)", &settings_open_, fixed_window_flags | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PushItemWidth(160.0F);
    ImGui::SeparatorText("main game");
    ImGui::BeginDisabled(!is_in_menu());
    wants_other_main_game_ = ImGui::Button("change the main game...");
    ImGui::EndDisabled();
    if (!is_in_menu()) {
        ImGui::SameLine();
        ImGui::TextUnformatted("from the main menu only");
    }
    ImGui::SeparatorText("display");
    ImGui::Checkbox("fullscreen", &edited.display.fullscreen);
    choose_resolution(edited.display, window);
    ImGui::SeparatorText("sound");
    const auto slide = [](const char* label, std::uint32_t& percent) {
        constexpr std::uint32_t min = 0;
        constexpr std::uint32_t max = 100;
        ImGui::SliderScalar(label, ImGuiDataType_U32, &percent, &min, &max, "%u%%", ImGuiSliderFlags_AlwaysClamp);
    };
    slide("master_volume", edited.options.master_volume);
    slide("music_volume", edited.options.music_volume);
    slide("speech_volume", edited.options.speech_volume);
    slide("sound_volume", edited.options.sound_volume);
    slide("ambient_volume", edited.options.ambient_volume);
    ImGui::InputInt("##sound", &offered_sound_);
    ImGui::SameLine();
    if (ImGui::Button("play the sound with this number")) {
        sounds_.play(offered_sound_);
    }
    ImGui::SeparatorText("mouse and camera");
    slide("mouse_x_sensitivity", edited.options.mouse_x_sensitivity);
    slide("mouse_y_sensitivity", edited.options.mouse_y_sensitivity);
    ImGui::Checkbox("mouse_x_inverted", &edited.options.mouse_x_inverted);
    ImGui::Checkbox("mouse_y_inverted", &edited.options.mouse_y_inverted);
    // These two do nothing in Steam.
    if (!steam_version_) {
        ImGui::Checkbox("mouse_y_locked: the mouse does not look up and down", &edited.options.mouse_y_locked);
        slide("camera_smoothing", edited.options.camera_smoothing);
    }
    ImGui::SeparatorText("fixes");
    ImGui::Checkbox("run_diagonally: run at 45 degrees with the body turned", &edited.fixes.run_diagonally);
    ImGui::Checkbox("tilt_under_water: lean to the pitch also while hovering and fighting",
                    &edited.fixes.tilt_under_water);
    ImGui::Checkbox("orbit_camera: turn round a player who stands still", &edited.fixes.orbit_camera);
    ImGui::Checkbox("stiff_camera: follow the mouse without easing", &edited.fixes.stiff_camera);
    ImGui::Checkbox("damage_stops_healing: no natural healing while drowning, burning or bleeding (Steam rules)",
                    &edited.fixes.damage_stops_healing);
    ImGui::Checkbox("goblin_mage_footsteps: footsteps for the goblin mage", &edited.fixes.goblin_mage_footsteps);
    ImGui::Checkbox("attacks_break_props: every melee hit can break crates and barrels",
                    &edited.fixes.attacks_break_props);
    ImGui::SeparatorText("rules");
    const auto in_play = steam_version_ ? data::GameVersion::Steam : data::GameVersion::Collectors;
    constexpr std::array<const char*, data::rule_group_count> covered{
        "speeds, jumps and rolls", "falls and breath", "hit points that come back by themselves", "random encounters",
        "picking and bashing locks and traps", "what the dead leave", "walking during one, and what ends it",
        "tracks in play (Steam), or the theme of the menu alone (Collector's Edition)"};
    for (std::size_t i = 0; i < covered.size(); ++i) {
        choose_rules(static_cast<data::RuleGroup>(i), covered[i], edited.rules, in_play, has_both_versions_);
    }
    ImGui::SeparatorText("ui");
    auto& [skin, parts] = edited.ui;
    choose_skin("skin, for every part that is not set", skin, all_skins);
    for (std::size_t i = 0; i < data::ui_role_count; ++i) {
        const auto role = static_cast<Role>(i);
        std::vector<data::UiSkin> offered;
        std::ranges::copy_if(all_skins, std::back_inserter(offered), [&](data::UiSkin wanted) {
            auto asked = edited.ui;
            asked.parts[role] = wanted;
            return ui_skin_of(role, asked, steam_version_, has_both_versions_) == wanted;
        });
        if (offered.size() < 2) {
            continue;
        }
        const auto set = parts.find(role);
        auto chosen = set != parts.end() ? std::optional(set->second) : std::nullopt;
        choose_skin(std::string(name_of(role)), chosen, offered);
        if (chosen) {
            parts[role] = *chosen;
        } else {
            parts.erase(role);
        }
    }
    if (ui_skin_of(Role::Compass, edited.ui, steam_version_, has_both_versions_) == data::UiSkin::Collectors) {
        ImGui::Checkbox("compass: show the dial", &edited.options.compass);
    }
    ImGui::Checkbox(steam_version_ ? "target_cone: a cone and the name over the target"
                                   : "target_cone: a cone over the foe or the NPC ahead",
                    &edited.options.target_cone);
    ImGui::PopItemWidth();
    ImGui::End();
    return edited != settings ? std::optional(std::move(edited)) : std::nullopt;
}

void Ui::show_character_creation(Play& play) {
    const auto earlier_choice = choice_;
    const auto& display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos({display.x / 2.0F, display.y / 2.0F}, ImGuiCond_Always, {0.5F, 0.5F});
    ImGui::Begin("A new character", nullptr, fixed_window_flags | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PushItemWidth(240.0F);
    ImGui::InputText("Name", name_.data(), name_.size());
    choose("Race", choice_.race, races_offered, strings_, first_race);
    ImGui::BeginDisabled(!has_female(choice_.race));
    if (ImGui::RadioButton(name_of(strings_, first_sex).c_str(), !choice_.is_female)) {
        choice_.is_female = false;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton(name_of(strings_, first_sex + 1).c_str(), choice_.is_female)) {
        choice_.is_female = true;
    }
    ImGui::EndDisabled();
    if (choice_.race != earlier_choice.race || choice_.is_female != earlier_choice.is_female) {
        choice_.look = rules::first_look(choice_.race, choice_.is_female);
    }
    ImGui::Checkbox("Right-handed", &choice_.is_right_handed);
    choose_look("Skin", choice_.look.skin, data::Look::skins);
    if (const auto styles = rules::hair_styles_of(choice_.race, choice_.is_female); styles > 0) {
        choose_look("Hair style", choice_.look.hair_style, styles);
        choose_look("Hair colour", choice_.look.hair_colour, data::Look::hair_colours);
    }
    choose("Class", choice_.first_class, classes_offered, strings_, first_class);
    choose("Heraldry", choice_.heraldry, rules::offered_heraldries({}, 0), strings_, first_heraldry);
    sounds_.chose(choice_ != earlier_choice);
    ImGui::PopItemWidth();
    ImGui::Spacing();
    ImGui::BeginDisabled(name_.front() == '\0');
    if (ImGui::Button("Play")) {
        auto choice = choice_;
        choice.name = name_.data();
        choice.is_female = choice.is_female && has_female(choice.race);
        begin_new_game(choice, play);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Main menu")) {
        windows_.go_back();
    }
    ImGui::End();
}

void Ui::show_lock(const Play::Lock& lock, Play& play) {
    const auto& at = lock.at;
    const auto& attempt = lock.attempt;
    const bool is_lock = at.effect == 0;
    const auto& display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos({display.x / 2.0F, display.y - 32.0F}, ImGuiCond_Always, {0.5F, 1.0F});
    ImGui::Begin(is_lock ? "A lock###lock" : "A trap###lock", nullptr,
                 fixed_window_flags | ImGuiWindowFlags_AlwaysAutoResize);
    const auto effect_name = ui::LockScreen::first_effect_string + static_cast<std::uint32_t>(at.effect);
    const auto kind = is_lock ? std::string(attempt.jammed() ? "Jammed" : "Locked") : name_of(strings_, effect_name);
    ImGui::Text("%s, level %d, chance %d%%", kind.c_str(), at.level, attempt.chance());
    if (lock.helper != 0) {
        ImGui::Text("With %s", name_of(items_, static_cast<std::uint32_t>(lock.helper)).c_str());
    }

    // The symbols by their numbers, with the one under the pointer in brackets.
    const auto under = static_cast<std::size_t>(attempt.position());
    std::string ring;
    for (std::size_t place = 0; place < attempt.ring().size(); ++place) {
        const auto symbol = std::to_string(attempt.ring()[place] + 1);
        ring += attempt.running() && place == under ? '[' + symbol + ']' : ' ' + symbol + ' ';
    }
    ImGui::TextUnformatted(ring.c_str());
    if (attempt.countdown() > 0.0F) {
        ImGui::Text("Starts in %d", static_cast<int>(std::ceil(attempt.countdown())));
    }

    // An answer can end the attempt, so it is given once nothing reads the attempt any more.
    std::optional<std::size_t> picked;
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("To find:");
    for (std::size_t i = 0; i < attempt.wanted_symbols().size(); ++i) {
        const auto& [symbol, found] = attempt.wanted_symbols()[i];
        ImGui::SameLine();
        ImGui::PushID(static_cast<int>(i));
        ImGui::BeginDisabled(found || !attempt.running() || attempt.automatic());
        if (ImGui::Button(std::to_string(symbol + 1).c_str())) {
            picked = i;
        }
        ImGui::EndDisabled();
        ImGui::PopID();
    }
    ImGui::BeginDisabled(!attempt.can_start());
    const bool starts = ImGui::Button(is_lock ? "Pick the lock" : "Disarm");
    ImGui::SameLine();
    const auto progress = attempt.is_steam_version() ? " (" + std::to_string(attempt.bash_progress()) + "%)" : "";
    const bool bashes = ImGui::Button(("Bash" + progress + "###bash").c_str());
    ImGui::SameLine();
    if (ImGui::Button("Inventory")) {
        windows_.open(Role::Inventory, OpenWindows::keys_tab);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    const bool leaves = ImGui::Button("Leave");
    ImGui::End();

    if (picked) {
        play.pick_symbol(*picked);
    } else if (starts) {
        play.start_lock();
    } else if (bashes) {
        sounds_.bash(attempt, random_);
        play.bash_lock();
    } else if (leaves) {
        play.leave_lock();
    }
}

void Ui::show_moon_bridge(const rules::MoonBridgeChoice& choice, Play& play) {
    using rules::MoonBridgeChoice;
    // A bridge by its name and its runes, which are shown by their numbers from 1.
    const auto numbers = [](std::span<const std::uint8_t> runes) {
        std::string text;
        for (const auto rune : runes) {
            text += ' ' + std::to_string(rune + 1);
        }
        return text;
    };
    const auto described = [&](std::size_t bridge) {
        const auto name = MoonBridgeChoice::first_name_string + static_cast<std::uint32_t>(bridge);
        return name_of(strings_, name) + ':' + numbers(choice.bridges()[bridge].runes);
    };
    const auto& display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos({display.x / 2.0F, display.y - 32.0F}, ImGuiCond_Always, {0.5F, 1.0F});
    ImGui::Begin("Moon Bridge###moon bridge", nullptr, fixed_window_flags | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::Text("Here: %s", described(choice.at()).c_str());
    ImGui::BeginDisabled(choice.is_departing());
    const bool shows_previous = ImGui::ArrowButton("previous", ImGuiDir_Left);
    ImGui::SameLine();
    const bool shows_next = ImGui::ArrowButton("next", ImGuiDir_Right);
    ImGui::SameLine();
    ImGui::TextUnformatted(described(choice.shown()).c_str());

    // A press can start the departure, so it is passed on once nothing reads the choice any more.
    std::optional<std::uint8_t> picked;
    const bool has_all = choice.picked().size() == MoonBridgeChoice::runes_to_pick;
    for (std::uint8_t rune = 0; rune < data::MoonBridge::rune_count; ++rune) {
        if (rune % 3 != 0) {
            ImGui::SameLine();
        }
        ImGui::BeginDisabled(has_all || !choice.is_rune_known(rune) || choice.is_rune_picked(rune));
        if (ImGui::Button(std::to_string(rune + 1).c_str(), {32.0F, 0.0F})) {
            picked = rune;
        }
        ImGui::EndDisabled();
    }
    ImGui::Text("Picked:%s", numbers(choice.picked()).c_str());
    // As the page of the version in play: that of the Collector's Edition departs with the third rune.
    bool activates = false;
    bool clears = false;
    if (steam_version_) {
        ImGui::BeginDisabled(!choice.can_activate());
        activates = ImGui::Button("Activate");
        ImGui::EndDisabled();
        ImGui::SameLine();
        clears = ImGui::Button("Clear");
        ImGui::SameLine();
    }
    const bool leaves = ImGui::Button("Leave");
    ImGui::EndDisabled();
    ImGui::End();

    if (picked) {
        play.pick_rune(*picked);
    }
    if (activates || (picked && !steam_version_)) {
        play.activate_moon_bridge();
    } else if (clears) {
        play.clear_runes();
    } else if (leaves) {
        play.leave_moon_bridge();
    } else if (shows_previous || shows_next) {
        play.show_next_moon_bridge(shows_next ? 1 : -1);
    }
}

void Ui::show_talk(const Play::Talk& talk, Play& play) {
    const auto& display = ImGui::GetIO().DisplaySize;
    const auto& style = ImGui::GetStyle();
    ImGui::SetNextWindowPos({display.x / 2.0F, display.y - 16.0F}, ImGuiCond_Always, {0.5F, 1.0F});
    ImGui::SetNextWindowSize({std::min(display.x - 32.0F, 760.0F), display.y * 0.45F}, ImGuiCond_Always);
    const auto who = monsters_.find(talk.kind);
    const auto name = who != monsters_.end() ? who->second : std::string("A conversation");
    ImGui::Begin((name + "###talk").c_str(), nullptr, fixed_window_flags);

    const auto rows_below = static_cast<float>(std::max<std::size_t>(talk.replies.size() + 1, 3));
    ImGui::BeginChild("said", {0.0F, -rows_below * ImGui::GetFrameHeightWithSpacing()}, ImGuiChildFlags_Borders);
    for (const auto& line : play.said()) {
        using Kind = simulation::NpcScript::Line::Kind;
        const auto text = text_of(line, name_of(items_, static_cast<std::uint32_t>(line.number)), strings_with_places_);
        if (line.kind == Kind::Npc || line.kind == Kind::Player) {
            const auto by = line.kind == Kind::Npc ? name_of(monsters_, line.npc_kind) : play.character().name;
            ImGui::TextWrapped("%s: %s", by.c_str(), text.c_str());
        } else {
            ImGui::TextWrapped("^ %s ^", text.c_str());
        }
        ImGui::Spacing();
    }
    if (std::exchange(lines_shown_, play.said().size()) != play.said().size()) {
        ImGui::SetScrollHereY(1.0F);
    }
    ImGui::EndChild();

    if (!talk.replies.empty()) {
        for (std::size_t i = 0; i < talk.replies.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Button(talk.replies[i].c_str())) {
                play.answer(i);
            }
            ImGui::PopID();
        }
    } else {
        const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        for (std::size_t i = 0; i < talk.topics.size(); ++i) {
            const auto& topic = talk.topics[i];
            ImGui::PushID(static_cast<int>(i));
            const bool asked = topic.kind == simulation::NpcScript::Topic::Kind::Asked;
            ImGui::PushStyleColor(ImGuiCol_Text, style.Colors[asked ? ImGuiCol_TextDisabled : ImGuiCol_Text]);
            if (ImGui::Button(topic.text.c_str())) {
                play.ask(topic.text);
            }
            ImGui::PopStyleColor();
            ImGui::PopID();
            if (i + 1 < talk.topics.size()) {
                const float next = ImGui::CalcTextSize(talk.topics[i + 1].text.c_str()).x + 2.0F * style.FramePadding.x;
                if (ImGui::GetItemRectMax().x + style.ItemSpacing.x + next < right) {
                    ImGui::SameLine();
                }
            }
        }
    }
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - ImGui::GetFrameHeightWithSpacing() - style.WindowPadding.y / 2.0F);
    if (ImGui::Button("Goodbye")) {
        play.end_talk();
    }
    ImGui::End();
}

void Ui::show_quest(std::uint32_t quest) const {
    const auto [name, task] = texts_of_quest(quest);
    ImGui::TextWrapped("%s", unmarked(name).c_str());
    if (!task.empty()) {
        ImGui::Indent();
        ImGui::TextWrapped("%s", task.c_str());
        ImGui::Unindent();
    }
}

void Ui::show_quests() {
    bool open = true;
    ImGui::SetNextWindowSize({520.0F, 360.0F}, ImGuiCond_Appearing);
    ImGui::Begin("Quests", &open, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse);
    for (const auto quest : *quest_log_) {
        show_quest(quest);
    }
    if (quest_log_->empty()) {
        ImGui::TextDisabled("None yet.");
    }
    ImGui::End();
    if (!open) {
        windows_.close();
    }
}

void Ui::show_text() {
    const auto number = windows_.text()->number;
    bool open = true;
    ImGui::SetNextWindowSize({520.0F, 360.0F}, ImGuiCond_Appearing);
    ImGui::Begin(is_item_text_open() ? "A letter" : "A new quest", &open,
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse);
    if (is_item_text_open()) {
        ImGui::TextWrapped("%s", unmarked(name_of(quests_, number)).c_str());
    } else {
        show_quest(number);
    }
    ImGui::End();
    if (!open) {
        windows_.close();
    }
}

void Ui::show_message_box() {
    const auto& message = *windows_.box();
    auto text = message.text;
    std::ranges::replace(text, '~', '\n');
    const auto& display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos({display.x / 2.0F, display.y / 2.0F}, ImGuiCond_Always, {0.5F, 0.5F});
    ImGui::Begin("###message box", nullptr, fixed_window_flags | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::TextUnformatted(text.c_str());
    const auto button = [&](std::uint32_t word, OpenWindows::Answer answer) {
        if (ImGui::Button(name_of(strings_, word).c_str()) && windows_.answer_message_box(answer) &&
            !is_steam_question()) {
            sounds_.answered();
        }
    };
    using ui::SteamMessageBox;
    button(message.asks ? SteamMessageBox::yes_string : SteamMessageBox::ok_string, OpenWindows::Answer::Yes);
    if (message.asks) {
        ImGui::SameLine();
        button(SteamMessageBox::no_string, OpenWindows::Answer::No);
    }
    ImGui::End();
}

void Ui::show_items(Play& play) {
    using Hand = rules::Inventory::Hand;
    const auto& character = play.character();
    const auto& inventory = play.inventory();
    const auto* in_hand = rules::carried_in_hand(character, *item_table_);
    // The lock or the trap that the player can still choose a lockpick for.
    const auto* lock = play.lock();
    if (lock != nullptr && !lock->attempt.can_start()) {
        lock = nullptr;
    }
    const auto lockpicks = lock != nullptr ? rules::lockpicks_of(character, *item_table_) : std::vector<std::size_t>{};
    // Performed after the list is shown, because it can change the list.
    std::function<void()> requested;
    bool open = true;
    ImGui::SetNextWindowSize({480.0F, 420.0F}, ImGuiCond_Appearing);
    ImGui::Begin((character.name + " carries###items").c_str(), &open,
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse);
    ImGui::BeginDisabled(play.player().dead());
    for (std::size_t i = 0; i < character.carried.size(); ++i) {
        const auto& carried = character.carried[i];
        if (carried.learned) {
            continue;
        }
        const auto offer = [&](const std::string& label, std::function<void()> action) {
            ImGui::SameLine();
            if (ImGui::SmallButton(label.c_str())) {
                requested = std::move(action);
            }
        };
        ImGui::PushID(static_cast<int>(i));
        ImGui::Text("%d x %s%s", carried.amount, name_of(items_, static_cast<std::uint32_t>(carried.item)).c_str(),
                    &carried == in_hand ? " (in hand)" : carried.worn ? " (worn)" : "");
        if (carried.worn) {
            offer("Take off", [&play, i] { play.take_off(i); });
        }
        if (inventory.can_put_on(character, i)) {
            offer("Put on", [this, &play, i] { sounds_.moved(play.put_on(i, Hand::Main)); });
        }
        if (inventory.can_put_on(character, i, Hand::Second)) {
            offer("Second hand", [this, &play, i] { sounds_.moved(play.put_on(i, Hand::Second)); });
        }
        if (carried.cooldown > 0.0F) {
            ImGui::SameLine();
            ImGui::TextDisabled("%.0f s", std::ceil(carried.cooldown));
        } else if (inventory.can_use(character, i)) {
            offer("Use", [&play, i] { play.use_item(i); });
        }
        if (play.spell_book().can_learn(character, carried.item)) {
            offer("Learn", [&play, i] { play.learn(i); });
        }
        if (std::ranges::find(lockpicks, i) != lockpicks.end()) {
            if (lock->helper == carried.item) {
                offer("Put back", [&play] { play.choose_for_lock({}); });
            } else {
                offer(lock->at.effect == 0 ? "For the lock" : "For the trap", [this, &play, i] {
                    play.choose_for_lock(i);
                    windows_.close();
                });
            }
        }
        ImGui::PopID();
        if (const auto more = condition_and_make(carried, *item_table_); !more.empty()) {
            ImGui::TextDisabled("    %s", more.c_str());
        }
    }
    if (character.carried.empty()) {
        ImGui::TextDisabled("Nothing.");
    }
    ImGui::EndDisabled();
    ImGui::Separator();
    ImGui::Text("Gold: %d", character.gold);
    ImGui::End();
    if (!open) {
        windows_.close();
    }
    if (requested) {
        requested();
    }
}

void Ui::show_spells(Play& play) {
    const auto& character = play.character();
    // Performed after the list is shown, because it can change the list.
    std::function<void()> requested;
    bool open = true;
    ImGui::SetNextWindowSize({480.0F, 420.0F}, ImGuiCond_Appearing);
    ImGui::Begin((character.name + " casts###spells").c_str(), &open,
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse);
    if (steam_version_) {
        ImGui::Text("Mana: %d", character.mana);
        ImGui::Separator();
    }
    const auto entries = play.spells();
    for (const auto& entry : entries) {
        const auto& carried = character.carried[entry.place];
        ImGui::PushID(static_cast<int>(entry.place));
        ImGui::BeginDisabled(entry.refusal != rules::Refusal::None);
        if (ImGui::SmallButton("Cast")) {
            requested = [this, &play, place = entry.place] { sounds_.cast(play.cast(place)); };
            open = false;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextUnformatted(name_of(items_, static_cast<std::uint32_t>(carried.item)).c_str());
        if (entry.mana > 0) {
            ImGui::SameLine();
            ImGui::TextDisabled("%d mana", entry.mana);
        }
        if (entry.casts) {
            ImGui::SameLine();
            ImGui::TextDisabled("%d left", *entry.casts);
        }
        if (carried.cooldown > 0.0F) {
            ImGui::SameLine();
            ImGui::TextDisabled("%.0f s", std::ceil(carried.cooldown));
        } else if (entry.refusal != rules::Refusal::None) {
            ImGui::SameLine();
            ImGui::TextDisabled("(%s)", reason_of(entry.refusal));
        }
        ImGui::PopID();
    }
    if (entries.empty()) {
        ImGui::TextDisabled("No spells.");
    }
    bool can_mix = false;
    for (const auto& recipe : spells_->reagents) {
        const int max_count = play.spell_book().max_mixtures(character, recipe);
        if (max_count < 1) {
            continue;
        }
        if (!std::exchange(can_mix, true)) {
            ImGui::SeparatorText("From the reagents");
        }
        ImGui::PushID(&recipe);
        if (ImGui::SmallButton("Mix")) {
            requested = [this, &play, &recipe, max_count] {
                sounds_.mixed(!play.player().dead());
                play.mix(recipe, max_count);
            };
        }
        ImGui::PopID();
        ImGui::SameLine();
        ImGui::Text("%d x %s", max_count, name_of(items_, recipe.item).c_str());
    }
    ImGui::End();
    if (!open) {
        windows_.close();
    }
    if (requested) {
        requested();
    }
}

void Ui::show_character(Play& play) {
    const auto& character = play.character();
    const auto& growth = play.growth();
    // Performed after the page is shown, because it changes what the page lists.
    std::function<void()> requested;
    const auto offer = [&](int price, int points, std::function<void()> action) {
        ImGui::SameLine();
        ImGui::BeginDisabled(price > points);
        if (ImGui::SmallButton("+")) {
            requested = std::move(action);
        }
        ImGui::EndDisabled();
        if (!steam_version_) {
            ImGui::SameLine();
            ImGui::TextDisabled("%d points", price);
        }
    };
    bool open = true;
    ImGui::SetNextWindowSize({460.0F, 560.0F}, ImGuiCond_Appearing);
    ImGui::Begin((character.name + "###character").c_str(), &open,
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse);
    ImGui::Text("Level %d, experience %d of %d", character.level, character.experience,
                growth.next_level(character).shown);
    if (steam_version_) {
        ImGui::Text("Points: %d for attributes, %d for skills", character.attribute_points, character.points);
    } else {
        ImGui::Text("Points: %d", character.points);
    }
    ImGui::BeginDisabled(play.player().dead());
    ImGui::SeparatorText("Attributes");
    for (std::uint8_t i = 0; i < data::attribute_count; ++i) {
        const auto attribute = static_cast<data::Attribute>(i);
        ImGui::PushID(i);
        ImGui::Text("%s: %d", name_of(strings_, first_attribute + i).c_str(),
                    rules::attribute_in_use(character, attribute));
        offer(growth.price(character, attribute), steam_version_ ? character.attribute_points : character.points,
              [this, &play, attribute] { sounds_.raised(play.raise(attribute)); });
        ImGui::PopID();
    }
    ImGui::SeparatorText("Skills");
    for (const auto skill : character_rules_->skill_order) {
        const int level = rules::skill_of(character, skill);
        const auto price = growth.price_of_skill(character, skill);
        if (level < 1 && !price) {
            continue;
        }
        ImGui::PushID(data::attribute_count + skill);
        ImGui::Text("%s: %d", name_of(strings_, first_skill + skill).c_str(), level);
        if (const auto gained_experience = character.skill_experience.find(skill);
            gained_experience != character.skill_experience.end()) {
            ImGui::SameLine();
            ImGui::TextDisabled("experience %d of %d", gained_experience->second,
                                growth.skill_experience_for_next_level(character, skill));
        }
        if (price) {
            offer(*price, character.points, [this, &play, skill] { sounds_.raised(play.raise_skill(skill)); });
        }
        ImGui::PopID();
    }
    ImGui::EndDisabled();
    ImGui::End();
    if (!open) {
        windows_.close();
    }
    if (requested) {
        requested();
    }
}

// shortcut: shows everything on one page, while the game shows four of the ten at a time.
void Ui::show_body(const simulation::Actor& body, Play& play) {
    const auto& display = ImGui::GetIO().DisplaySize;
    bool open = true;
    ImGui::SetNextWindowPos({display.x / 2.0F, display.y / 2.0F}, ImGuiCond_Appearing, {0.5F, 0.0F});
    ImGui::Begin((name_of(monsters_, body.creature.kind) + "###body").c_str(), &open,
                 fixed_window_flags | ImGuiWindowFlags_AlwaysAutoResize);
    std::optional<std::size_t> taken;
    for (std::size_t i = 0; i < body.holds.size(); ++i) {
        if (body.holds[i] == 0) {
            ImGui::Dummy({0.0F, ImGui::GetFrameHeight()});
            continue;
        }
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::Button(name_of(items_, body.holds[i]).c_str())) {
            taken = i;
        }
        ImGui::PopID();
    }
    ImGui::TextDisabled("Use the body again to take all.");
    ImGui::End();
    if (taken) {
        play.take_from_corpse(*taken);
    }
    if (!open) {
        play.end_search();
    }
}

void Ui::tell(ui::SteamNotices::Kind kind, std::string text, bool waits) {
    if (steam_notices_) {
        steam_notices_->push(kind, std::move(text));
    } else if (message_bar_) {
        message_bar_->push(std::move(text), waits);
    } else {
        notices_.push_back({std::move(text), notice_seconds});
    }
}

void Ui::show_notices() const {
    auto* behind = ImGui::GetBackgroundDrawList();
    float y = 2.0F * text_padding;
    for (const auto& [text, seconds_left] : notices_) {
        const auto size = ImGui::CalcTextSize(text.c_str());
        behind->AddRectFilled({text_padding, y - text_padding},
                              {size.x + 3.0F * text_padding, y + size.y + text_padding}, IM_COL32(0, 0, 0, 170), 4.0F);
        behind->AddText({2.0F * text_padding, y}, IM_COL32_WHITE, text.c_str());
        y += size.y + 2.0F * text_padding;
    }
}

void Ui::show_vitals(const Play& play) const {
    const auto& display = ImGui::GetIO().DisplaySize;
    const auto& character = play.character();
    std::string text;
    if (plain(Role::Vitals)) {
        text = character.name + ": " + std::to_string(character.hit_points) + " of " +
               std::to_string(play.max_hit_points()) + " hit points";
    }
    if (plain(Role::Breath) && play.breath() < play.max_breath()) {
        text += (text.empty() ? "Breath " : ", breath ") + std::to_string(play.breath()) + " of " +
                std::to_string(play.max_breath());
    }
    if (plain(Role::Vitals) && play.player().dead()) {
        text += ". Dead: Home goes back to the saved game.";
    }
    if (text.empty()) {
        return;
    }
    const auto size = ImGui::CalcTextSize(text.c_str());
    const ImVec2 corner{2.0F * text_padding, display.y - size.y - 2.0F * text_padding};
    auto* behind = ImGui::GetBackgroundDrawList();
    behind->AddRectFilled({corner.x - text_padding, corner.y - text_padding},
                          {corner.x + size.x + text_padding, corner.y + size.y + text_padding}, IM_COL32(0, 0, 0, 170),
                          4.0F);
    behind->AddText(corner, play.player().dead() ? IM_COL32(255, 96, 96, 255) : IM_COL32_WHITE, text.c_str());
}

void Ui::show_overhead_texts(const Play& play) const {
    const auto& display = ImGui::GetIO().DisplaySize;
    if (display.y <= 0.0F) {
        return;
    }
    auto* behind = ImGui::GetBackgroundDrawList();
    for (const auto& overhead : play.overhead_texts()) {
        const auto at = play.on_screen(overhead.above, display.x / display.y);
        if (!at) {
            continue;
        }
        const auto size = ImGui::CalcTextSize(overhead.text.c_str(), nullptr, false, overhead_text_width);
        const ImVec2 corner{at->x * display.x - size.x / 2.0F, at->y * display.y - size.y - 2.0F * text_padding};
        behind->AddRectFilled({corner.x - text_padding, corner.y - text_padding},
                              {corner.x + size.x + text_padding, corner.y + size.y + text_padding},
                              IM_COL32(0, 0, 0, 170), 4.0F);
        behind->AddText(ImGui::GetFont(), ImGui::GetFontSize(), corner, IM_COL32_WHITE, overhead.text.c_str(), nullptr,
                        overhead_text_width);
    }
}
