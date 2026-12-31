#include "rulesets.h"
#include "ui.h"

#include "engine/formats/font.h"
#include "engine/formats/string_table.h"
#include "engine/formats/text.h"
#include "engine/formats/text_pak.h"
#include "engine/rules/item_quality.h"
#include "engine/scene/portrait.h"
#include "engine/ui/atlas.h"
#include "engine/ui/fallback_font.h"
#include "engine/ui/item_icons.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <functional>
#include <iterator>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

using namespace odl;

namespace {

// The strings of D6STRING.DAT that name the races, the classes, the sexes and the heraldries.
constexpr std::uint32_t first_attribute = 1100;
constexpr std::uint32_t first_race = 1300;
constexpr std::uint32_t first_class = 1400;
constexpr std::uint32_t first_sex = 1500;
constexpr std::uint32_t first_skill = 1800;
constexpr std::uint32_t first_heraldry = 2400;
// How many of each a new character can choose from: docs/systems/character-growth.md.
constexpr std::uint8_t races_offered = 7;
constexpr std::uint8_t classes_offered = 4;
constexpr std::uint8_t heraldries_offered = 5;
// From this id on, the text pak has ten ids per quest: the title and, in the Steam release, the task two ids later.
constexpr std::uint32_t first_quest_text = 10000;
constexpr std::uint32_t texts_of_a_quest = 10;
constexpr std::uint32_t task_of_a_quest = 2;
constexpr std::int8_t quest_open = 1;

constexpr float overhead_text_width = 360.0F;
constexpr float text_padding = 6.0F;
constexpr ImGuiWindowFlags in_its_place = ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse |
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
std::map<std::uint32_t, std::string> names_in(const Game& game, std::string_view file) {
    std::map<std::uint32_t, std::string> names;
    try {
        for (const auto& entry : Table::parse(game.install.read(file)).entries) {
            names[entry.id] = unmarked(formats::utf8_of(entry.text));
        }
    } catch (const std::exception& error) {
        game.install.report("the windows have numbers for names: " + std::string(error.what()));
    }
    return names;
}

std::string name_of(const std::map<std::uint32_t, std::string>& names, std::uint32_t number) {
    const auto found = names.find(number);
    return found != names.end() ? found->second : "#" + std::to_string(number);
}

// A combo box for `count` choices whose names have consecutive string ids.
void choose(const char* label, std::uint8_t& chosen, std::uint8_t first, std::uint8_t count,
            const std::map<std::uint32_t, std::string>& names, std::uint32_t first_name) {
    if (!ImGui::BeginCombo(label, name_of(names, first_name + chosen).c_str())) {
        return;
    }
    for (auto one = first; one < first + count; ++one) {
        if (ImGui::Selectable(name_of(names, first_name + one).c_str(), one == chosen)) {
            chosen = one;
        }
    }
    ImGui::EndCombo();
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
    const bool applies = !is_set || can_go_by(group, chosen->second, in_play, has_both);
    if (ImGui::BeginCombo((std::string(name_of(group)) + ": " + covers).c_str(), shown.c_str())) {
        if (ImGui::Selectable(unset.c_str(), !is_set)) {
            rules.erase(group);
        }
        for (const auto version : {data::GameVersion::Collectors, data::GameVersion::Steam}) {
            const bool can = can_go_by(group, version, in_play, has_both);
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
    // A display has a mode for each refresh rate of a size, and need not have one of the default size.
    std::set<std::pair<std::uint32_t, std::uint32_t>, std::greater<>> sizes{
        {data::Display().width, data::Display().height}};
    int count = 0;
    SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(SDL_GetDisplayForWindow(window), &count);
    for (int i = 0; i < count; ++i) {
        sizes.emplace(modes[i]->w, modes[i]->h);
    }
    SDL_free(modes);
    for (const auto& [width, height] : sizes) {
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
    }
    return "";
}

// The window that a key opens and shuts.
std::optional<data::UiRole> window_of(SDL_Scancode key) {
    switch (key) {
    case SDL_SCANCODE_L: return data::UiRole::Quests;
    case SDL_SCANCODE_I: return data::UiRole::Inventory;
    case SDL_SCANCODE_B: return data::UiRole::Spells;
    case SDL_SCANCODE_C: return data::UiRole::Character;
    default: return std::nullopt;
    }
}

using SymbolsToFind = std::array<ui::LockScreen::ToFind, rules::LockAttempt::max_to_find>;

bool has_female(std::uint8_t race) { return data::player_body_type(race, true) != data::player_body_type(race, false); }

} // namespace

Ui::Ui(const Game& game, const render::Device& device, VkRenderPass render_pass, data::UiChoice skins,
       VkFormat colour_format)
    : item_table_(&game.tables.items), character_rules_(&game.tables.character_rules),
      spells_(&game.tables.spells), steam_version_(game.install.is_steam_version()),
      has_both_versions_(game.other_version.has_value()),
      strings_(names_in<formats::StringTable>(game, "D6STRING.DAT")),
      items_(names_in<formats::StringTable>(game, "iname.dat")),
      monsters_(names_in<formats::StringTable>(game, "mname.dat")),
      quests_(names_in<formats::TextPak>(game, game.install.is_steam_version() ? "QUESTTEXT.PAK" : "TEXTPAK.000")),
      renderer_(device, render_pass),
      portrait_target_(device, VkExtent2D{scene::portrait_size, scene::portrait_size}, colour_format) {
    set_skins(game, std::move(skins));
}

void Ui::set_skins(const Game& game, data::UiChoice skins) {
    skins_ = std::move(skins);
    status_bar_.reset();
    player_frame_.reset();
    breath_meter_.reset();
    lock_screen_.reset();
    steam_lock_screen_.reset();
    item_icons_.clear();
    portrayed_.reset();
    textures_ = 0;
    if (ui_skin_of(Role::Vitals, skins_, steam_version_) == data::UiSkin::Collectors) {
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
        status_bar_ = std::move(bar);
    }
    if (ui_skin_of(Role::Vitals, skins_, steam_version_) == data::UiSkin::Steam) {
        using ui::PlayerFrame;
        frame_art_ = ui::read_art(game.install.read(PlayerFrame::texture_file), ui::Transparency::Alpha);
        player_frame_ = PlayerFrame{.texture = texture(frame_art_),
                                    .portrait = {},
                                    .class_icons = art(game, PlayerFrame::class_icons_file, ui::Transparency::Alpha),
                                    .white = texture({1, 1, false, std::vector(4, std::byte{255})}),
                                    .name_font = atlas_font(game, PlayerFrame::name_font_number, true),
                                    .level_font = atlas_font(game, PlayerFrame::level_font_number, false)};
    }
    if (ui_skin_of(Role::Lock, skins_, steam_version_) == data::UiSkin::Collectors) {
        using ui::LockScreen;
        using ui::Transparency;
        LockScreen screen;
        screen.frame = art(game, LockScreen::frame_file, Transparency::GreenKey);
        screen.button = art(game, LockScreen::button_file, Transparency::GreenKey);
        screen.grey_frame = art(game, LockScreen::grey_frame_file, Transparency::GreenKey);
        screen.gold_frame = art(game, LockScreen::gold_frame_file, Transparency::GreenKey);
        for (std::size_t i = 0; i < screen.countdown.size(); ++i) {
            screen.countdown[i] = art(game, LockScreen::countdown_files[i], Transparency::GreenKey);
        }
        for (std::size_t symbol = 0; symbol < LockScreen::symbol_count; ++symbol) {
            screen.plain_symbols[symbol] = art(game, LockScreen::plain_symbol_file(symbol), Transparency::Opaque);
            screen.coloured_symbols[symbol] =
                art(game, LockScreen::coloured_symbol_file(symbol), Transparency::Opaque);
        }
        screen.white = texture({1, 1, false, std::vector(4, std::byte{255})});
        screen.label_font = bitmap_font(game, LockScreen::label_font_slot);
        screen.value_font = bitmap_font(game, LockScreen::value_font_slot);
        screen.hint_font = bitmap_font(game, LockScreen::hint_font_slot);
        for (std::size_t word = 0; word < LockScreen::word_count; ++word) {
            screen.words[word] = name_of(strings_, LockScreen::word_strings[word]);
        }
        for (std::size_t effect = 0; effect < LockScreen::effect_count; ++effect) {
            screen.effects[effect] =
                name_of(strings_, LockScreen::first_effect_string + static_cast<std::uint32_t>(effect));
        }
        lock_screen_ = std::move(screen);
    }
    if (ui_skin_of(Role::Lock, skins_, steam_version_) == data::UiSkin::Steam) {
        using ui::SteamLockScreen;
        SteamLockScreen screen;
        screen.texture = art(game, SteamLockScreen::texture_file, ui::Transparency::Alpha);
        screen.highlight = art(game, SteamLockScreen::highlight_file, ui::Transparency::Alpha);
        screen.white = texture({1, 1, false, std::vector(4, std::byte{255})});
        screen.title_font = atlas_font(game, SteamLockScreen::title_font_number, false);
        screen.label_font = atlas_font(game, SteamLockScreen::label_font_number, false);
        screen.value_font = atlas_font(game, SteamLockScreen::value_font_number, false);
        screen.caption_font = atlas_font(game, SteamLockScreen::caption_font_number, false);
        screen.countdown_font = atlas_font(game, SteamLockScreen::countdown_font_number, false);
        for (std::size_t word = 0; word < SteamLockScreen::word_count; ++word) {
            screen.words[word] = name_of(strings_, SteamLockScreen::word_strings[word]);
        }
        for (std::size_t effect = 0; effect < ui::LockScreen::effect_count; ++effect) {
            screen.effects[effect] =
                name_of(strings_, ui::LockScreen::first_effect_string + static_cast<std::uint32_t>(effect));
        }
        steam_lock_screen_ = std::move(screen);
    }
    if (lock_screen_ || steam_lock_screen_) {
        load_item_icons(game);
    }
    if (ui_skin_of(Role::Breath, skins_, steam_version_) == data::UiSkin::Custom) {
        using ui::custom::BreathMeter;
        breath_meter_ = BreathMeter::loaded(game.install.read(BreathMeter::plate_file),
                                            game.install.read(BreathMeter::bubble_file),
                                            [&](const formats::Image& image) { return texture(image); });
    }
}

void Ui::load_item_icons(const Game& game) {
    using data::IconTable;
    if (steam_version_) {
        using ui::SteamItemIcons;
        std::array<std::uint32_t, SteamItemIcons::page_count> pages{};
        for (std::size_t page = 0; page < pages.size(); ++page) {
            pages[page] = art(game, SteamItemIcons::page_file(page), ui::Transparency::GreenKey).number;
        }
        for (std::size_t icon = 0; icon < SteamItemIcons::icon_count; ++icon) {
            const auto place = SteamItemIcons::place(icon);
            item_icons_.push_back({pages[place.page], place.source});
        }
        return;
    }
    std::vector<formats::Image> icons;
    for (const auto& file : game.tables.icons.item_icons) {
        icons.push_back(ui::read_art(game.install.read(std::string(IconTable::item_icon_folder) + '/' + file),
                                     ui::Transparency::GreenKey));
    }
    if (icons.empty()) {
        return;
    }
    const auto atlas = ui::pack(icons);
    const auto number = texture(atlas.image).number;
    for (const auto& place : atlas.places) {
        item_icons_.push_back({number, place});
    }
}

// 1.5C `0043f3f6`, Steam `0044dc56`. Steam's atlases have no icon of an item that is worn, and Steam shows icon 0
// for a number that it does not have.
std::optional<ui::Region> Ui::lock_screen_icon(std::int32_t item) const {
    if (item <= 0 || static_cast<std::size_t>(item) > item_table_->count() || item_icons_.empty()) {
        return std::nullopt;
    }
    const auto& record = item_table_->item(static_cast<std::size_t>(item));
    const std::size_t icon = !steam_version_ && record.worn_icon != 0 ? record.worn_icon : record.icon;
    const std::size_t unknown = steam_version_ ? 0 : data::IconTable::unknown_item_icon;
    const std::size_t shown = icon < item_icons_.size() ? icon : unknown;
    return shown < item_icons_.size() ? std::optional(item_icons_[shown]) : std::nullopt;
}

ui::LockScreen::Attempt Ui::shown_attempt(const Play& play, std::span<ui::LockScreen::ToFind> to_find) const {
    const auto& lock = *play.lock();
    const auto& attempt = lock.attempt;
    const auto wanted = attempt.to_find();
    std::ranges::transform(wanted, to_find.begin(), [](const rules::LockAttempt::ToFind& symbol) {
        return ui::LockScreen::ToFind{symbol.symbol, symbol.found};
    });
    ui::LockScreen::Attempt shown{.effect = lock.at.effect,
                                  .level = lock.at.level,
                                  .jammed = attempt.jammed(),
                                  .chance = attempt.chance(),
                                  .inspect_chance = attempt.inspect_chance(),
                                  .ring = attempt.ring(),
                                  .to_find = to_find.first(wanted.size()),
                                  .countdown = attempt.countdown(),
                                  .running = attempt.running(),
                                  .automatic = attempt.automatic(),
                                  .position = attempt.position(),
                                  .chosen_item = lock_screen_icon(lock.helper),
                                  .bash_progress = attempt.bash_progress(),
                                  .bash_chance = attempt.bash_chance()};
    const auto& lockpicks = ui::SteamLockScreen::lockpick_items;
    for (std::size_t place = 0; place < lockpicks.size(); ++place) {
        if (play.character().carries(lockpicks[place])) {
            shown.lockpicks[place] = lock_screen_icon(lockpicks[place]);
            if (lock.helper == lockpicks[place]) {
                shown.chosen_lockpick = place;
            }
        }
    }
    return shown;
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
    const auto* imported = game.tables.fonts.atlas_font(number);
    if (imported == nullptr) {
        throw std::runtime_error("the game has no atlas font of number " + std::to_string(number));
    }
    auto font = formats::AtlasFont::parse(game.install.read(imported->file));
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
    return texture(ui::read_art(game.install.read(file), transparency));
}

ui::Texture Ui::texture(const formats::Image& image) {
    renderer_.set_texture(textures_, image);
    return {textures_++, static_cast<float>(image.width), static_cast<float>(image.height)};
}

void Ui::advance(float seconds, const Play& play) {
    if (breath_meter_) {
        const auto& character = play.character();
        const auto max_breath = static_cast<float>(play.max_breath());
        breath_meter_->advance(seconds, max_breath - character.under_water_for, max_breath,
                               character.under_water_for > 0.0F && !play.player().dead());
    }
}

void Ui::prepare(Play& play, VkExtent2D screen) {
    if (!player_frame_ || screen.width == 0 || screen.height == 0) {
        return;
    }
    // shortcut: the portrait is stale by what the scene dresses the player by alone; when its model can change
    // otherwise (another player, another shape), have the scenes say when they rebuild it.
    const auto* dress = play.shown_dress();
    if (dress == nullptr ||
        (portrayed_ == *dress && portrayed_on_.width == screen.width && portrayed_on_.height == screen.height)) {
        return;
    }
    const float field_of_view =
        scene::portrait_field_of_view(static_cast<float>(screen.width), static_cast<float>(screen.height));
    const auto portrait_image = portrait_target_.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) { play.draw_portrait(commands, extent, field_of_view); },
        {0.0F, 0.0F, 0.0F, 1.0F});
    const auto shown = ui::PlayerFrame::shown_portrait(portrait_image, frame_art_);
    if (player_frame_->portrait.width > 0.0F) {
        renderer_.set_texture(player_frame_->portrait.number, shown);
    } else {
        player_frame_->portrait = texture(shown);
    }
    portrayed_ = *dress;
    portrayed_on_ = screen;
}

