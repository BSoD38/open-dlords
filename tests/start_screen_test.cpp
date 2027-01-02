#include "temporary_directory.h"

#include "engine/formats/io.h"
#include "game/start_screen.h"

#include <doctest/doctest.h>

#include <filesystem>

using odl::data::Games;
using odl::data::GameVersion;

TEST_CASE("the folders of the start screen") {
    const TemporaryDirectory root;
    const auto collectors = root.path / "collectors";
    const auto steam = root.path / "steam";
    const auto empty = root.path / "empty";
    for (const auto& folder : {collectors, steam, empty}) {
        std::filesystem::create_directory(folder);
    }
    odl::formats::write_file(collectors / "DLords.EXE", {});
    odl::formats::write_file(steam / "DLSteamEdition.exe", {});

    SUBCASE("have to have the game of their version") {
        CHECK(problem_with(collectors, GameVersion::Collectors).empty());
        CHECK(problem_with(steam, GameVersion::Steam).empty());
        CHECK(problem_with(steam, GameVersion::Collectors) == "This is the Steam Edition.");
        CHECK(problem_with(collectors, GameVersion::Steam) == "This is the Collector's Edition.");
        CHECK(problem_with(empty, GameVersion::Steam) == "Dungeon Lords is not installed in this folder.");
        CHECK(problem_with(root.path / "missing", GameVersion::Steam) == "There is no such folder.");
        CHECK(problem_with(steam / "DLSteamEdition.exe", GameVersion::Steam) == "There is no such folder.");
    }
    SUBCASE("are enough when the main game can be played and the other one is good or left out") {
        CHECK(!can_play({}));
        CHECK(can_play({.main = GameVersion::Collectors, .folders = {collectors, ""}}));
        CHECK(can_play({.main = GameVersion::Steam, .folders = {collectors, steam}}));
        CHECK(!can_play({.main = GameVersion::Steam, .folders = {collectors, ""}}));
        CHECK(!can_play({.main = GameVersion::Collectors, .folders = {collectors, empty}}));
    }
}
