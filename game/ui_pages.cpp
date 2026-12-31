#include "ui.h"

#include "engine/formats/al_texture.h"
#include "engine/rules/combat.h"
#include "engine/rules/inventory.h"
#include "engine/ui/atlas.h"
#include "engine/ui/item_icons.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace odl;

namespace {

using SymbolsToFind = std::array<ui::LockScreen::ToFind, rules::LockAttempt::max_to_find>;

} // namespace

std::optional<Pointer> pointer_after(Pointer pointer, const SDL_Event& event, bool over_a_plain_window) {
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
        if ((!left && event.button.button != SDL_BUTTON_RIGHT) || (down && over_a_plain_window)) {
            return std::nullopt;
        }
        move_to(event.button.windowID, event.button.x, event.button.y);
        const auto button = left ? Pointer::Button::Left : Pointer::Button::Right;
        down ? pointer.press(button) : pointer.release(button);
        return pointer;
    }
    case SDL_EVENT_MOUSE_WHEEL:
        if (over_a_plain_window) {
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
        case Kind::Detail: return Style::Gold;
        case Kind::Hint: return Style::Green;
        case Kind::Warning: return Style::Red;
        }
        return Style::Plain;
    };
    std::vector<ui::FrameLine> shown;
    for (const auto& line : lines) {
        shown.push_back({line.text, style_of(line.kind)});
    }
    return shown;
}

void Ui::load_pages(const Game& game) {
    const auto by_steam = [this](Role role) {
        return ui_skin_of(role, skins_, steam_version_) == data::UiSkin::Steam;
    };
    windows_.set_steam_parts(by_steam(Role::Inventory), by_steam(Role::Character));
    item_icons_.clear();
    load_lock_screen(game);
    load_character_page(game);
    if (lock_screen_ || steam_lock_screen_) {
        load_item_icons(game);
    }
    load_item_frames(game);
}

void Ui::add_pages(const Play& play, float width, float height) {
    if (shows_lock_screen(play)) {
        add_lock_screen(play, width, height);
    }
    if (shows_character_page()) {
        character_page_->add(sprites_, shown_character(play), *item_frame_, pointer_.x, pointer_.y, width, height);
    }
}

void Ui::use_pointer(const Pointer& pointer, Play& play) {
    if (drawn_on_.height == 0 || pointer.pressed != Pointer::Button::Left) {
        return;
    }
    if (shows_character_page()) {
        press_the_character_page(pointer.x, pointer.y, play);
    } else if (shows_lock_screen(play)) {
        press_the_lock_screen(pointer.x, pointer.y, play);
    }
}

void Ui::load_lock_screen(const Game& game) {
    lock_screen_.reset();
    steam_lock_screen_.reset();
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
}

