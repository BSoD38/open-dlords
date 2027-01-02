#include "engine/rules/music.h"

#include "engine/rules/dice.h"

#include <algorithm>
#include <array>
#include <utility>

namespace odl::rules {

namespace {

constexpr std::string_view collectors_theme = "DL_Theme.mp3";
// Steam `00789a9c`.
constexpr std::array<std::string_view, 14> tracks{
    "DL_MainMenuTheme.mp3", "DL_openmix_music.mp3", "Outro.mp3",        "Dephts.mp3",       "Tension.mp3",
    "DL_MainMenuTheme.mp3", "Credits.mp3",          "Fight.mp3",        "Soulscreamer.mp3", "Warrior.mp3",
    "Dangercombat.mp3",     "Enigma_flute.mp3",     "Death_DL.mp3",     "Dungeonlordscredits.mp3"};
constexpr std::size_t theme = 0;
constexpr std::size_t victory = 11;
constexpr std::size_t death = 12;
// Each of them comes one time in ten.
constexpr std::array<std::size_t, 4> fights{9, 8, 7, 10};

constexpr float pause_seconds = 2;
constexpr float fight_seconds = 60;
constexpr float max_seconds_after_fight = 3;

} // namespace

std::vector<Music::Order> Music::advance(float seconds, const Moment& now, std::minstd_rand& random) {
    orders_.clear();
    playing_ = now.playing;
    const bool is_another_game = now.loads != loads_;
    const bool arrives = now.segment != segment_ || is_another_game;
    if (is_another_game) {
        fight_left_ = 0;
        victory_follows_ = false;
    }
    segment_ = now.segment;
    loads_ = now.loads;
    const bool was_in_menu = std::exchange(is_in_menu_, now.is_in_menu);
    if (was_in_menu && !is_in_menu_) {
        pause_.reset();
        if (playing_) {
            order(Order::What::FadeOut);
            is_fading_out_ = true;
        }
    } else if (is_in_menu_ ? !was_in_menu : arrives) {
        fall_silent();
    }
    advance_music(seconds, random);
    if (steam_version_ && !is_in_menu_) {
        update_combat_music(seconds, now, random);
    }
    return std::exchange(orders_, {});
}

void Music::order(Order::What what, std::string_view file) { orders_.push_back({what, file}); }

void Music::play(std::size_t track) {
    order(Order::What::Play, steam_version_ ? tracks[track] : collectors_theme);
    playing_ = true;
    pause_ = pause_seconds;
}

void Music::fall_silent() {
    if (playing_ || interrupts_) {
        order(Order::What::Silence);
    }
    playing_ = false;
    is_fading_out_ = false;
    pause_.reset();
    interlude_.reset();
    interrupts_ = false;
}

// Steam `0052e400`, 1.5C `0050b5f0`.
void Music::advance_music(float seconds, std::minstd_rand& random) {
    if (playing_) {
        return;
    }
    const bool faded_out = std::exchange(is_fading_out_, false);
    if (!steam_version_) {
        if (is_in_menu_) {
            play(theme);
        } else if (faded_out) {
            order(Order::What::Silence);
        }
    } else if (interlude_ == victory || interlude_ == death) {
        end_interlude();
    } else if (interlude_) {
        play(*interlude_);
    } else if (!pause_ || (*pause_ -= seconds) <= 0) {
        play(is_in_menu_ ? theme : next_track(random));
    }
}

// Steam `0052e0b0`.
std::size_t Music::next_track(std::minstd_rand& random) {
    std::size_t track = last_ == 3 ? 4 : 3;
    switch (segment_) {
    case 0: track = last_ == 1 ? 2 : last_ == 2 ? 0 : 1; break;
    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
    case 10: track = 13; break;
    case 11:
    case 12: track = 3; break;
    case 14:
    case 37:
    case 42: track = 6; break;
    case 36:
    case 40:
    case 41: track = last_ != 5 ? 5 : below(random, 2) == 0 ? 0 : 6; break;
    default: break;
    }
    last_ = track;
    return track;
}

// Steam `0044ab40`, `00435ac0`, `00427eb0` and `0044b450`.
void Music::update_combat_music(float seconds, const Moment& now, std::minstd_rand& random) {
    if (is_in_fight() && (fight_left_ -= seconds) <= 0) {
        fight_left_ = 0;
        if (std::exchange(victory_follows_, false)) {
            start_interlude(victory);
        } else {
            end_interlude();
        }
    }
    if (now.attacked) {
        const auto roll = static_cast<std::size_t>(below(random, 10));
        if (!is_in_fight() && roll < fights.size()) {
            start_interlude(fights[roll]);
        }
        fight_left_ = fight_seconds;
        victory_follows_ = false;
    }
    if (now.kill && interlude_) {
        if (is_in_fight()) {
            victory_follows_ = true;
        } else {
            start_interlude(victory);
        }
    }
    if (!std::exchange(player_was_dead_, now.player_is_dead) && now.player_is_dead) {
        start_interlude(death);
    }
    if (now.kill || !(now.attacked || now.foe_in_sight)) {
        fight_left_ = std::min(fight_left_, max_seconds_after_fight);
    }
}

// Steam `0052e600`.
void Music::start_interlude(std::size_t track) {
    if (!interlude_) {
        interrupts_ = playing_;
    }
    order(!interlude_ && playing_ ? Order::What::Interrupt : Order::What::Play, tracks[track]);
    interlude_ = track;
    playing_ = true;
    is_fading_out_ = false;
    pause_ = pause_seconds;
}

// Steam `0052e270`.
void Music::end_interlude() {
    pause_.reset();
    if (interlude_) {
        order(interrupts_ ? Order::What::GoBack : Order::What::Silence);
        playing_ = interrupts_;
    }
    if (interrupts_) {
        pause_ = pause_seconds;
    }
    interlude_.reset();
    interrupts_ = false;
}

} // namespace odl::rules
