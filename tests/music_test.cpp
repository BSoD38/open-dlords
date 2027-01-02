#include "engine/rules/music.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <random>
#include <set>
#include <string_view>
#include <vector>

using namespace odl::rules;

namespace {

using Order = Music::Order;
using What = Order::What;
using Orders = std::vector<Order>;

constexpr std::string_view theme = "DL_MainMenuTheme.mp3";
constexpr std::string_view victory = "Enigma_flute.mp3";
constexpr std::string_view death = "Death_DL.mp3";
constexpr std::array<std::string_view, 4> fights{"Warrior.mp3", "Soulscreamer.mp3", "Fight.mp3", "Dangercombat.mp3"};

struct Listener {
    explicit Listener(bool steam_version, std::size_t segment = 1) : music(steam_version) { now.segment = segment; }

    // What the music asks for after `seconds`. A track that it starts or resumes plays until `ends`.
    Orders after(float seconds = 0) {
        auto orders = music.advance(seconds, now, random);
        now.attacked = now.kill = false;
        for (const auto& order : orders) {
            now.playing = order.what == What::FadeOut ? now.playing : order.what != What::Silence;
        }
        return orders;
    }
    Orders ends() {
        now.playing = false;
        return after();
    }
    // The track that starts when the one before it and the pause are over.
    std::string_view next() {
        now.playing = false;
        const auto orders = after(2);
        REQUIRE(orders.size() == 1);
        CHECK(orders.front().what == What::Play);
        return orders.front().file;
    }
    // An attack on the player that starts the music of a fight.
    Order fight() {
        now.foe_in_sight = true;
        const auto before = music;
        for (std::uint32_t seed = 1; seed < 100; ++seed) {
            random.seed(seed);
            now.attacked = true;
            if (const auto orders = after(); !orders.empty()) {
                REQUIRE(orders.size() == 1);
                CHECK(std::ranges::count(fights, orders.front().file) == 1);
                return orders.front();
            }
            music = before;
        }
        FAIL("no fight track");
        return {};
    }

    Music music;
    Music::Moment now;
    std::minstd_rand random{1};
};

Orders play(std::string_view file) { return {{What::Play, file}}; }
const Orders go_back{{What::GoBack}};
const Orders silence{{What::Silence}};

} // namespace

TEST_CASE("music: the Collector's Edition repeats its theme in the menu, and has no other") {
    const auto collectors_theme = play("DL_Theme.mp3");
    Listener listener(false, 0);
    listener.now.in_the_menu = true;
    CHECK(listener.after() == collectors_theme);
    CHECK(listener.after(100).empty());
    CHECK(listener.ends() == collectors_theme);

    listener.now.in_the_menu = false;
    listener.now.segment = 5;
    listener.now.loads = 1;
    CHECK(listener.after() == Orders{{What::FadeOut}});
    CHECK(listener.after(1).empty());
    CHECK(listener.ends() == silence);
    listener.now.attacked = listener.now.kill = listener.now.player_is_dead = true;
    CHECK(listener.after(100).empty());

    listener.now.in_the_menu = true;
    CHECK(listener.after() == collectors_theme);
}

TEST_CASE("music: a film that stops the theme is followed by it at once") {
    for (const bool steam_version : {false, true}) {
        Listener listener(steam_version, 0);
        listener.now.in_the_menu = true;
        const auto starts = listener.after();
        listener.music.stopped();
        CHECK(listener.ends() == starts);
    }
}

TEST_CASE("music: Steam's theme fades out when play begins, and the track of the segment follows at once") {
    Listener listener(true, 4);
    listener.now.in_the_menu = true;
    CHECK(listener.after() == play(theme));
    CHECK(listener.ends().empty());
    CHECK(listener.after(1.9F).empty());
    CHECK(listener.after(0.2F) == play(theme));
    listener.now.in_the_menu = false;
    listener.now.loads = 1;
    CHECK(listener.after() == Orders{{What::FadeOut}});
    CHECK(listener.after(1).empty());
    CHECK(listener.ends() == play("Dungeonlordscredits.mp3"));
}

TEST_CASE("music: the tracks by segment, with a pause between them") {
    const auto check = [](std::size_t segment, std::initializer_list<std::string_view> tracks) {
        CAPTURE(segment);
        Listener listener(true, segment);
        for (const auto track : tracks) {
            CHECK(listener.next() == track);
        }
    };
    check(0, {"DL_openmix_music.mp3", "Outro.mp3", theme, "DL_openmix_music.mp3"});
    for (const std::size_t segment : {4, 5, 6, 7, 8, 10}) {
        check(segment, {"Dungeonlordscredits.mp3", "Dungeonlordscredits.mp3"});
    }
    check(11, {"Dephts.mp3", "Dephts.mp3"});
    check(12, {"Dephts.mp3", "Dephts.mp3"});
    for (const std::size_t segment : {14, 37, 42}) {
        check(segment, {"Credits.mp3", "Credits.mp3"});
    }
    for (const std::size_t segment : {1, 3, 9, 13, 35, 38, 43}) {
        check(segment, {"Dephts.mp3", "Tension.mp3", "Dephts.mp3"});
    }
    for (const std::size_t segment : {36, 40, 41}) {
        Listener listener(true, segment);
        std::set<std::string_view> between;
        for (int i = 0; i < 20; ++i) {
            CHECK(listener.next() == theme);
            between.insert(listener.next());
        }
        CHECK(between == std::set<std::string_view>{theme, "Credits.mp3"});
    }

    Listener listener(true);
    CHECK(listener.after() == play("Dephts.mp3"));
    CHECK(listener.ends().empty());
    CHECK(listener.after(1.9F).empty());
    CHECK(listener.after(0.2F) == play("Tension.mp3"));
}

