#include "installs.h"
#include "temporary_directory.h"

#include "engine/assets/install.h"
#include "engine/formats/io.h"
#include "engine/platform/film.h"
#include "engine/platform/film_file.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>

using namespace odl;
using platform::FilmFile;

TEST_CASE("a film is in the middle of the screen, as large as on the menu screens of its version") {
    CHECK(platform::place_of_film({640, 480}, {800, 600}) == ui::Rect{80, 60, 640, 480});
    CHECK(platform::place_of_film({640, 480}, {1600, 1200}) == ui::Rect{160, 120, 1280, 960});
    CHECK(platform::place_of_film({1280, 1024}, {1280, 1024}) == ui::Rect{0, 0, 1280, 1024});
    CHECK(platform::place_of_film({1280, 1024}, {640, 512}) == ui::Rect{0, 0, 640, 512});
    CHECK(platform::place_of_film({1280, 1024}, {4000, 2048}) == ui::Rect{720, 0, 2560, 2048});
}

TEST_CASE("the time in a film goes by the clock, and keeps in step with the sound while there is some") {
    CHECK(platform::time_in_film(1.0, 0.25, std::nullopt) == doctest::Approx(1.25));
    for (const double lead : {-0.5, 0.5}) {
        CAPTURE(lead);
        constexpr double passed = 0.016;
        double seconds = 1.0;
        double heard = seconds + lead;
        for (int i = 0; i < 60; ++i) {
            heard += passed;
            const double next = platform::time_in_film(seconds, passed, heard);
            CHECK((lead < 0 || next > seconds));
            seconds = next;
        }
        CHECK(std::abs(seconds - heard) < 0.01);
    }
}

TEST_CASE("a file that is missing or no film is not read") {
    const TemporaryDirectory folder;
    CHECK_THROWS_AS(FilmFile(folder.path / "missing.film"), std::runtime_error);
    const std::string header = "BIKi and then something that is not a film, for longer than a header is";
    for (const auto& content : {std::string(), header.substr(0, 4), header}) {
        const auto file = folder.path / "broken.film";
        formats::write_file(file, std::as_bytes(std::span(content)));
        CHECK_THROWS_AS(FilmFile{file}, std::runtime_error);
    }
}

RELEASE_TEST_CASE("game data: the films of the game are read, with a sound that runs ahead of the picture") {
    for (const auto& root : install_dirs<Release>()) {
        const assets::Install install(root, {});
        const auto files = install.files_in("bink_video", ".bik");
        CHECK(files.size() == (install.is_steam_version() ? 13 : 6));
        for (const auto& path : files) {
            CAPTURE(path);
            FilmFile film(path);
            CHECK(film.seconds_per_frame() > 1.0 / 30.1);
            CHECK(film.seconds_per_frame() < 1.0 / 24.9);
            const auto* first = film.next_frame();
            REQUIRE(first != nullptr);
            CHECK(first->rgba.size() == std::size_t{first->width} * first->height * 4);
            const auto samples = film.take_samples();
            CHECK(film.take_samples().empty());
            CHECK(samples.empty() != film.sound().has_value());
            if (const auto& sound = film.sound()) {
                CHECK(sound->channels == 2);
                CHECK(static_cast<double>(samples.size()) / sound->channels / sound->rate > 0.7);
            }
        }
        FilmFile logo(install.find("bink_video/hp_logo.bik").value());
        std::size_t frames = 0;
        std::size_t samples = 0;
        bool has_a_picture = false;
        while (const auto* frame = logo.next_frame()) {
            ++frames;
            samples += logo.take_samples().size();
            has_a_picture = has_a_picture || std::ranges::any_of(frame->rgba, [](std::byte value) {
                                return value > std::byte{32} && value < std::byte{255};
                            });
        }
        CHECK(frames == (install.is_steam_version() ? 80 : 121));
        CHECK(has_a_picture);
        const double seconds_of_sound = static_cast<double>(samples) / logo.sound()->channels / logo.sound()->rate;
        const double seconds_of_picture = static_cast<double>(frames) * logo.seconds_per_frame();
        CHECK(seconds_of_sound == doctest::Approx(seconds_of_picture).epsilon(0.02));
        CHECK(logo.next_frame() == nullptr);
    }
}
