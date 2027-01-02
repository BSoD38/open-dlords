#include "ui.h"

#include "engine/formats/al_texture.h"
#include "engine/rules/combat.h"
#include "engine/rules/inventory.h"
#include "engine/ui/atlas.h"
#include "engine/ui/item_icons.h"
#include "engine/ui/marked_text.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace odl;

namespace {

using SymbolsToFind = std::array<ui::LockScreen::WantedSymbol, rules::LockAttempt::max_wanted_symbols>;

// The `data::PackSlot` of a slot of a bag of the Steam version.
HeldItem::Slot slot_of(std::size_t bag, std::size_t slot) {
    return static_cast<HeldItem::Slot>(bag * ui::SteamBags::slot_count + slot);
}

// The same of a slot of the equipment window.
HeldItem::Slot worn_slot(std::size_t slot) {
    return static_cast<HeldItem::Slot>(data::PackSlot::Helmet + slot);
}

constexpr std::uint32_t level_string = 5194;

std::string with_decimals(double value, int decimals) {
    std::array<char, 32> text{};
    std::snprintf(text.data(), text.size(), "%.*f", decimals, value);
    return text.data();
}

} // namespace

std::vector<std::string> texts_from(const std::map<std::uint32_t, std::string>& strings, std::uint32_t first) {
    std::vector<std::string> texts;
    for (auto text = strings.find(first); text != strings.end() && text->first == first && !text->second.empty();
         ++text, ++first) {
        texts.push_back(text->second);
    }
    return texts;
}

std::optional<Pointer> pointer_after(Pointer pointer, const SDL_Event& event, bool is_over_plain_window) {
    // An event has the place in the units of the window, which a display can have several pixels to.
    const auto move_to = [&pointer](SDL_WindowID id, float x, float y) {
        auto* window = SDL_GetWindowFromID(id);
        const float density = window != nullptr ? std::max(SDL_GetWindowPixelDensity(window), 1.0F) : 1.0F;
        pointer.x = x * density;
        pointer.y = y * density;
    };
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        move_to(event.motion.windowID, event.motion.x, event.motion.y);
        return pointer;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        const bool down = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        const bool left = event.button.button == SDL_BUTTON_LEFT;
        if ((!left && event.button.button != SDL_BUTTON_RIGHT) || (down && is_over_plain_window)) {
            return std::nullopt;
        }
        move_to(event.button.windowID, event.button.x, event.button.y);
        const auto button = left ? Pointer::Button::Left : Pointer::Button::Right;
        down ? pointer.press(button) : pointer.release(button);
        return pointer;
    }
    case SDL_EVENT_MOUSE_WHEEL:
        if (is_over_plain_window) {
            return std::nullopt;
        }
        move_to(event.wheel.windowID, event.wheel.mouse_x, event.wheel.mouse_y);
        pointer.wheel = event.wheel.integer_y;
        return pointer;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        pointer.held = false;
        return pointer;
    default:
        return std::nullopt;
    }
}

std::vector<ui::FrameLine> frame_lines(std::span<const rules::DescriptionLine> lines) {
    using Kind = rules::DescriptionLine::Kind;
    using Style = ui::FrameLine::Style;
    const auto style_of = [](Kind kind) {
        switch (kind) {
        case Kind::Name: return Style::Title;
        case Kind::NameOfQuality1: return Style::GreyTitle;
        case Kind::NameOfQuality3: return Style::GreenTitle;
        case Kind::NameOfQuality4: return Style::BlueTitle;
        case Kind::NameOfQuality5: return Style::PurpleTitle;
        case Kind::Plain: return Style::Plain;
        case Kind::Detail:
        case Kind::Sentence: return Style::Gold;
        case Kind::Hint: return Style::Green;
        case Kind::Warning: return Style::Red;
        }
        return Style::Plain;
    };
    std::vector<ui::FrameLine> shown;
    for (const auto& line : lines) {
        shown.push_back({line.text, style_of(line.kind), line.kind == Kind::Sentence});
    }
    return shown;
}

std::array<std::string, 2> steam_heading(const data::Character& character,
                                         const std::map<std::uint32_t, std::string>& strings) {
    constexpr std::uint32_t first_class_string = 1400;
    const auto& worded = ui::PlayerFrame::shown_name;
    const auto level = name_of(strings, level_string) + ' ' + std::to_string(character.level) + " - " +
                       name_of(strings, ui::CharacterPage::first_race_string + character.race) + ' ' +
                       name_of(strings, first_class_string + static_cast<std::uint32_t>(character.classes.front()));
    return {worded(character.name), worded(level)};
}

void Ui::load_pages(const Game& game) {
    const auto is_steam_skin = [this](Role role) {
        return skin_of(role) == data::UiSkin::Steam;
    };
    windows_.set_steam_parts(is_steam_skin(Role::Inventory), is_steam_skin(Role::Character));
    item_icons_.clear();
    load_message_box(game);
    load_lock_screen(game);
    load_moon_bridge_page(game);
    character_page_.reset();
    if (skin_of(Role::Character) == data::UiSkin::Collectors) {
        character_page_ = read_character_page(game);
    }
    load_steam_bags(game);
    load_steam_classes(game);
    load_pack(game);
    load_steam_equipment(game);
    load_steam_spellbook(game);
    load_item_icons(game);
    load_menu(game);
    load_main_menu(game);
    load_remark_box(game);
    load_item_frames(game);
    load_mouse_page(game);
    load_new_character(game);
    load_settings_page(game);
    load_talk(game);
    load_heraldries(game);
    load_text_page(game);
    load_steam_quests(game);
    load_loot_window(game);
}

