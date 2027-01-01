#include "ui.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

using namespace odl;
using ui::Option;
using ui::OptionsScreen;
using ui::SteamOptionsFrame;
using ui::SteamOptionsPage;

namespace {

// This engine's own, as neither version has such a button.
constexpr const char* more_word = "MORE";

// Gives `use` the member of `options` that `option` is. The resolution is none of them.
template <typename Options, typename Use>
void with_member(Options& options, Option option, const Use& use) {
    switch (option) {
    case Option::MonsterDifficulty: use(options.monster_difficulty); break;
    case Option::RandomEncounters: use(options.random_encounters); break;
    case Option::TargetCone: use(options.target_cone); break;
    case Option::Compass: use(options.compass); break;
    case Option::ScreenResolution: break;
    case Option::Gamma: use(options.gamma); break;
    case Option::Shadows: use(options.shadows); break;
    case Option::ViewDistance: use(options.view_distance); break;
    case Option::GrassDetail: use(options.tree_and_grass_detail); break;
    case Option::ToonShader: use(options.toon_shader); break;
    case Option::MouseXSensitivity: use(options.mouse_x_sensitivity); break;
    case Option::MouseYSensitivity: use(options.mouse_y_sensitivity); break;
    case Option::MouseXInvert: use(options.mouse_x_inverted); break;
    case Option::MouseYInvert: use(options.mouse_y_inverted); break;
    case Option::MouseYLock: use(options.mouse_y_locked); break;
    case Option::CameraSmoothing: use(options.camera_smoothing); break;
    case Option::PointAndClick: use(options.point_and_click); break;
    case Option::ShieldBlock: use(options.shield_block); break;
    case Option::AutoSwap: use(options.auto_swap_weapon); break;
    case Option::MasterVolume: use(options.master_volume); break;
    case Option::EffectsVolume: use(options.sound_volume); break;
    case Option::MusicVolume: use(options.music_volume); break;
    case Option::SpeechVolume: use(options.speech_volume); break;
    case Option::AmbientVolume: use(options.ambient_volume); break;
    }
}

int value_in(const formats::GameOptions& options, Option option) {
    // The player may have written any number into the file.
    constexpr std::uint32_t highest = 100;
    int value = 0;
    with_member(options, option,
                [&](std::uint32_t member) { value = static_cast<int>(std::min(member, highest)); });
    return value;
}

void set_value(formats::GameOptions& options, Option option, int value) {
    with_member(options, option,
                [&](auto& member) { member = static_cast<std::remove_reference_t<decltype(member)>>(value); });
}

ui::OptionSet without_effect(bool is_steam_version) {
    ui::OptionSet options{Option::Gamma,       Option::Shadows,       Option::ToonShader,  Option::ViewDistance,
                          Option::GrassDetail, Option::PointAndClick, Option::ShieldBlock, Option::AutoSwap};
    if (is_steam_version) {
        options.insert(Option::CameraSmoothing);
    }
    return options;
}

ui::OptionChoices& choices_of(SettingsPage::Collectors& shown) { return shown.page.choices; }
ui::OptionChoices& choices_of(SettingsPage::Steam& shown) { return shown.state.choices; }

// 1.5C `00434c80`, steam `00440440`. The music is heard anyway.
std::optional<VolumeSound> sound_of(Option volume) {
    switch (volume) {
    case Option::MasterVolume: return VolumeSound{431, audio::Bus::Interface};
    case Option::EffectsVolume: return VolumeSound{431, audio::Bus::Effects};
    case Option::SpeechVolume: return VolumeSound{698, audio::Bus::Speech};
    case Option::AmbientVolume: return VolumeSound{503, audio::Bus::Ambient};
    default: return std::nullopt;
    }
}

// What the pointer is on. The button of the keys has no page to lead to.
std::optional<SteamOptionsPage::Spot> under(const SteamOptionsPage::State& state, const Pointer& pointer, float width,
                                            float height) {
    const auto spot = SteamOptionsPage::pressed(state, pointer.x, pointer.y, width, height);
    constexpr SteamOptionsPage::Spot keys{.kind = SteamOptionsPage::Spot::Kind::Button,
                                          .button = SteamOptionsFrame::Button::OtherPage};
    return spot == keys ? std::nullopt : spot;
}

} // namespace

std::set<ScreenSize> sizes_of_the_display(SDL_Window* window) {
    std::set<ScreenSize> sizes;
    int count = 0;
    SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(SDL_GetDisplayForWindow(window), &count);
    for (int i = 0; i < count; ++i) {
        sizes.emplace(modes[i]->w, modes[i]->h);
    }
    SDL_free(modes);
    return sizes;
}