TEST_CASE("music: a new segment and a loaded game stop the music and start the next track") {
    Listener listener(true);
    listener.after();
    listener.now.segment = 14;
    CHECK(listener.after() == Orders{{What::Silence}, {What::Play, "Credits.mp3"}});
    listener.now.loads = 1;
    CHECK(listener.after() == Orders{{What::Silence}, {What::Play, "Credits.mp3"}});
    // In the pause between two tracks.
    CHECK(listener.ends().empty());
    listener.now.segment = 11;
    CHECK(listener.after() == play("Dephts.mp3"));
    // In a fight.
    listener.fight();
    listener.now.loads = 2;
    CHECK(listener.after() == Orders{{What::Silence}, {What::Play, "Dephts.mp3"}});
    CHECK(!listener.music.in_a_fight());
}

TEST_CASE("music: a fight that the menu ends has no victory in the next game") {
    Listener listener(true);
    listener.after();
    listener.fight();
    listener.now.kill = true;
    listener.after();
    listener.now.kill = false;
    listener.now.in_the_menu = true;
    CHECK(listener.after() == Orders{{What::Silence}, {What::Play, theme}});
    listener.now.in_the_menu = false;
    listener.now.loads = 1;
    CHECK(listener.after() == Orders{{What::FadeOut}});
    CHECK(listener.ends() == play("Tension.mp3"));
    CHECK(listener.after(10).empty());
}

TEST_CASE("music: four of ten attacks start the music of a fight, each of four tracks as often") {
    std::map<std::string_view, int> started;
    int attacks = 0;
    std::minstd_rand random{7};
    for (; attacks < 10000; ++attacks) {
        Music music(true);
        music.advance(0, {.segment = 1}, random);
        const auto orders = music.advance(0, {.segment = 1, .attacked = true, .playing = true}, random);
        CHECK(music.in_a_fight());
        if (!orders.empty()) {
            CHECK(orders.front().what == What::Interrupt);
            ++started[orders.front().file];
        }
        CHECK(music.advance(0, {.segment = 1, .attacked = true, .playing = true}, random).empty());
    }
    CHECK(started.size() == fights.size());
    for (const auto track : fights) {
        CHECK(started[track] == doctest::Approx(1000).epsilon(0.1));
    }
}

TEST_CASE("music: a fight interrupts the track until a minute after the last attack") {
    Listener listener(true);
    listener.after();
    const auto started = listener.fight();
    CHECK(started.what == What::Interrupt);
    CHECK(listener.after(59).empty());
    CHECK(listener.ends() == play(started.file));
    listener.now.attacked = true;
    CHECK(listener.after(0.5F).empty());
    CHECK(listener.after(59).empty());
    CHECK(listener.after(2) == go_back);
    CHECK(!listener.music.in_a_fight());
    CHECK(listener.ends().empty());
    CHECK(listener.after(2) == play("Tension.mp3"));
}

TEST_CASE("music: a fight ends three seconds after the last foe is out of sight") {
    Listener listener(true);
    listener.after();
    CHECK(listener.fight().what == What::Interrupt);
    listener.now.foe_in_sight = false;
    CHECK(listener.after(1).empty());
    CHECK(listener.after(2.9F).empty());
    CHECK(listener.after(0.2F) == go_back);
}

TEST_CASE("music: a fight that began in silence is followed by the next track") {
    Listener listener(true);
    listener.after();
    CHECK(listener.ends().empty());
    CHECK(listener.fight().what == What::Play);
    listener.now.foe_in_sight = false;
    listener.after();
    CHECK(listener.after(3) == silence);
    CHECK(listener.after() == play("Tension.mp3"));
}

TEST_CASE("music: the track of a victory follows a kill in a fight") {
    Listener listener(true);
    listener.after();
    // Without the music of a fight there is none.
    listener.now.kill = true;
    CHECK(listener.after(10).empty());
    listener.fight();
    listener.now.kill = true;
    CHECK(listener.after().empty());
    CHECK(listener.after(2.9F).empty());
    CHECK(listener.after(0.2F) == play(victory));
    CHECK(!listener.music.in_a_fight());
    // Another kill starts it again.
    listener.now.kill = true;
    CHECK(listener.after() == play(victory));
    CHECK(listener.ends() == go_back);

    // An attack after the kill takes the victory back.
    listener.fight();
    listener.now.kill = true;
    listener.after();
    listener.now.attacked = true;
    CHECK(listener.after(1).empty());
    listener.now.foe_in_sight = false;
    listener.after();
    CHECK(listener.after(3) == go_back);
}

TEST_CASE("music: the death of the player has a track, which a fight cuts to three seconds") {
    Listener listener(true);
    listener.after();
    listener.now.player_is_dead = true;
    CHECK(listener.after() == Orders{{What::Interrupt, death}});
    CHECK(listener.after(10).empty());
    CHECK(listener.ends() == go_back);
    CHECK(listener.after(10).empty());

    listener.now.player_is_dead = false;
    listener.after();
    listener.fight();
    listener.now.foe_in_sight = false;
    listener.now.player_is_dead = true;
    CHECK(listener.after() == play(death));
    CHECK(listener.after(2.9F).empty());
    CHECK(listener.after(0.2F) == go_back);
}

TEST_CASE("music: a missing track is tried again after the pause, and does not stop the rest") {
    Listener listener(true);
    CHECK(listener.after() == play("Dephts.mp3"));
    CHECK(listener.ends().empty());
    CHECK(listener.after(2) == play("Tension.mp3"));
    const auto fight = listener.fight();
    CHECK(listener.ends() == play(fight.file));
    listener.now.foe_in_sight = false;
    listener.after();
    CHECK(listener.after(3) == go_back);
}