void Ui::add_pages(const Play& play, float width, float height) {
    if (is_menu_open()) {
        add_menu(width, height);
        return;
    }
    // The pack that is open for a lock hides the screen of the lock.
    if (is_pack_open()) {
        add_pack(play, width, height);
        if (is_steam_text_panel_open()) {
            add_steam_text_panel(width, height);
        }
        return;
    }
    pack_ = {};
    add_quick_keys(play, width, height);
    if (is_lock_screen_open(play)) {
        add_lock_screen(play, width, height);
    }
    if (is_moon_bridge_page_open(play)) {
        add_moon_bridge_page(play, width, height);
    }
    if (is_conversation_open(play)) {
        add_talk(play, width, height);
    }
    if (is_character_page_open()) {
        character_page_->add(sprites_, shown_character(play.character()), *item_frame_, pointer_.x, pointer_.y, width,
                             height);
    }
    if (is_steam_classes_open()) {
        add_steam_classes(play, width, height);
    }
    if (is_steam_quest_log_open()) {
        add_steam_quest_log(width, height);
    }
    if (is_steam_spellbook_open()) {
        add_steam_spellbook(play, width, height);
    }
    if (!windows_.bags().empty()) {
        add_steam_bags(play, width, height);
    }
    if (is_loot_window_open(play)) {
        add_loot_window(play, width, height);
    }
    if (is_steam_classes_open()) {
        describe_steam_classes(play, width, height);
    }
    if (is_steam_spellbook_open()) {
        describe_steam_spellbook(play, width, height);
    }
    if (is_steam_equipment_open()) {
        add_steam_equipment(play, width, height);
    }
    describe_steam_bag(play, width, height);
    describe_action_bar(play, width, height);
    if (is_text_page_open()) {
        add_text_page(width, height);
    }
    if (windows_.collectors_page()) {
        add_collectors_page(width, height);
    }
    if (is_steam_text_panel_open()) {
        add_steam_text_panel(width, height);
    }
    if (is_choosing_heraldry()) {
        add_heraldries(width, height);
    }
    add_tooltip(play, width, height);
    add_held_item(play, width, height);
}

void Ui::use_pointer(const Pointer& pointer, Play& play) {
    if (drawn_extent_.height == 0) {
        return;
    }
    if (windows_.box() != nullptr) {
        if (pointer.pressed == Pointer::Button::Left) {
            press_message_box(pointer.x, pointer.y);
        }
        return;
    }
    if (is_menu_open()) {
        use_menu(pointer, play);
        return;
    }
    if (is_new_character_open()) {
        if (pointer.pressed == Pointer::Button::Left) {
            press_new_character(pointer.x, pointer.y, play);
        }
        return;
    }
    if (is_main_menu_open() && pointer.pressed == Pointer::Button::Left) {
        press_main_menu(pointer.x, pointer.y);
    }
    if (is_settings_page_open()) {
        use_settings_page(pointer);
        return;
    }
    if (is_in_menu()) {
        return;
    }
    if (is_text_page_open()) {
        use_text_page(pointer);
        return;
    }
    if (windows_.collectors_page()) {
        use_collectors_page(pointer);
        return;
    }
    if (press_steam_text_panel(pointer)) {
        return;
    }
    if (is_pack_open()) {
        use_pack(pointer, play);
        return;
    }
    if (is_choosing_heraldry() && press_heraldries(pointer, play)) {
        return;
    }
    if (is_loot_window_open(play) && press_loot_window(pointer, play)) {
        return;
    }
    const bool is_empty_handed = held_item_.is_empty();
    if (use_action_bar(pointer, play) || use_steam_slots(pointer, play)) {
        return;
    }
    if (is_conversation_open(play) && use_conversation(pointer, play)) {
        return;
    }
    if (is_steam_spellbook_open()) {
        press_steam_spellbook(pointer, is_empty_handed, play);
        return;
    }
    if (pointer.pressed != Pointer::Button::Left) {
        return;
    }
    if (is_character_page_open()) {
        press_character_page(pointer.x, pointer.y, play);
    } else if (is_steam_classes_open()) {
        press_steam_classes(pointer.x, pointer.y, play);
    } else if (is_steam_quest_log_open()) {
        press_steam_quest_log(pointer.x, pointer.y);
    } else if (is_lock_screen_open(play)) {
        press_lock_screen(pointer.x, pointer.y, play);
    } else if (is_moon_bridge_page_open(play)) {
        press_moon_bridge_page(pointer.x, pointer.y, play);
    }
}

void Ui::load_message_box(const Game& game) {
    message_box_.reset();
    steam_message_box_.reset();
    const auto skin = skin_of(Role::MessageBox);
    if (skin == data::UiSkin::Plain) {
        return;
    }
    using ui::MessageBox;
    using ui::Transparency;
    message_box_ = MessageBox{.box = art(game, MessageBox::box_file, Transparency::GreenKey),
                              .yes = art(game, MessageBox::yes_file, Transparency::GreenKey),
                              .no = art(game, MessageBox::no_file, Transparency::GreenKey),
                              .ok = art(game, MessageBox::ok_file, Transparency::GreenKey),
                              .text_font = bitmap_font(game, MessageBox::text_font_slot)};
    if (skin == data::UiSkin::Steam) {
        using ui::SteamMessageBox;
        steam_message_box_ =
            SteamMessageBox{.texture = art(game, SteamMessageBox::texture_file, Transparency::Alpha),
                            .text_font = atlas_font(game, SteamMessageBox::text_font_number, true),
                            .word_font = atlas_font(game, SteamMessageBox::word_font_number, true),
                            .lit_word_font = atlas_font(game, SteamMessageBox::lit_word_font_number, true),
                            .yes_word = name_of(steam_strings_, SteamMessageBox::yes_string),
                            .no_word = name_of(steam_strings_, SteamMessageBox::no_string),
                            .ok_word = name_of(steam_strings_, SteamMessageBox::ok_string)};
    }
}

void Ui::add_message_box(float width, float height) {
    const auto* message = windows_.box();
    if (message == nullptr) {
        return;
    }
    if (message->asks && steam_message_box_) {
        const auto lit = ui::SteamMessageBox::pressed(*message, pointer_.x, pointer_.y, width, height);
        steam_message_box_->add(sprites_, *message, lit, width, height);
    } else if (message_box_) {
        message_box_->add(sprites_, *message, width, height);
    }
}

void Ui::press_message_box(float x, float y) {
    const auto& message = *windows_.box();
    const auto width = static_cast<float>(drawn_extent_.width);
    const auto height = static_cast<float>(drawn_extent_.height);
    if (message.asks && steam_message_box_) {
        if (const auto answer = ui::SteamMessageBox::pressed(message, x, y, width, height)) {
            windows_.answer_message_box(*answer);
        }
    } else if (message_box_) {
        const auto answer = message_box_->pressed(message, x, y, width, height);
        if (answer && windows_.answer_message_box(*answer, ui::MessageBox::closing_seconds)) {
            sounds_.answered();
        }
    }
}