void Ui::add_lock_screen(const Play& play, float width, float height) {
    SymbolsToFind to_find;
    const auto attempt = shown_attempt(play, to_find);
    if (lock_screen_) {
        lock_screen_->add(sprites_, attempt, width, height);
    } else {
        const auto under_the_mouse = steam_lock_screen_->pressed(attempt, pointer_.x, pointer_.y, width, height);
        steam_lock_screen_->add(sprites_, attempt, under_the_mouse, width, height);
    }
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

void Ui::load_character_page(const Game& game) {
    using data::CharacterRules;
    using data::IconTable;
    using ui::CharacterPage;
    using ui::Transparency;
    character_page_.reset();
    if (ui_skin_of(Role::Character, skins_, steam_version_) != data::UiSkin::Collectors) {
        return;
    }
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

    // The strings from `first` on, up to an empty one.
    const auto lines_from = [this](std::uint32_t first) {
        std::vector<std::string> lines;
        for (auto line = strings_with_places_.find(first);
             line != strings_with_places_.end() && line->first == first && !line->second.empty(); ++line, ++first) {
            lines.push_back(line->second);
        }
        return lines;
    };
    for (std::uint32_t attribute = 0; attribute < CharacterPage::attribute_count; ++attribute) {
        page.about_attributes.push_back(lines_from(CharacterPage::first_attribute_description + 4 * attribute));
    }
    const auto described = [&](std::int32_t first, std::int16_t description) {
        return description >= 0 ? lines_from(static_cast<std::uint32_t>(first + description))
                                : std::vector<std::string>{};
    };
    for (const auto& each : character_rules_->classes) {
        page.about_classes.push_back(described(CharacterRules::class_descriptions, each.description));
    }
    for (const auto& skill : character_rules_->skills) {
        page.about_skills.push_back(described(CharacterRules::skill_descriptions, skill.description));
    }
    for (std::uint32_t heraldry = 0; heraldry < icons.heraldry_icons.size(); ++heraldry) {
        std::vector lines{name_of(strings_, CharacterPage::first_heraldry_string + heraldry)};
        for (std::uint32_t line = 0; line < 3; ++line) {
            const auto text =
                strings_with_places_.find(CharacterPage::first_heraldry_description + 3 * heraldry + line);
            if (text != strings_with_places_.end() && !text->second.empty()) {
                lines.push_back(text->second);
            }
        }
        page.about_heraldries.push_back(std::move(lines));
    }
    character_page_ = std::move(page);
}

ui::CharacterPage::State Ui::shown_character(const Play& play) const {
    using data::SkillGroup;
    using ui::CharacterPage;
    // From the top of the page.
    constexpr std::array groups{SkillGroup::Weapons, SkillGroup::Defence, SkillGroup::General,
                                SkillGroup::Magic,   SkillGroup::Thief,   SkillGroup::Special};
    static_assert(groups.size() == CharacterPage::group_count);
    const auto& character = play.character();
    const auto& growth = play.growth();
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
    shown.numbers = {{{character.hit_points, play.max_hit_points()},
                      {bare.strike, geared.strike},
                      {bare.damage_percent, geared.damage_percent},
                      {bare.speed_percent, geared.speed_percent},
                      {bare.parry, geared.parry},
                      {bare.influence, geared.influence}}};
    const auto& race = character_rules_->races.at(character.race);
    auto undressed = character;
    std::ranges::for_each(undressed.carried, [](auto& carried) { carried.worn = false; });
    const auto bare_resistances = combat.resistances(undressed, *item_table_, race);
    const auto resistances = combat.resistances(character, *item_table_, race);
    for (std::size_t i = 0; i < shown.resistances.size(); ++i) {
        shown.resistances[i] = {bare_resistances[i], resistances[i]};
    }

    for (const auto number : character_rules_->skill_order) {
        const auto& skill = character_rules_->skills[number];
        const int level = rules::skill_of(character, number);
        const auto group = std::ranges::find(groups, skill.group);
        if (group == groups.end() || (level < 1 && !growth.may_have(character, number))) {
            continue;
        }
        const auto price = growth.price_of_skill(character, number);
        const bool can_raise = alive && price && *price <= character.points;
        const bool favoured = std::ranges::any_of(character.classes, [&](std::int8_t of_class) {
            return of_class > 0 && std::ranges::count(character_rules_->classes.at(static_cast<std::size_t>(of_class))
                                                          .favoured_skills,
                                                      number, &data::CharacterClass::FavouredSkill::skill) != 0;
        });
        shown.skills.push_back({.number = number,
                                .group = static_cast<std::size_t>(group - groups.begin()),
                                .level = level,
                                .price = can_raise || level > 0 ? growth.points_for_next_level(character, number) : 0,
                                .can_raise = can_raise,
                                .favoured = favoured});
    }
    return shown;
}

void Ui::press_the_character_page(float x, float y, Play& play) {
    using Kind = ui::CharacterPage::Spot::Kind;
    const auto shown = shown_character(play);
    const auto width = static_cast<float>(drawn_on_.width);
    const auto height = static_cast<float>(drawn_on_.height);
    const auto press = character_page_->pressed(shown, x, y, width, height);
    if (!press) {
        return;
    }
    if (press->kind == Kind::Cross) {
        windows_.close();
        return;
    }
    if (press->kind == Kind::Attribute) {
        play.raise(static_cast<data::Attribute>(press->number));
    } else {
        play.raise_skill(press->number);
    }
    character_page_->throw_sparks(*press, shown, width, height);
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

void Ui::load_item_frames(const Game& game) {
    item_frame_.reset();
    steam_item_frame_.reset();
    const auto shown_by = [this](data::UiSkin skin) {
        return ui_skin_of(Role::Inventory, skins_, steam_version_) == skin ||
               ui_skin_of(Role::Character, skins_, steam_version_) == skin;
    };
    if (shown_by(data::UiSkin::Collectors)) {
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
    if (shown_by(data::UiSkin::Steam)) {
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
    if (steam_item_frame_) {
        steam_item_frame_->add(sprites_, frame_lines(lines), x, y, width, height);
    } else if (item_frame_) {
        item_frame_->add(sprites_, frame_lines(lines), x, y, width, height);
    }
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
