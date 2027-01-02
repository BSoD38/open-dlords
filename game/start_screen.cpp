#include "start_screen.h"

#include "engine/assets/install.h"
#include "engine/formats/io.h"
#include "engine/platform/overlay.h"
#include "engine/platform/window.h"
#include "engine/render/targets.h"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <string_view>
#include <system_error>

using namespace odl;

namespace {

constexpr VkExtent2D window_size{760, 380};
constexpr float font_size = 18.0F;
constexpr ImVec4 problem_colour{1.0F, 0.5F, 0.4F, 1.0F};
constexpr std::array<const char*, data::game_version_count> titles{"Collector's Edition (1.5C)", "Steam Edition"};

// The `code` of an SDL_EVENT_USER about a folder dialog. `data1` is the number of the version, `data2` a text to free.
enum DialogEvent : Sint32 { FolderChosen, NoDialog };

struct Row {
    std::array<char, 4096> typed{};
    std::string problem;

    void type(std::string_view text) {
        typed.fill('\0');
        std::ranges::copy(text.substr(0, typed.size() - 1), typed.begin());
    }
};

// SDL may call this on another thread, and after the start screen has closed.
void SDLCALL send_chosen_folder(void* version, const char* const* folders, int) {
    if (folders != nullptr && *folders == nullptr) {
        return;
    }
    SDL_Event event{};
    event.type = SDL_EVENT_USER;
    event.user.code = folders != nullptr ? FolderChosen : NoDialog;
    event.user.data1 = version;
    event.user.data2 = SDL_strdup(folders != nullptr ? *folders : SDL_GetError());
    if (!SDL_PushEvent(&event)) {
        SDL_free(event.user.data2);
    }
}

} // namespace

std::string problem_with(const std::filesystem::path& folder, data::GameVersion version) {
    try {
        if (!std::filesystem::is_directory(folder)) {
            return "There is no such folder.";
        }
        const assets::Install install(folder, {});
        const bool is_steam_version = install.is_steam_version();
        if (!is_steam_version && !install.find("dlords.exe")) {
            return "Dungeon Lords is not installed in this folder.";
        }
        if (is_steam_version != (version == data::GameVersion::Steam)) {
            return is_steam_version ? "This is the Steam Edition." : "This is the Collector's Edition.";
        }
        return {};
    } catch (const std::filesystem::filesystem_error& error) {
        return "This folder cannot be read: " + error.code().message();
    }
}

bool can_play(const data::Games& games) {
    for (std::size_t i = 0; i < data::game_version_count; ++i) {
        const auto version = static_cast<data::GameVersion>(i);
        const auto& folder = games.folders[i];
        if (folder.empty() ? version == games.main : !problem_with(folder, version).empty()) {
            return false;
        }
    }
    return true;
}

void show_start_screen(const render::DeviceOptions& device_options, data::Games games,
                       const std::function<void(const data::Games&)>& load) {
    const platform::Window window("open-dlords", window_size);
    const render::Device device(platform::for_window(device_options, window));
    render::WindowTarget target(device, window.pixels());
    platform::Overlay overlay(window.handle, device, target.render_pass());

    std::array<Row, data::game_version_count> rows;
    bool is_ready = false;
    std::string error;
    const auto check = [&] {
        for (std::size_t i = 0; i < rows.size(); ++i) {
            games.folders[i] = formats::path_of(rows[i].typed.data());
            rows[i].problem =
                games.folders[i].empty() ? "" : problem_with(games.folders[i], static_cast<data::GameVersion>(i));
        }
        is_ready = can_play(games);
    };
    // With one game, that game is the main one.
    const auto check_folder_of = [&](std::size_t i) {
        error.clear();
        check();
        const auto other = 1 - i;
        if (!games.folders[i].empty() && rows[i].problem.empty() &&
            (games.folders[other].empty() || !rows[other].problem.empty())) {
            games.main = static_cast<data::GameVersion>(i);
            check();
        }
    };
    for (std::size_t i = 0; i < rows.size(); ++i) {
        rows[i].type(formats::text_of(games.folders[i]));
    }
    check();

    bool loads = false;
    while (true) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            overlay.handle(event);
            if (event.type == SDL_EVENT_QUIT) {
                return;
            }
            if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
                target.resize(window.pixels());
            }
            if (event.type == SDL_EVENT_USER) {
                const auto* text = static_cast<const char*>(event.user.data2);
                if (event.user.code == FolderChosen) {
                    const auto i = reinterpret_cast<std::uintptr_t>(event.user.data1);
                    rows[i].type(text);
                    check_folder_of(i);
                } else {
                    error = "The dialog does not open, so type the folder instead. " + std::string(text);
                }
                SDL_free(event.user.data2);
            }
        }

        overlay.begin_frame();
        ImGui::PushFont(nullptr, font_size);
        ImGui::SetNextWindowPos({0.0F, 0.0F});
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::Begin("start", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
        ImGui::BeginDisabled(loads);
        ImGui::TextWrapped("Choose where Dungeon Lords is installed. One version is enough. If you have both, the main "
                           "game is the one you play, and it can use parts of the other one.");
        for (std::size_t i = 0; i < rows.size(); ++i) {
            auto& row = rows[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::SeparatorText(titles[i]);
            constexpr float button_width = 100.0F;
            ImGui::SetNextItemWidth(-button_width - ImGui::GetStyle().ItemSpacing.x);
            if (ImGui::InputTextWithHint("##folder", "the folder of the game", row.typed.data(), row.typed.size())) {
                check_folder_of(i);
            }
            ImGui::SameLine();
            if (ImGui::Button("Browse...", {button_width, 0.0F})) {
                const bool has_folder = !games.folders[i].empty() && row.problem.empty();
                SDL_ShowOpenFolderDialog(send_chosen_folder, reinterpret_cast<void*>(std::uintptr_t{i}), window.handle,
                                         has_folder ? row.typed.data() : nullptr, false);
            }
            const auto version = static_cast<data::GameVersion>(i);
            if (ImGui::RadioButton("Main game", games.main == version)) {
                games.main = version;
                check();
            }
            if (!row.problem.empty()) {
                ImGui::SameLine();
                ImGui::TextColored(problem_colour, "%s", row.problem.c_str());
            }
            ImGui::PopID();
        }
        ImGui::Separator();
        ImGui::BeginDisabled(!is_ready);
        const bool starts = ImGui::Button("Play");
        ImGui::EndDisabled();
        ImGui::SameLine();
        const bool quits = ImGui::Button("Quit");
        ImGui::EndDisabled();
        if (loads) {
            ImGui::TextUnformatted("Loading. The first start takes longer.");
        } else if (!error.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, problem_colour);
            ImGui::TextWrapped("%s", error.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::End();
        ImGui::PopFont();

        if (!target.render([&](VkCommandBuffer commands, VkExtent2D) { overlay.draw(commands); },
                           {0.0F, 0.0F, 0.0F, 1.0F})) {
            SDL_Delay(20);
        }
        if (quits) {
            return;
        }
        if (loads) {
            try {
                load(games);
                return;
            } catch (const std::exception& failure) {
                error = std::string("The game cannot be loaded. ") + failure.what();
            }
        }
        // The game loads after the next frame, which tells the player so.
        loads = starts;
    }
}