void Ui::open_options() {
    if (plain(Role::Options)) {
        settings_open_ = true;
        return;
    }
    windows_.open(Role::Options);
    if (!settings_page_) {
        load_settings_page(*game_);
    }
    std::visit([](auto& shown) { shown.state.dragged.reset(); }, *settings_page_);
}

void Ui::load_settings_page(const Game& game) {
    settings_page_.reset();
    if (windows_.window() != Role::Options) {
        return;
    }
    if (plain(Role::Options)) {
        windows_.go_back();
        return;
    }
    if (skin_of(Role::Options) == data::UiSkin::Collectors) {
        settings_page_ = read_settings_page(game);
    } else {
        settings_page_ = read_steam_settings_page(game);
    }
    std::visit([&](auto& shown) { shown.state.unavailable = without_effect(steam_version_); }, *settings_page_);
    fill_the_settings_page();
}

SettingsPage::Collectors Ui::read_settings_page(const Game& game) {
    using ui::OptionsPage;
    using ui::Transparency;
    const auto word_of = [this](std::uint32_t string) { return name_of(strings_, string); };
    SettingsPage::Collectors shown;
    auto& [page, screen, state] = shown;
    page.wide_box = art(game, OptionsPage::wide_box_file, Transparency::GreenKey);
    page.narrow_box = art(game, OptionsPage::narrow_box_file, Transparency::GreenKey);
    page.wide_rail = art(game, OptionsPage::wide_rail_file, Transparency::Opaque);
    page.narrow_rail = art(game, OptionsPage::narrow_rail_file, Transparency::Opaque);
    page.thumb = art(game, OptionsPage::thumb_file, Transparency::GreenKey);
    for (const auto& [option, label, first_value, value_count] : OptionsPage::strings) {
        page.labels[option] = word_of(label);
        for (std::uint32_t value = 0; value < value_count; ++value) {
            page.choices[option].push_back(word_of(first_value + value));
        }
    }
    screen.backdrop = art(game, OptionsScreen::backdrop_file, Transparency::Opaque);
    screen.white = texture({1, 1, false, std::vector(4, std::byte{255})});
    for (std::size_t button = 0; button < screen.buttons.size(); ++button) {
        screen.buttons[button] = art(game, OptionsScreen::button_files[button], Transparency::GreenKey);
        screen.words[button] = word_of(OptionsScreen::word_strings[button]);
    }
    screen.title_font = bitmap_font(game, OptionsScreen::title_font_slot);
    screen.label_font = bitmap_font(game, OptionsScreen::label_font_slot);
    screen.value_font = bitmap_font(game, OptionsScreen::value_font_slot);
    screen.word_font = bitmap_font(game, OptionsScreen::word_font_slot);
    screen.more_word = more_word;
    for (std::size_t of = 0; of < screen.lines.size(); ++of) {
        std::ranges::transform(OptionsScreen::line_strings[of], screen.lines[of].begin(), word_of);
    }
    screen.has_other_page = false;
    return shown;
}

SettingsPage::Steam Ui::read_steam_settings_page(const Game& game) {
    using ui::Transparency;
    const auto word_of = [this](std::uint32_t string) { return name_of(strings_, string); };
    SettingsPage::Steam shown;
    auto& [page, frame, state] = shown;
    page.texture = art(game, SteamOptionsPage::texture_file, Transparency::Alpha);
    std::ranges::transform(SteamOptionsPage::heading_strings, page.headings.begin(), word_of);
    for (const auto& [option, label] : SteamOptionsPage::label_strings) {
        page.labels[option] = word_of(label);
        for (const auto value : SteamOptionsPage::value_strings(option)) {
            state.choices[option].push_back(word_of(value));
        }
    }
    frame.backdrop = art(game, SteamOptionsFrame::backdrop_file, Transparency::Opaque);
    frame.button_texture = art(game, SteamOptionsFrame::button_file, Transparency::Alpha);
    frame.white = texture({1, 1, false, std::vector(4, std::byte{255})});
    frame.title_font = atlas_font(game, SteamOptionsFrame::title_font_number, false);
    frame.heading_font = atlas_font(game, SteamOptionsFrame::heading_font_number, false);
    frame.label_font = atlas_font(game, SteamOptionsFrame::label_font_number, false);
    frame.value_font = atlas_font(game, SteamOptionsFrame::value_font_number, false);
    frame.word_font = atlas_font(game, SteamOptionsFrame::word_font_number, false);
    frame.lit_word_font = atlas_font(game, SteamOptionsFrame::lit_word_font_number, false);
    std::ranges::transform(SteamOptionsFrame::title_strings, frame.titles.begin(), word_of);
    frame.defaults_word = word_of(SteamOptionsFrame::defaults_string);
    frame.main_menu_word = word_of(SteamOptionsFrame::main_menu_string);
    frame.more_word = more_word;
    frame.has_other_page = false;
    return shown;
}

