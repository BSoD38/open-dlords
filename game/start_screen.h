#pragma once

#include "engine/data/settings.h"
#include "engine/render/device.h"

#include <filesystem>
#include <functional>
#include <string>

// Why `folder` cannot be used as the folder of `version`. Empty when it can.
std::string problem_with(const std::filesystem::path& folder, odl::data::GameVersion version);

// Whether the folder of the main game can be used, and that of the other one too unless it is left out.
bool can_play(const odl::data::Games& games);

// Opens a window where the player chooses the folders of the games and which one is the main game, with `games` filled
// in. Calls `load` with the choice while the window shows that the game loads. When `load` throws, the window shows the
// error and the player can choose again.
// Returns once `load` has succeeded, or when the player closes the window.
void show_start_screen(const odl::render::DeviceOptions& device_options, odl::data::Games games,
                       const std::function<void(const odl::data::Games&)>& load);