void Ui::load_lock_screen(const Game& game) {
    lock_screen_.reset();
    steam_lock_screen_.reset();
    if (skin_of(Role::Lock) == data::UiSkin::Collectors) {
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
    if (skin_of(Role::Lock) == data::UiSkin::Steam) {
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
            screen.words[word] = name_of(steam_strings_, SteamLockScreen::word_strings[word]);
        }
        for (std::size_t effect = 0; effect < ui::LockScreen::effect_count; ++effect) {
            screen.effects[effect] =
                name_of(strings_, ui::LockScreen::first_effect_string + static_cast<std::uint32_t>(effect));
        }
        steam_lock_screen_ = std::move(screen);
    }
}

void Ui::add_lock_screen(const Play& play, float width, float height) {
    SymbolsToFind wanted_symbols;
    const auto attempt = shown_attempt(play, wanted_symbols);
    if (lock_screen_) {
        lock_screen_->add(sprites_, attempt, width, height);
    } else {
        const auto hovered_spot = steam_lock_screen_->pressed(attempt, pointer_.x, pointer_.y, width, height);
        steam_lock_screen_->add(sprites_, attempt, hovered_spot, width, height);
    }
}

void Ui::press_lock_screen(float x, float y, Play& play) {
    using Action = ui::LockScreen::Action;
    SymbolsToFind wanted_symbols;
    const auto attempt = shown_attempt(play, wanted_symbols);
    const auto width = static_cast<float>(drawn_extent_.width);
    const auto height = static_cast<float>(drawn_extent_.height);
    const auto press = lock_screen_ ? lock_screen_->pressed(attempt, x, y, width, height)
                                    : steam_lock_screen_->pressed(attempt, x, y, width, height);
    if (!press) {
        return;
    }
    switch (press->action) {
    case Action::Start: play.start_lock(); break;
    case Action::Bash:
        sounds_.bash(play.lock()->attempt, random_);
        play.bash_lock();
        break;
    case Action::Inventory: windows_.open(Role::Inventory, OpenWindows::keys_tab); break;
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

ui::CharacterPage Ui::read_character_page(const Game& game) {
    using data::CharacterRules;
    using data::IconTable;
    using ui::CharacterPage;
    using ui::Transparency;
    CharacterPage page;
    page.left = art(game, CharacterPage::left_file, Transparency::GreenKey);
    page.right = art(game, CharacterPage::right_file, Transparency::GreenKey);
    page.plus = art(game, CharacterPage::plus_file, Transparency::Opaque);
    page.lit_cross = art(game, CharacterPage::lit_cross_file, Transparency::GreenKey);
    for (std::size_t frame = 0; frame < page.attribute_glow.size(); ++frame) {
        page.attribute_glow[frame] = art(game, CharacterPage::attribute_glow_file(frame), Transparency::GreenKey);
    }
    for (std::size_t frame = 0; frame < page.skill_glow.size(); ++frame) {
        page.skill_glow[frame] = art(game, CharacterPage::skill_glow_file(frame), Transparency::GreenKey);
    }
    const auto sparks = formats::AlTexture::parse(game.install.read(CharacterPage::sparks_file));
    for (std::size_t frame = 0; frame < page.sparks.size(); ++frame) {
        auto image = sparks.frame_as_image(frame);
        ui::premultiply_to_add(image);
        page.sparks[frame] = texture(image);
    }

    const auto& icons = game.tables.icons;
    std::vector<formats::Image> images;
    const auto read_icons = [&](std::string_view folder, std::span<const std::string> names, bool grey) {
        for (const auto& name : names) {
            images.push_back(ui::read_art(game.install.read(IconTable::bitmap_of(folder, name, grey)),
                                          Transparency::GreenKey));
        }
    };
    // The last icon of the classes and of the skills is the empty golden frame.
    const std::span classes(icons.class_icons.data(), icons.class_icons.size() - 1);
    const std::span skills(icons.skill_icons.data(), icons.skill_icons.size() - 1);
    read_icons(IconTable::class_icon_folder, classes, false);
    read_icons(IconTable::class_icon_folder, classes, true);
    read_icons(IconTable::skill_icon_folder, skills, false);
    read_icons(IconTable::skill_icon_folder, skills, true);
    read_icons(IconTable::heraldry_icon_folder, icons.heraldry_icons, false);
    read_icons(IconTable::skill_icon_folder, std::span(&icons.skill_icons.back(), 1), false);
    const auto atlas = ui::pack(images);
    const auto number = texture(atlas.image).number;
    auto place = atlas.places.begin();
    const auto next_icons = [&](std::size_t count) {
        std::vector<ui::Region> regions;
        for (; regions.size() < count; ++place) {
            regions.push_back({number, *place});
        }
        return regions;
    };
    const auto in_both_colours = [&](std::size_t count) {
        const auto coloured = next_icons(count);
        const auto grey = next_icons(count);
        std::vector<CharacterPage::Icon> both;
        for (std::size_t i = 0; i < count; ++i) {
            both.push_back({coloured[i], grey[i]});
        }
        return both;
    };
    page.class_icons = in_both_colours(classes.size());
    page.skill_icons = in_both_colours(skills.size());
    page.heraldry_icons = next_icons(icons.heraldry_icons.size());
    page.gold_frame = next_icons(1).front();

    page.label_font = bitmap_font(game, CharacterPage::label_font_slot);
    page.value_font = bitmap_font(game, CharacterPage::value_font_slot);
    for (std::size_t word = 0; word < CharacterPage::word_count; ++word) {
        page.words[word] = name_of(strings_, CharacterPage::word_strings[word]);
    }
    const auto read_names = [this](std::span<std::string> names, std::uint32_t first) {
        for (auto& name : names) {
            name = name_of(strings_, first++);
        }
    };
    read_names(page.races, CharacterPage::first_race_string);
    read_names(page.sexes, CharacterPage::first_sex_string);
    read_names(page.attributes, CharacterPage::first_attribute_string);
    read_names(page.numbers, CharacterPage::first_number_string);
    read_names(page.groups, CharacterPage::first_group_string);
    read_names(page.resistances, CharacterPage::first_resistance_string);

    for (std::uint32_t attribute = 0; attribute < CharacterPage::attribute_count; ++attribute) {
        page.about_attributes.push_back(
            texts_from(strings_with_places_, CharacterPage::first_attribute_description + 4 * attribute));
    }
    const auto described = [&](std::int32_t first, std::int16_t description) {
        return description >= 0 ? texts_from(strings_with_places_, static_cast<std::uint32_t>(first + description))
                                : std::vector<std::string>{};
    };
    for (const auto& each : character_rules_->classes) {
        page.about_classes.push_back(described(CharacterRules::class_descriptions, each.description));
    }
    for (const auto& skill : character_rules_->skills) {
        page.about_skills.push_back(described(CharacterRules::skill_descriptions, skill.description));
    }
    for (std::uint32_t heraldry = 0; heraldry < icons.heraldry_icons.size(); ++heraldry) {
        page.about_heraldries.push_back(about_heraldry(heraldry));
    }
    return page;
}

std::array<ui::CharacterPage::Pair, ui::CharacterPage::resistance_count>
Ui::resistances_of(const data::Character& character) const {
    const rules::CombatRules combat(steam_version_);
    const auto& race = character_rules_->races.at(character.race);
    auto undressed = character;
    std::ranges::for_each(undressed.carried, [](auto& carried) { carried.worn = false; });
    const auto bare = combat.resistances(undressed, *item_table_, race);
    const auto geared = combat.resistances(character, *item_table_, race);
    std::array<ui::CharacterPage::Pair, ui::CharacterPage::resistance_count> pairs;
    for (std::size_t i = 0; i < pairs.size(); ++i) {
        pairs[i] = {bare[i], geared[i]};
    }
    return pairs;
}

ui::CharacterPage::State Ui::shown_character(const data::Character& character) const {
    using data::SkillGroup;
    using ui::CharacterPage;
    // From the top of the page.
    constexpr std::array groups{SkillGroup::Weapons, SkillGroup::Defence, SkillGroup::General,
                                SkillGroup::Magic,   SkillGroup::Thief,   SkillGroup::Special};
    static_assert(groups.size() == CharacterPage::group_count);
    const rules::Growth growth(steam_version_, *character_rules_);
    const rules::CombatRules combat(steam_version_);
    const bool alive = character.hit_points > 0;

    CharacterPage::State shown{.race = character.race,
                               .is_female = character.is_female,
                               .heraldries = character.heraldries,
                               .level = character.level,
                               .experience = character.experience,
                               .points = character.points,
                               .experience_to_next_level =
                                   std::max(growth.next_level(character).shown - character.experience, 0),
                               .classes = character.classes,
                               .skills = {}};
    for (std::size_t i = 0; i < shown.attributes.size(); ++i) {
        const auto attribute = static_cast<data::Attribute>(i);
        const int price = growth.price(character, attribute);
        shown.attributes[i] = {rules::attribute_in_use(character, attribute), character.attributes[i], price,
                               alive && price <= character.points};
    }
    const auto bare = combat.sheet(character, *item_table_, false);
    const auto geared = combat.sheet(character, *item_table_, true);
    shown.numbers = {{{character.hit_points, combat.max_hit_points(character)},
                      {bare.strike, geared.strike},
                      {bare.damage_percent, geared.damage_percent},
                      {bare.speed_percent, geared.speed_percent},
                      {bare.parry, geared.parry},
                      {bare.influence, geared.influence}}};
    shown.resistances = resistances_of(character);

    for (std::size_t place = 0; place < character_rules_->skill_order.size(); ++place) {
        const auto number = character_rules_->skill_order[place];
        const auto& skill = character_rules_->skills[number];
        const int level = rules::skill_of(character, number);
        const auto group = std::ranges::find(groups, skill.group);
        if (group == groups.end() || (level < 1 && !growth.may_have(character, number))) {
            continue;
        }
        const auto price = growth.price_of_skill(character, number);
        const bool can_raise = alive && price && *price <= character.points;
        const bool favoured = std::ranges::any_of(character.classes, [&](std::int8_t class_number) {
            if (class_number <= 0) {
                return false;
            }
            const auto& skills = character_rules_->classes.at(static_cast<std::size_t>(class_number)).favoured_skills;
            return std::ranges::count(skills, number, &data::CharacterClass::FavouredSkill::skill) != 0;
        });
        shown.skills.push_back({.number = number,
                                .place = place,
                                .group = static_cast<std::size_t>(group - groups.begin()),
                                .level = level,
                                .price = can_raise || level > 0 ? growth.points_for_next_level(character, number) : 0,
                                .can_raise = can_raise,
                                .favoured = favoured});
    }
    return shown;
}

void Ui::press_character_page(float x, float y, Play& play) {
    using Kind = ui::CharacterPage::Spot::Kind;
    const auto shown = shown_character(play.character());
    const auto width = static_cast<float>(drawn_extent_.width);
    const auto height = static_cast<float>(drawn_extent_.height);
    const auto press = character_page_->pressed(shown, x, y, width, height);
    if (!press) {
        return;
    }
    if (press->kind == Kind::Cross) {
        windows_.close();
        return;
    }
    if (press->kind == Kind::Attribute) {
        sounds_.raised(play.raise(static_cast<data::Attribute>(press->number)));
    } else {
        sounds_.raised(play.raise_skill(press->number));
    }
    character_page_->throw_sparks(*press, shown, width, height);
}

void Ui::load_steam_classes(const Game& game) {
    using ui::SteamClasses;
    steam_classes_.reset();
    if (skin_of(Role::Character) != data::UiSkin::Steam) {
        return;
    }
    SteamClasses window;
    auto image = ui::read_art(game.install.read(SteamClasses::texture_file), ui::Transparency::Alpha);
    window.texture = texture(image);
    for (std::size_t number = 1; number < character_rules_->classes.size(); ++number) {
        ui::make_grey(image, ui::PlayerFrame::class_icon(number));
    }
    window.grey = texture(image);
    window.heraldry_icons = art(game, SteamClasses::heraldry_file, ui::Transparency::Alpha);
    window.name_font = atlas_font(game, SteamClasses::name_font_number, true);
    window.label_font = atlas_font(game, SteamClasses::label_font_number, false);
    window.title_font = atlas_font(game, SteamClasses::title_font_number, false);
    window.points_font = atlas_font(game, SteamClasses::points_font_number, false);
    window.level_font = atlas_font(game, SteamClasses::level_font_number, false);

    for (std::size_t word = 0; word < window.words.size(); ++word) {
        window.words[word] = name_of(strings_with_places_, SteamClasses::word_strings[word]);
    }
    const auto read_names = [this](std::span<std::string> names, std::uint32_t first) {
        for (auto& name : names) {
            name = name_of(strings_, first++);
        }
    };
    window.classes.resize(character_rules_->classes.size());
    window.skills.resize(character_rules_->skills.size());
    window.heraldries.resize(data::Character::heraldry_count);
    read_names(window.groups, SteamClasses::first_group_string);
    read_names(window.classes, SteamClasses::first_class_string);
    read_names(window.skills, SteamClasses::first_skill_string);
    read_names(window.heraldries, SteamClasses::first_heraldry_string);
    // Those of `count` strings from `first` on that are not empty.
    const auto lines_from = [this](std::uint32_t first, std::uint32_t count) {
        std::vector<std::string> lines;
        for (std::uint32_t number = first; number < first + count; ++number) {
            const auto line = strings_with_places_.find(number);
            if (line != strings_with_places_.end() && !line->second.empty()) {
                lines.push_back(line->second);
            }
        }
        return lines;
    };
    for (std::uint32_t skill = 0; skill < window.skills.size(); ++skill) {
        window.about_skills.push_back(lines_from(SteamClasses::first_skill_description + 5 * skill, 4));
    }
    for (std::uint32_t heraldry = 0; heraldry < window.heraldries.size(); ++heraldry) {
        window.about_heraldries.push_back(lines_from(SteamClasses::first_heraldry_description + 3 * heraldry, 3));
    }
    steam_classes_ = std::move(window);
}

// Steam `004fdf70`.
ui::SteamClasses::State Ui::shown_classes(const Play& play) const {
    using data::SkillGroup;
    using ui::SteamClasses;
    // From the top of the window, and then those that stand under a class.
    constexpr std::array groups{SkillGroup::Weapons, SkillGroup::Defence, SkillGroup::Magic,
                                SkillGroup::Thief,   SkillGroup::General, SkillGroup::Special};
    static_assert(groups.size() == SteamClasses::group_count + 1);
    const auto& character = play.character();
    const auto& growth = play.growth();
    SteamClasses::State shown{.heading = steam_heading(character, strings_),
                              .classes = character.classes,
                              .points = character.points,
                              .skills = {},
                              .heraldries = character.heraldries};
    for (const auto number : character_rules_->skill_order) {
        const int level = rules::skill_of(character, number);
        const auto group = std::ranges::find(groups, character_rules_->skills[number].group);
        if (group == groups.end() || (level < 1 && !growth.may_have(character, number))) {
            continue;
        }
        const auto giver = std::ranges::find_if(character.classes, [&](std::int8_t class_number) {
            return class_number > 0 &&
                   std::ranges::count(character_rules_->classes.at(static_cast<std::size_t>(class_number)).skills,
                                      number) != 0;
        });
        const auto experience = character.skill_experience.find(number);
        shown.skills.push_back(
            {.number = number,
             .group = static_cast<std::size_t>(group - groups.begin()),
             .class_place = giver != character.classes.end()
                                ? static_cast<std::size_t>(giver - character.classes.begin())
                                : 0,
             .level = level,
             .experience = experience != character.skill_experience.end() ? experience->second : 0,
             .experience_for_next_level = growth.skill_experience_for_next_level(character, number)});
    }
    return shown;
}

void Ui::add_steam_classes(const Play& play, float width, float height) {
    const auto shown = shown_classes(play);
    const auto lit = ui::SteamClasses::pressed(shown, pointer_.x, pointer_.y, width, height);
    steam_classes_->add(sprites_, shown, lit, width, height);
}

void Ui::describe_steam_classes(const Play& play, float width, float height) {
    const auto shown = shown_classes(play);
    const auto under = ui::SteamClasses::pressed(shown, pointer_.x, pointer_.y, width, height);
    // Steam `00501a00`.
    const bool is_silent = under && under->kind == ui::SteamClasses::Spot::Kind::Heraldry && is_choosing_heraldry();
    if (under && !is_silent) {
        steam_classes_->describe(sprites_, shown, *under, *steam_item_frame_, width, height);
    }
}

// Steam `00453d80`.
void Ui::press_steam_classes(float x, float y, Play& play) {
    using Kind = ui::SteamClasses::Spot::Kind;
    constexpr std::uint32_t highest_rank_string = 5278;
    const auto press = ui::SteamClasses::pressed(shown_classes(play), x, y, static_cast<float>(drawn_extent_.width),
                                                 static_cast<float>(drawn_extent_.height));
    if (press && press->kind == Kind::Cross) {
        windows_.close();
    } else if (press && press->kind == Kind::Skill) {
        const auto& character = play.character();
        if (character.points > 0 &&
            rules::skill_of(character, static_cast<int>(press->number)) >= character.level) {
            tell(ui::SteamNotices::Kind::Failure, name_of(strings_, highest_rank_string));
        } else {
            sounds_.raised(play.raise_skill(press->number));
        }
    }
}

void Ui::load_item_icons(const Game& game) {
    using data::IconTable;
    if (steam_version_) {
        using ui::SteamItemIcons;
        std::array<formats::Image, SteamItemIcons::page_count> images;
        std::array<std::uint32_t, SteamItemIcons::page_count> pages{};
        for (std::size_t page = 0; page < pages.size(); ++page) {
            images[page] = ui::read_art(game.install.read(SteamItemIcons::page_file(page)), ui::Transparency::GreenKey);
            pages[page] = texture(images[page]).number;
        }
        // The grey pages have the numbers after those of the pages, which `grey_item_icon` relies on.
        const bool has_grey_icons = steam_bags_ || steam_equipment_ || steam_spellbook_;
        for (std::size_t page = 0; has_grey_icons && page < pages.size(); ++page) {
            texture(SteamItemIcons::greyed(std::move(images[page])));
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
    item_icons_ = in_one_texture(icons);
}

std::vector<ui::Region> Ui::in_one_texture(std::span<const formats::Image> images) {
    std::vector<ui::Region> places;
    if (images.empty()) {
        return places;
    }
    const auto atlas = ui::pack(images);
    const auto number = texture(atlas.image).number;
    for (const auto& place : atlas.places) {
        places.push_back({number, place});
    }
    return places;
}

// Steam shows icon 0 for a number that it does not have.
std::optional<ui::Region> Ui::icon(std::size_t number) const {
    const std::size_t unknown = steam_version_ ? 0 : data::IconTable::unknown_item_icon;
    const std::size_t shown = number < item_icons_.size() ? number : unknown;
    return shown < item_icons_.size() ? std::optional(item_icons_[shown]) : std::nullopt;
}

// 1.5C `0043f3f6`, Steam `0044dc56`. Steam's atlases have no icon of an item that is worn.
std::optional<ui::Region> Ui::item_icon(std::int32_t item, bool worn) const {
    if (item <= 0 || static_cast<std::size_t>(item) > item_table_->count()) {
        return std::nullopt;
    }
    const auto& record = item_table_->item(static_cast<std::size_t>(item));
    return icon(worn && !steam_version_ && record.worn_icon != 0 ? record.worn_icon : record.icon);
}

std::optional<ui::Region> Ui::grey_item_icon(std::int32_t item) const {
    auto grey = item_icon(item);
    if (grey) {
        grey->texture += ui::SteamItemIcons::page_count;
    }
    return grey;
}

void Ui::load_item_frames(const Game& game) {
    item_frame_.reset();
    steam_item_frame_.reset();
    constexpr std::array roles{Role::Inventory, Role::Character, Role::OverheadTexts, Role::Quests, Role::Conversation};
    if (!steam_version_ ||
        std::ranges::any_of(roles, [this](Role role) { return skin_of(role) == data::UiSkin::Collectors; })) {
        using ui::ItemFrame;
        ItemFrame frame;
        for (std::size_t piece = 0; piece < ItemFrame::piece_count; ++piece) {
            frame.pieces[piece] = art(game, ItemFrame::files[piece], ui::Transparency::GreenKey);
        }
        frame.white = texture({1, 1, false, std::vector(4, std::byte{255})});
        frame.text_font = bitmap_font(game, ItemFrame::text_font_slot);
        frame.cost_font = bitmap_font(game, ItemFrame::cost_font_slot);
        frame.cost_word = name_of(strings_, ItemFrame::cost_string);
        item_frame_ = std::move(frame);
    }
    if (steam_version_ || skin_of(Role::OverheadTexts) == data::UiSkin::Steam ||
        skin_of(Role::Conversation) == data::UiSkin::Steam) {
        using ui::SteamItemFrame;
        SteamItemFrame frame;
        frame.texture = art(game, SteamItemFrame::texture_file, ui::Transparency::Alpha);
        frame.white = texture({1, 1, false, std::vector(4, std::byte{255})});
        for (std::size_t style = 0; style < frame.fonts.size(); ++style) {
            frame.fonts[style] = atlas_font(game, SteamItemFrame::font_numbers[style], false);
        }
        steam_item_frame_ = std::move(frame);
    }
}

void Ui::add_description(const data::Character& character, const data::Character::Carried& carried, float x, float y,
                         float width, float height) {
    const auto lines = descriptions_.lines(character, carried);
    if (steam_version_ && steam_item_frame_) {
        steam_item_frame_->add(sprites_, frame_lines(lines), x, y, width, height);
    } else if (item_frame_) {
        item_frame_->add(sprites_, frame_lines(lines), x, y, width, height);
    }
}

bool Ui::add_spell_description(const data::Character& character, const data::Character::Carried& carried,
                               rules::SpellDescriptions::On on, float width, float height) {
    constexpr float sentence_width = 300.0F;
    const auto lines = spell_descriptions_.lines(character, carried, on);
    if (lines.empty() || !steam_item_frame_) {
        return false;
    }
    auto shown = frame_lines(lines);
    if (const auto sentence = shown.back(); sentence.is_verbatim) {
        shown.pop_back();
        // It is not the font that the sentence is drawn in.
        const auto& wrapping_font = steam_item_frame_->fonts[ui::FrameLine::Plain];
        for (const auto part : ui::wrapped(wrapping_font, sentence.text, sentence_width)) {
            shown.push_back({part, sentence.style, true});
        }
    }
    steam_item_frame_->add(sprites_, shown, -1260.0F, -899.0F, width, height);
    return true;
}

void Ui::load_steam_bags(const Game& game) {
    steam_bags_.reset();
    if (skin_of(Role::Inventory) != data::UiSkin::Steam) {
        return;
    }
    using ui::SteamBags;
    SteamBags bags;
    bags.texture = art(game, SteamBags::texture_file, ui::Transparency::Alpha);
    bags.highlight = art(game, SteamBags::highlight_file, ui::Transparency::Alpha);
    bags.mending = art(game, SteamBags::mending_file, ui::Transparency::Alpha);
    bags.title_font = atlas_font(game, SteamBags::title_font_number, false);
    bags.gold_font = atlas_font(game, SteamBags::gold_font_number, false);
    bags.count_font = atlas_font(game, SteamBags::count_font_number, false);
    for (std::size_t bag = 0; bag < bags.titles.size(); ++bag) {
        bags.titles[bag] = name_of(strings_, SteamBags::first_title_string + static_cast<std::uint32_t>(bag));
    }
    bags.gold_word = name_of(strings_, SteamBags::gold_string);
    steam_bags_ = std::move(bags);
}

void Ui::add_steam_bags(const Play& play, float width, float height) {
    using ui::SteamBags;
    const auto& character = play.character();
    const auto opened = windows_.bags();
    std::vector<SteamBags::Bag> bags;
    for (const std::size_t number : opened) {
        auto& bag = bags.emplace_back(SteamBags::Bag{.number = number});
        for (std::size_t i = 0; i < bag.slots.size(); ++i) {
            const auto slot = slot_of(number, i);
            const auto place = character.place_in(slot);
            const auto icon = place ? item_icon(character.carried[*place].item) : std::nullopt;
            if (!icon) {
                continue;
            }
            const auto& carried = character.carried[*place];
            const auto category = item_table_->item(static_cast<std::size_t>(carried.item)).category;
            const bool is_counted = category == data::ItemRecord::Potion || category == data::ItemRecord::Scroll;
            bag.slots[i] = {.icon = held_item_.item() == slot ? grey_item_icon(carried.item) : icon,
                            .count = is_counted ? std::optional(carried.amount) : std::nullopt};
        }
    }
    const auto lit = pressed_bag(play, pointer_.x, pointer_.y, width, height);
    steam_bags_->add(sprites_, bags, character.gold, lit, width, height);
}

void Ui::describe_steam_bag(const Play& play, float width, float height) {
    using ui::SteamBags;
    const auto& character = play.character();
    const auto opened = windows_.bags();
    const auto lit = pressed_bag(play, pointer_.x, pointer_.y, width, height);
    if (!lit || lit->on != SteamBags::Press::On::Slot) {
        return;
    }
    if (const auto place = character.place_in(slot_of(lit->bag, lit->slot))) {
        const auto bag_index = static_cast<std::size_t>(std::ranges::find(opened, lit->bag) - opened.begin());
        const auto slot = SteamBags::slot_place(bag_index, lit->slot);
        add_description(character, character.carried[*place], 10.0F - slot.x, -slot.y, width, height);
    }
}

void Ui::load_steam_equipment(const Game& game) {
    using ui::SteamEquipment;
    steam_equipment_.reset();
    if (skin_of(Role::Character) != data::UiSkin::Steam) {
        return;
    }
    SteamEquipment window;
    window.texture = art(game, SteamEquipment::texture_file, ui::Transparency::Alpha);
    window.highlight = art(game, ui::SteamBags::highlight_file, ui::Transparency::Alpha);
    window.name_font = atlas_font(game, SteamEquipment::name_font_number, true);
    window.level_font = atlas_font(game, SteamEquipment::level_font_number, false);
    window.label_font = atlas_font(game, SteamEquipment::label_font_number, false);
    window.value_font = atlas_font(game, SteamEquipment::value_font_number, false);
    window.attribute_font = atlas_font(game, SteamEquipment::attribute_font_number, false);
    for (std::size_t word = 0; word < window.words.size(); ++word) {
        window.words[word] = name_of(strings_, SteamEquipment::word_strings[word]);
    }
    for (std::uint32_t i = 0; i < SteamEquipment::attribute_count; ++i) {
        window.attributes[i] = name_of(strings_, SteamEquipment::first_attribute_string + i);
        window.about_attributes[i] =
            texts_from(strings_with_places_, SteamEquipment::first_attribute_description + 5 * i);
    }
    for (std::uint32_t i = 0; i < SteamEquipment::number_count; ++i) {
        window.numbers[i] = name_of(strings_, SteamEquipment::first_number_string + i);
        window.about_numbers[i] = texts_from(strings_with_places_, SteamEquipment::first_number_description + 4 * i);
    }
    steam_equipment_ = std::move(window);
}

ui::SteamEquipment::State Ui::shown_equipment(const Play& play) const {
    const auto& character = play.character();
    const auto& points = play.bonus_points();
    const rules::CombatRules combat(steam_version_);
    ui::SteamEquipment::State shown{.heading = steam_heading(character, strings_),
                                    .points = points && points->offered() ? std::optional(points->left(character))
                                                                          : std::nullopt,
                                    .hit_points = character.hit_points,
                                    .max_hit_points = play.max_hit_points(),
                                    .mana = character.mana,
                                    .max_mana = play.max_mana(),
                                    .armour = combat.player_fighter(character, *item_table_).armour,
                                    .experience = character.experience};
    for (std::size_t i = 0; i < shown.attributes.size(); ++i) {
        const auto attribute = static_cast<data::Attribute>(i);
        const int put_in = points ? points->put_in(attribute) : 0;
        shown.attributes[i] = {rules::attribute_in_use(character, attribute) + put_in, put_in};
    }
    const auto numbers = combat.fight_numbers(character, *item_table_);
    const auto range = [](const rules::CombatRules::FightNumbers::Damage& damage) {
        return std::to_string(damage.least) + '-' + std::to_string(damage.most);
    };
    shown.numbers = {'(' + name_of(strings_, level_string) + ' ' + std::to_string(character.level) + ")  " +
                         std::to_string(numbers.strike) + '%',
                     range(numbers.damage) + (numbers.second_damage ? '/' + range(*numbers.second_damage) : ""),
                     with_decimals(numbers.critical, 2) + '%',
                     (numbers.speed < 0 ? "" : "+") + std::to_string(numbers.speed),
                     with_decimals(numbers.parry, 2) + '/' + with_decimals(numbers.dodge, 2),
                     with_decimals(numbers.protection, 1) + '%'};
    for (std::size_t i = 0; i < shown.icons.size(); ++i) {
        const auto slot = worn_slot(i);
        if (const auto place = character.place_in(slot)) {
            const auto item = character.carried[*place].item;
            shown.icons[i] = held_item_.item() == slot ? grey_item_icon(item) : item_icon(item);
        }
    }
    return shown;
}

void Ui::add_steam_equipment(const Play& play, float width, float height) {
    using ui::SteamEquipment;
    const auto shown = shown_equipment(play);
    const auto lit = SteamEquipment::pressed(shown, pointer_.x, pointer_.y, width, height);
    steam_equipment_->add(sprites_, shown, lit, width, height);
    if (!lit) {
        return;
    }
    steam_equipment_->describe(sprites_, *lit, *steam_item_frame_, width, height);
    const auto& character = play.character();
    const auto place = lit->kind == SteamEquipment::Spot::Kind::Slot ? character.place_in(worn_slot(lit->number))
                                                                     : std::nullopt;
    if (place) {
        const auto slot = SteamEquipment::slot_place(lit->number);
        add_description(character, character.carried[*place], slot.x + 62.0F, -slot.y, width, height);
    }
}

void Ui::press_steam_equipment(const ui::SteamEquipment::Spot& spot, Play& play) {
    using Kind = ui::SteamEquipment::Spot::Kind;
    const auto attribute = static_cast<data::Attribute>(spot.number);
    switch (spot.kind) {
    case Kind::Cross: windows_.close(); break;
    case Kind::ArrowUp: play.put_in_bonus_point(attribute); break;
    case Kind::ArrowDown: play.take_back_bonus_point(attribute); break;
    default: break;
    }
}

std::optional<ui::Region> Ui::held_icon(const Play& play) const {
    if (held_item_.kit() && steam_bags_) {
        return ui::Region{steam_bags_->mending.number, ui::SteamBags::mending_source};
    }
    const auto held = held_item_.item();
    const auto place = held ? play.character().place_in(*held) : std::nullopt;
    return item_icon(place ? play.character().carried[*place].item : held_item_.quick_item());
}

void Ui::add_held_item(const Play& play, float width, float height) {
    if (const auto shown = held_icon(play)) {
        ui::add_held_icon(sprites_, *shown, pointer_.x, pointer_.y, width, height);
    }
}

bool Ui::use_steam_slots(const Pointer& pointer, Play& play) {
    using On = ui::SteamBags::Press::On;
    using Kind = ui::SteamEquipment::Spot::Kind;
    const auto width = static_cast<float>(drawn_extent_.width);
    const auto height = static_cast<float>(drawn_extent_.height);
    const auto bag_spot = pressed_bag(play, pointer.x, pointer.y, width, height);
    const auto window_spot =
        is_steam_equipment_open()
            ? ui::SteamEquipment::pressed(shown_equipment(play), pointer.x, pointer.y, width, height)
            : std::nullopt;
    if (bag_spot && bag_spot->on == On::Cross && pointer.pressed == Pointer::Button::Left) {
        windows_.toggle_bag(bag_spot->bag);
        return true;
    }
    std::optional<HeldItem::Slot> over;
    if (bag_spot && bag_spot->on == On::Slot) {
        over = slot_of(bag_spot->bag, bag_spot->slot);
    } else if (window_spot && window_spot->kind == Kind::Slot) {
        over = worn_slot(window_spot->number);
    } else if (window_spot && pointer.pressed == Pointer::Button::Left) {
        press_steam_equipment(*window_spot, play);
    }
    if (over && pointer.pressed == Pointer::Button::Left && held_item_.quick_item() != 0) {
        sounds_.tried(false);
    }
    const auto asked = held_item_.use(pointer, over, play.character());
    if (asked) {
        perform(*asked, play);
    }
    return bag_spot || window_spot || asked;
}

void Ui::perform(const HeldItem::Asked& asked, Play& play) {
    using Action = HeldItem::Asked::Action;
    const auto& character = play.character();
    const auto place = character.place_in(asked.from);
    if (!place) {
        return;
    }
    switch (asked.action) {
    case Action::Move: sounds_.moved(play.move_item(asked.from, asked.to)); break;
    case Action::Drop: sounds_.tried(play.drop(*place, play.inventory().max_drop(character, *place))); break;
    case Action::Mend:
        if (const auto mended = character.place_in(asked.to)) {
            sounds_.mended(play.mend_with_kit(*place, *mended));
        }
        break;
    case Action::Use: use_pack_item(*place, play); break;
    }
}

// Steam `00453d80`, and `004f97e0` for what is used.
void Ui::use_pack_item(std::size_t place, Play& play) {
    using data::ItemRecord;
    constexpr std::uint16_t repair_kit = 1;
    const auto& character = play.character();
    const auto& carried = character.carried[place];
    if (play.player().dead() || carried.item <= 0 || static_cast<std::size_t>(carried.item) > item_table_->count()) {
        return;
    }
    const auto& item = item_table_->item(static_cast<std::size_t>(carried.item));
    const bool is_used = item.category == ItemRecord::Potion || item.category == ItemRecord::Scroll ||
                         item.category == ItemRecord::Food || item.category == ItemRecord::Light || item.invoke > 0;
    if (rules::school_of(item)) {
        if (play.spell_book().can_learn(character, carried.item)) {
            play.learn(place);
        } else {
            sounds_.tried(false);
        }
    } else if (item.category == ItemRecord::Tool && item.kind == repair_kit) {
        held_item_.mend_with(*carried.slot, character);
    } else if (is_used) {
        sounds_.cast(play.use_or_cast(place));
    } else if (item.pickup_text != 0) {
        const OpenWindows::Text text{OpenWindows::Text::Of::Item, item.pickup_text};
        if (windows_.text() == text) {
            windows_.close_text();
        } else {
            open_text(text);
        }
    }
}

ui::LockScreen::Attempt Ui::shown_attempt(const Play& play,
                                          std::span<ui::LockScreen::WantedSymbol> wanted_symbols) const {
    const auto& lock = *play.lock();
    const auto& attempt = lock.attempt;
    const auto wanted = attempt.wanted_symbols();
    std::ranges::transform(wanted, wanted_symbols.begin(), [](const rules::LockAttempt::WantedSymbol& symbol) {
        return ui::LockScreen::WantedSymbol{symbol.symbol, symbol.found};
    });
    ui::LockScreen::Attempt shown{.effect = lock.at.effect,
                                  .level = lock.at.level,
                                  .jammed = attempt.jammed(),
                                  .chance = attempt.chance(),
                                  .inspect_chance = attempt.inspect_chance(),
                                  .ring = attempt.ring(),
                                  .wanted_symbols = wanted_symbols.first(wanted.size()),
                                  .countdown = attempt.countdown(),
                                  .running = attempt.running(),
                                  .automatic = attempt.automatic(),
                                  .position = attempt.position(),
                                  .chosen_item = item_icon(lock.helper, true),
                                  .bash_progress = attempt.bash_progress(),
                                  .bash_chance = attempt.bash_chance()};
    const auto& lockpicks = ui::SteamLockScreen::lockpick_items;
    for (std::size_t place = 0; place < lockpicks.size(); ++place) {
        if (play.character().carries(lockpicks[place])) {
            shown.lockpicks[place] = item_icon(lockpicks[place], true);
            if (lock.helper == lockpicks[place]) {
                shown.chosen_lockpick = place;
            }
        }
    }
    return shown;
}
