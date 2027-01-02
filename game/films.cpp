#include "films.h"

#include "play.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

using namespace odl;

namespace {

// By `Film`, each of the Collector's Edition and of Steam. Steam has the later ones in three languages, and always
// plays those with an E.
constexpr std::array<std::array<std::string_view, 2>, 7> names{{{"pub_logo.bik", "pub_logo.bik"},
                                                                {"hp_logo.bik", "hp_logo.bik"},
                                                                {"Dlords_into1.bik", "DL_Intro1.bik"},
                                                                {"Dlords_narrative1.bik", "EDlords_narrative1.bik"},
                                                                {"DungeonLordsCredits.bik", "DungeonLordsCredits.bik"},
                                                                {"endgame.bik", "Eendgame.bik"},
                                                                {"", "EDL2012_tutorial.bik"}}};

} // namespace

std::vector<std::filesystem::path> film_files(const Game& game, const std::vector<Film>& films) {
    std::vector<std::filesystem::path> files;
    for (const auto film : films) {
        const auto& versions = names[static_cast<std::size_t>(film)];
        const auto* install = &game.install;
        auto name = versions[install->is_steam_version() ? 1 : 0];
        if (name.empty() && game.other_version) {
            install = &game.other_version->install;
            name = versions[install->is_steam_version() ? 1 : 0];
        }
        if (const auto file = name.empty() ? std::nullopt : install->find("bink_video/" + std::string(name))) {
            files.push_back(*file);
        }
    }
    return files;
}
