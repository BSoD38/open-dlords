#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

struct Game;

// The films of the game: docs/systems/ui/main-menu.md#the-films.
enum class Film : std::uint8_t { PublisherLogo, DeveloperLogo, Intro, Story, Credits, End, Tutorial };

// Films that play one after the other.
struct Films {
    std::vector<Film> films{};
    // Otherwise Escape goes on to the next film.
    bool escape_ends_all = false;
};

// Their files, without those that are missing. What the version in play does not have comes from the other one.
std::vector<std::filesystem::path> film_files(const Game& game, const std::vector<Film>& films);