void Ui::draw(VkCommandBuffer commands, VkExtent2D extent, const Play& play) {
    sprites_.clear();
    if (status_bar_) {
        const auto& character = play.character();
        // Of what Steam asks for and what it shows, the bar goes by what it asks for: it is full when the player rises.
        status_bar_->add(sprites_,
                         {.name = character.name,
                          .hit_points = character.hit_points,
                          .max_hit_points = play.max_hit_points(),
                          .experience = character.experience,
                          .experience_of_level = play.growth().experience_of_level(character.level).asked,
                          .experience_of_next_level = play.growth().next_level(character).asked,
                          .poisoned = character.status_effects.poison > 0,
                          .body_type = data::player_body_type(character.race, character.is_female)},
                         static_cast<double>(SDL_GetTicksNS()) * 1e-9, static_cast<float>(extent.height));
    }
    if (player_frame_) {
        const auto& character = play.character();
        // Steam's part for the breath is on the frame.
        const bool with_breath = ui_skin_of(Role::Breath, skins_, steam_version_) == data::UiSkin::Steam;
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
                            .max_breath = with_breath ? play.max_breath() : 0},
                           static_cast<float>(extent.width), static_cast<float>(extent.height));
    }
    if (breath_meter_) {
        breath_meter_->add(sprites_, static_cast<float>(extent.width), static_cast<float>(extent.height));
    }
    if (play.lock() != nullptr && (lock_screen_ || steam_lock_screen_)) {
        SymbolsToFind to_find;
        const auto attempt = shown_attempt(play, to_find);
        const auto width = static_cast<float>(extent.width);
        const auto height = static_cast<float>(extent.height);
        if (lock_screen_) {
            lock_screen_->add(sprites_, attempt, width, height);
        } else {
            const auto under_the_mouse = steam_lock_screen_->pressed(attempt, mouse_x_, mouse_y_, width, height);
            steam_lock_screen_->add(sprites_, attempt, under_the_mouse, width, height);
        }
    }
    drawn_on_ = extent;
    renderer_.draw(commands, extent, sprites_);
}

