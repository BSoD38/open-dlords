#include "temporary_directory.h"

#include "engine/scene/segment_logic.h"

#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace odl;

namespace {

// A scene that lacks the model of the item that an outfit holds until it is given it. The game has no file for any.
struct Wardrobe {
    TemporaryDirectory folder;
    assets::Install install = with_models();
    assets::Tables tables;
    assets::ModelLibrary library{install, tables};
    scene::Cast cast{install, tables, library};
    scene::Fitting fitting;
    std::set<std::size_t> has;
    // The stances and the items of what has been loaded.
    std::vector<std::pair<int, std::size_t>> taken;

    assets::Install with_models() const {
        std::filesystem::create_directory(folder.path / "grn_model");
        return assets::Install(folder.path, [](const std::string&) {});
    }
    bool is_done(std::uint8_t style, std::uint16_t item) {
        level::PlayerOutfit outfit;
        outfit.worn = {item};
        return fitting.is_done(
            style, outfit, cast,
            [&] {
                scene::SpawnedCreatureModels wanted;
                if (!has.contains(item)) {
                    wanted.held[item];
                }
                return wanted;
            },
            [&](std::uint8_t player_style, const scene::SpawnedCreatureModels& brought) {
                for (const auto& held : brought.held) {
                    taken.emplace_back(player_style, held.first);
                    has.insert(held.first);
                }
            });
    }
    void wait_for(std::uint8_t style, std::uint16_t item) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!is_done(style, item)) {
            REQUIRE(std::chrono::steady_clock::now() < deadline);
            std::this_thread::yield();
        }
    }
};

} // namespace

TEST_CASE("an outfit is done at once if the scene has its models, and else once another thread has loaded them") {
    Wardrobe wardrobe;
    wardrobe.has = {1};
    CHECK(wardrobe.is_done(0, 1));
    CHECK(!wardrobe.is_done(0, 2));
    wardrobe.wait_for(0, 2);
    CHECK(wardrobe.is_done(0, 2));
    CHECK(wardrobe.taken == std::vector<std::pair<int, std::size_t>>{{0, 2}});
}

TEST_CASE("an outfit that the player changes its mind about is loaded for its own stance, and the next one after it") {
    Wardrobe wardrobe;
    wardrobe.has = {1};
    CHECK(!wardrobe.is_done(3, 2));
    CHECK(!wardrobe.is_done(5, 4));
    wardrobe.wait_for(5, 4);
    CHECK(wardrobe.taken == std::vector<std::pair<int, std::size_t>>{{3, 2}, {5, 4}});
    CHECK(wardrobe.is_done(0, 1));
}