void Ui::keep_the_settings_page_in_step(const ScreenSize& present, SDL_Window* window) {
    if (!shows_settings_page()) {
        return;
    }
    constexpr ScreenSize smallest{800, 600};
    auto sizes = sizes_of_the_display(window);
    std::erase_if(sizes, [&](const ScreenSize& size) {
        return size.first < smallest.first || size.second < smallest.second;
    });
    const auto shown = sizes.insert(present).first;
    present_size_ = static_cast<std::size_t>(std::distance(sizes.begin(), shown));
    sizes_.assign(sizes.begin(), sizes.end());
    fill_the_settings_page();
}

void Ui::fill_the_settings_page() {
    std::vector<std::string> sizes;
    for (const auto& [width, height] : sizes_) {
        sizes.push_back(std::to_string(width) + " x " + std::to_string(height));
    }
    std::visit(
        [&](auto& shown) {
            for (const auto& [option, label] : shown.page.labels) {
                shown.state.values[option] = value_in(options_, option);
            }
            shown.state.values[Option::ScreenResolution] = static_cast<int>(present_size_);
            choices_of(shown)[Option::ScreenResolution] = std::move(sizes);
        },
        *settings_page_);
}

void Ui::add_settings_page(float width, float height) {
    if (const auto* own = std::get_if<SettingsPage::Collectors>(&*settings_page_)) {
        own->page.add(sprites_, own->state, own->screen, width, height);
        return;
    }
    const auto& [page, frame, state] = std::get<SettingsPage::Steam>(*settings_page_);
    page.add(sprites_, state, under(state, pointer_, width, height), frame, width, height);
}

void Ui::use_the_settings_page(const Pointer& pointer) {
    const auto width = static_cast<float>(drawn_on_.width);
    const auto height = static_cast<float>(drawn_on_.height);
    const bool is_pressed = pointer.pressed == Pointer::Button::Left;
    const auto press = [this](auto button) {
        using Button = decltype(button);
        if (button == Button::Defaults) {
            set_the_defaults();
        } else if (button == Button::More) {
            settings_open_ = true;
        } else if (button != Button::OtherPage) {
            windows_.go_back();
        }
    };
    const auto take_from = [&](auto& state) {
        if (!pointer.held) {
            state.release();
        }
        if (const auto changed = std::exchange(state.changed, std::nullopt)) {
            const int value = state.values.at(*changed);
            if (changed == Option::ScreenResolution) {
                chosen_size_ = sizes_.at(static_cast<std::size_t>(value));
            } else {
                set_value(options_, *changed, value);
            }
        }
        if (const auto let_go = std::exchange(state.let_go, std::nullopt)) {
            volume_sound_ = sound_of(*let_go);
        }
        for (const auto number : std::exchange(state.sounds, {})) {
            sounds_.play(number);
        }
    };
    if (auto* own = std::get_if<SettingsPage::Collectors>(&*settings_page_)) {
        const auto button = OptionsScreen::pressed({width, height}, OptionsScreen::Settings, pointer.x, pointer.y);
        if (is_pressed && button != OptionsScreen::Button::OtherPage) {
            if (const auto pressed = own->page.press(own->state, pointer.x, pointer.y, width, height)) {
                press(*pressed);
            }
        }
        ui::OptionsPage::drag(own->state, pointer.x, width, height);
        take_from(own->state);
        return;
    }
    auto& state = std::get<SettingsPage::Steam>(*settings_page_).state;
    if (const auto spot = under(state, pointer, width, height); spot && is_pressed) {
        state.press(*spot, pointer.x, width, height);
        if (spot->kind == SteamOptionsPage::Spot::Kind::Button) {
            press(spot->button);
        }
    }
    state.drag(pointer.x, width, height);
    take_from(state);
}

void Ui::set_the_defaults() {
    const auto shipped = formats::GameOptions::shipped_with(steam_version_);
    std::visit(
        [&](const auto& shown) {
            for (const auto& [option, label] : shown.page.labels) {
                set_value(options_, option, value_in(shipped, option));
            }
        },
        *settings_page_);
    chosen_size_ = {data::Display().width, data::Display().height};
}

bool Ui::holds_a_slider() const {
    return shows_settings_page() &&
           std::visit([](const auto& shown) { return shown.state.dragged.has_value(); }, *settings_page_);
}