void Ui::press_the_lock_screen(float x, float y, Play& play) {
    using Action = ui::LockScreen::Action;
    SymbolsToFind to_find;
    const auto attempt = shown_attempt(play, to_find);
    const auto width = static_cast<float>(drawn_on_.width);
    const auto height = static_cast<float>(drawn_on_.height);
    const auto press = lock_screen_ ? lock_screen_->pressed(attempt, x, y, width, height)
                                    : steam_lock_screen_->pressed(attempt, x, y, width, height);
    if (!press) {
        return;
    }
    switch (press->action) {
    case Action::Start: play.start_lock(); break;
    case Action::Bash: play.bash_lock(); break;
    case Action::Inventory: window_ = Role::Inventory; break;
    case Action::Leave:
    case Action::Close: play.leave_lock(); break;
    case Action::Pick: play.pick_symbol(press->index); break;
    case Action::Choose: {
        // A press on the lockpick that is chosen puts it back.
        const auto& carried = play.character().carried;
        const auto lockpick = std::ranges::find(carried, ui::SteamLockScreen::lockpick_items[press->index],
                                                &data::Character::Carried::item);
        const bool chosen = attempt.chosen_lockpick == press->index || lockpick == carried.end();
        play.choose_for_lock(chosen ? std::nullopt
                                    : std::optional(static_cast<std::size_t>(lockpick - carried.begin())));
        break;
    }
    }
}

bool Ui::handle(const SDL_Event& event, Play& play) {
    const bool had_mouse = is_open();
    const bool had_keys = takes_keys();
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && !ImGui::GetIO().WantTextInput) {
        const auto key = event.key.scancode;
        const auto asked_for = window_of(key);
        if (key == SDL_SCANCODE_F1 || (key == SDL_SCANCODE_ESCAPE && settings_open_)) {
            settings_open_ = !settings_open_;
            return true;
        }
        if (key == SDL_SCANCODE_ESCAPE && window_) {
            window_.reset();
        } else if (key == SDL_SCANCODE_ESCAPE && at_a_lock_) {
            play.leave_lock();
            return true;
        } else if (key == SDL_SCANCODE_ESCAPE && searches_ && !talks_) {
            play.end_search();
            return true;
        } else if (key == SDL_SCANCODE_ESCAPE) {
            play.end_talk();
        } else if (asked_for && window_ != Role::NewCharacter) {
            window_ = window_ == asked_for ? std::nullopt : asked_for;
            if (window_ == Role::Character) {
                play.open_character_page();
            }
            return true;
        }
    }
    // The place of the mouse is in the units of the window, which a display can have several pixels to.
    const auto density_of = [](SDL_WindowID id) {
        auto* window = SDL_GetWindowFromID(id);
        return window != nullptr ? std::max(SDL_GetWindowPixelDensity(window), 1.0F) : 1.0F;
    };
    if (event.type == SDL_EVENT_MOUSE_MOTION) {
        const float density = density_of(event.motion.windowID);
        mouse_x_ = event.motion.x * density;
        mouse_y_ = event.motion.y * density;
    }
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT &&
        (lock_screen_ || steam_lock_screen_) && play.lock() != nullptr && drawn_on_.height != 0 &&
        !ImGui::GetIO().WantCaptureMouse) {
        const float density = density_of(event.button.windowID);
        mouse_x_ = event.button.x * density;
        mouse_y_ = event.button.y * density;
        press_the_lock_screen(mouse_x_, mouse_y_, play);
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

void Ui::show(Play& play) {
    if (play.take_shown_quest() && !window_) {
        window_ = Role::Quests;
    }
    const auto* talk = play.talk();
    talks_ = talk != nullptr;
    if (plain(Role::OverheadTexts)) {
        show_overhead_texts(play);
    }
    if (plain(Role::Vitals) || plain(Role::Breath)) {
        show_vitals(play);
    }
    if (plain(Role::Notices)) {
        show_gains(play);
    }
    const auto* body = play.searched();
    searches_ = body != nullptr;
    if (body != nullptr && plain(Role::Loot)) {
        show_body(*body, play);
    }
    const auto* lock = play.lock();
    at_a_lock_ = lock != nullptr;
    if (lock != nullptr && plain(Role::Lock)) {
        show_lock(*lock, play);
    }
    if (talk == nullptr) {
        lines_shown_ = 0;
    } else if (plain(Role::Conversation)) {
        show_talk(*talk, play);
    }
    if (!window_ || !plain(*window_)) {
        return;
    }
    switch (*window_) {
    case Role::NewCharacter: show_character_creation(play); break;
    case Role::SavedGames: show_saves(); break;
    case Role::Quests: show_quests(play.character()); break;
    case Role::Inventory: show_items(play); break;
    case Role::Spells: show_spells(play); break;
    case Role::Character: show_character(play); break;
    default: break;
    }
}

std::optional<data::Settings> Ui::show_settings(const data::Settings& settings, SDL_Window* window) {
    if (!settings_open_) {
        return std::nullopt;
    }
    auto edited = settings;
    ImGui::SetNextWindowPos({ImGui::GetIO().DisplaySize.x - 16.0F, 16.0F}, ImGuiCond_Always, {1.0F, 0.0F});
    ImGui::Begin("Settings (settings.json)", &settings_open_, in_its_place | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PushItemWidth(160.0F);
    ImGui::SeparatorText("display");
    ImGui::Checkbox("fullscreen", &edited.display.fullscreen);
    choose_resolution(edited.display, window);
    ImGui::SeparatorText("fixes");
    ImGui::Checkbox("run_diagonally: run at 45 degrees with the body turned", &edited.fixes.run_diagonally);
    ImGui::Checkbox("tilt_under_water: lean to the pitch also while hovering and fighting",
                    &edited.fixes.tilt_under_water);
    ImGui::Checkbox("orbit_camera: turn round a player who stands still", &edited.fixes.orbit_camera);
    ImGui::Checkbox("stiff_camera: follow the mouse without easing", &edited.fixes.stiff_camera);
    ImGui::Checkbox("damage_stops_healing: no natural healing while drowning, burning or bleeding (Steam)",
                    &edited.fixes.damage_stops_healing);
    ImGui::SeparatorText("rules");
    const auto in_play = steam_version_ ? data::GameVersion::Steam : data::GameVersion::Collectors;
    constexpr std::array<const char*, data::rule_group_count> covered{
        "speeds, jumps and rolls", "random encounters", "picking and bashing locks and traps", "what the dead leave"};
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
            return ui_skin_of(role, asked, steam_version_) == wanted;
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
    ImGui::PopItemWidth();
    ImGui::End();
    return edited != settings ? std::optional(std::move(edited)) : std::nullopt;
}

void Ui::show_character_creation(Play& play) {
    const auto& display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos({display.x / 2.0F, display.y / 2.0F}, ImGuiCond_Always, {0.5F, 0.5F});
    ImGui::Begin("A new character", nullptr, in_its_place | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PushItemWidth(240.0F);
    ImGui::InputText("Name", name_.data(), name_.size());
    choose("Race", choice_.race, 0, races_offered, strings_, first_race);
    ImGui::BeginDisabled(!has_female(choice_.race));
    if (ImGui::RadioButton(name_of(strings_, first_sex).c_str(), !choice_.is_female)) {
        choice_.is_female = false;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton(name_of(strings_, first_sex + 1).c_str(), choice_.is_female)) {
        choice_.is_female = true;
    }
    ImGui::EndDisabled();
    choose("Class", choice_.first_class, 1, classes_offered, strings_, first_class);
    choose("Heraldry", choice_.heraldry, 0, heraldries_offered, strings_, first_heraldry);
    ImGui::PopItemWidth();
    ImGui::Spacing();
    if (ImGui::Button("Play")) {
        auto choice = choice_;
        choice.name = name_.front() != '\0' ? name_.data() : play.character().name;
        choice.is_female = choice.is_female && has_female(choice.race);
        play.play_as(choice);
        window_.reset();
    }
    ImGui::SameLine();
    if (ImGui::Button("Play as a human Fighter")) {
        window_.reset();
    }
    if (!saves_.empty()) {
        ImGui::SeparatorText("Or go on with");
        list_saves();
    }
    ImGui::End();
}

void Ui::show_saves() {
    const auto& display = ImGui::GetIO().DisplaySize;
    bool open = true;
    ImGui::SetNextWindowPos({display.x / 2.0F, display.y / 2.0F}, ImGuiCond_Always, {0.5F, 0.5F});
    ImGui::Begin("Saved games", &open, in_its_place | ImGuiWindowFlags_AlwaysAutoResize);
    if (saves_.empty()) {
        ImGui::TextDisabled("No character has a saved game yet.");
    }
    if (!open) {
        window_.reset();
    }
    list_saves();
    ImGui::End();
}

void Ui::list_saves() {
    for (const auto& save : saves_) {
        ImGui::PushID(&save);
        if (ImGui::Button(save.label.c_str())) {
            chosen_save_ = save.file;
            window_.reset();
        }
        ImGui::PopID();
    }
}

void Ui::show_lock(const Play::Lock& lock, Play& play) {
    const auto& at = lock.at;
    const auto& attempt = lock.attempt;
    const bool is_lock = at.effect == 0;
    const auto& display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos({display.x / 2.0F, display.y - 32.0F}, ImGuiCond_Always, {0.5F, 1.0F});
    ImGui::Begin(is_lock ? "A lock###lock" : "A trap###lock", nullptr,
                 in_its_place | ImGuiWindowFlags_AlwaysAutoResize);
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
    for (std::size_t i = 0; i < attempt.to_find().size(); ++i) {
        const auto& [symbol, found] = attempt.to_find()[i];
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
        window_ = Role::Inventory;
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
        play.bash_lock();
    } else if (leaves) {
        play.leave_lock();
    }
}

void Ui::show_talk(const Play::Talk& talk, Play& play) {
    const auto& display = ImGui::GetIO().DisplaySize;
    const auto& style = ImGui::GetStyle();
    ImGui::SetNextWindowPos({display.x / 2.0F, display.y - 16.0F}, ImGuiCond_Always, {0.5F, 1.0F});
    ImGui::SetNextWindowSize({std::min(display.x - 32.0F, 760.0F), display.y * 0.45F}, ImGuiCond_Always);
    const auto who = monsters_.find(talk.kind);
    ImGui::Begin(((who != monsters_.end() ? who->second : "A conversation") + "###talk").c_str(), nullptr, in_its_place);

    const auto rows_below = static_cast<float>(std::max<std::size_t>(talk.replies.size() + 1, 3));
    ImGui::BeginChild("said", {0.0F, -rows_below * ImGui::GetFrameHeightWithSpacing()}, ImGuiChildFlags_Borders);
    for (const auto& line : talk.said) {
        ImGui::TextWrapped("%s", line.c_str());
        ImGui::Spacing();
    }
    if (std::exchange(lines_shown_, talk.said.size()) != talk.said.size()) {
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
    } else if (talk.more_to_read) {
        if (ImGui::Button("Continue") || ImGui::IsKeyPressed(ImGuiKey_Space, false) ||
            ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
            play.read_on();
        }
    } else {
        const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        for (std::size_t i = 0; i < talk.topics.size(); ++i) {
            const auto& topic = talk.topics[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::PushStyleColor(ImGuiCol_Text, style.Colors[topic.asked ? ImGuiCol_TextDisabled : ImGuiCol_Text]);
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

void Ui::show_quests(const data::Character& character) {
    bool open = true;
    ImGui::SetNextWindowSize({520.0F, 360.0F}, ImGuiCond_Appearing);
    ImGui::Begin("Quests", &open, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse);
    bool any = false;
    for (std::uint32_t quest = 0; quest < character.quests.size(); ++quest) {
        const auto value = character.quests[quest];
        if (value == 0) {
            continue;
        }
        any = true;
        const auto title = first_quest_text + texts_of_a_quest * quest;
        if (value != quest_open) {
            ImGui::TextDisabled("%s (%d)", name_of(quests_, title).c_str(), value);
            continue;
        }
        ImGui::TextWrapped("%s", name_of(quests_, title).c_str());
        if (const auto task = quests_.find(title + task_of_a_quest); task != quests_.end()) {
            ImGui::Indent();
            ImGui::TextWrapped("%s", task->second.c_str());
            ImGui::Unindent();
        }
    }
    if (!any) {
        ImGui::TextDisabled("None yet.");
    }
    ImGui::End();
    if (!open) {
        window_.reset();
    }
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
    // Performed after the list is shown, because it can change the list.
    std::function<void()> asked_for;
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
                asked_for = std::move(action);
            }
        };
        ImGui::PushID(static_cast<int>(i));
        ImGui::Text("%d x %s%s", carried.amount, name_of(items_, static_cast<std::uint32_t>(carried.item)).c_str(),
                    &carried == in_hand ? " (in hand)" : carried.worn ? " (worn)" : "");
        if (carried.worn) {
            offer("Take off", [&play, i] { play.take_off(i); });
        }
        if (inventory.can_put_on(character, i)) {
            offer("Put on", [&play, i] { play.put_on(i, Hand::Main); });
        }
        if (inventory.can_put_on(character, i, Hand::Second)) {
            offer("Second hand", [&play, i] { play.put_on(i, Hand::Second); });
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
        // 1.5C `0043f9c0`: an item of any kind can be chosen.
        if (lock != nullptr) {
            if (lock->helper == carried.item) {
                offer("Put back", [&play] { play.choose_for_lock({}); });
            } else {
                offer(lock->at.effect == 0 ? "For the lock" : "For the trap", [this, &play, i] {
                    play.choose_for_lock(i);
                    window_.reset();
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
        window_.reset();
    }
    if (asked_for) {
        asked_for();
    }
}

void Ui::show_spells(Play& play) {
    const auto& character = play.character();
    // Performed after the list is shown, because it can change the list.
    std::function<void()> asked_for;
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
            asked_for = [&play, place = entry.place] { play.cast(place); };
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
            asked_for = [&play, &recipe] { play.mix(recipe); };
        }
        ImGui::PopID();
        ImGui::SameLine();
        ImGui::Text("%d x %s", max_count, name_of(items_, recipe.item).c_str());
    }
    ImGui::End();
    if (!open) {
        window_.reset();
    }
    if (asked_for) {
        asked_for();
    }
}

void Ui::show_character(Play& play) {
    const auto& character = play.character();
    const auto& growth = play.growth();
    // Performed after the page is shown, because it changes what the page lists.
    std::function<void()> asked_for;
    const auto offer = [&](int price, int points, std::function<void()> action) {
        ImGui::SameLine();
        ImGui::BeginDisabled(price > points);
        if (ImGui::SmallButton("+")) {
            asked_for = std::move(action);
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
              [&play, attribute] { play.raise(attribute); });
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
            offer(*price, character.points, [&play, skill] { play.raise_skill(skill); });
        }
        ImGui::PopID();
    }
    ImGui::EndDisabled();
    ImGui::End();
    if (!open) {
        window_.reset();
    }
    if (asked_for) {
        asked_for();
    }
}

// shortcut: shows everything on one page, while the game shows four of the ten at a time.
void Ui::show_body(const simulation::Actor& body, Play& play) {
    const auto& display = ImGui::GetIO().DisplaySize;
    bool open = true;
    ImGui::SetNextWindowPos({display.x / 2.0F, display.y / 2.0F}, ImGuiCond_Appearing, {0.5F, 0.0F});
    ImGui::Begin((name_of(monsters_, body.creature.kind) + "###body").c_str(), &open,
                 in_its_place | ImGuiWindowFlags_AlwaysAutoResize);
    std::optional<std::size_t> taken;
    for (std::size_t i = 0; i < body.holds.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::Button(name_of(items_, body.holds[i]).c_str())) {
            taken = i;
        }
        ImGui::PopID();
    }
    ImGui::TextDisabled("Use the body again to take all.");
    ImGui::End();
    if (taken) {
        play.take_from_the_body(*taken);
    }
    if (!open) {
        play.end_search();
    }
}

void Ui::show_gains(const Play& play) const {
    auto* behind = ImGui::GetBackgroundDrawList();
    float y = 2.0F * text_padding;
    for (const auto& [got, seconds_left] : play.gains()) {
        const auto text = got.gold ? std::to_string(got.amount) + " gold"
                                   : (got.amount > 1 ? std::to_string(got.amount) + " x " : "") +
                                         name_of(items_, got.item) + " picked up";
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
        text += ". Dead: F9 goes back to the saved game.";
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
