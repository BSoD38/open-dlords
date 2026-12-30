#pragma once

#include "play.h"

#include <SDL3/SDL.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// The player-facing UI, drawn with Dear ImGui between `begin_frame` and `draw` of an
// `odl::platform::Overlay`: new member creation, saved games, conversations, quests, the inventory, the spells, recently received
// loot, a corpse's loot, hit points, the character page, and the text over characters' heads.
// shortcut: English stand-ins with nothing of the game's own interface; the UI layer of docs/roadmap.md takes
// their place.
class Ui {
public:
    // Reads the game's names for items, monsters, quests and so on. `game` has to outlive this object.
    explicit Ui(const Game& game);

    struct SavedGame {
        std::filesystem::path file;
        std::string label;
    };

    // Opens the window where the player creates the starting member of a new game, or goes on with one of `saves`.
    void make_a_member(std::vector<SavedGame> saves) { open(Window::NewMember, std::move(saves)); }
    void choose_a_save(std::vector<SavedGame> saves) { open(Window::Saves, std::move(saves)); }
    // The file of the saved game that the player has chosen since the last call.
    std::optional<std::filesystem::path> take_chosen_save() { return std::exchange(chosen_save_, std::nullopt); }
    // Returns true when a window consumes the event, so that the game must ignore it.
    bool handle(const SDL_Event& event, Play& play);
    // Lays out the UI for this frame and performs what the player asks for.
    void show(Play& play);
    // Whether a window has the mouse. It also has the keyboard, unless it is the window of a corpse's loot.
    bool is_open() const { return takes_keys() || searches_; }

private:
    enum class Window { None, NewMember, Saves, Quests, Items, Spells, Character };
    using Names = std::map<std::uint32_t, std::string>;

    bool takes_keys() const { return window_ != Window::None || talks_; }
    void open(Window window, std::vector<SavedGame> saves) {
        window_ = window;
        saves_ = std::move(saves);
    }
    void show_new_member(Play& play);
    void show_saves();
    void list_saves();
    void show_talk(const Play::Talk& talk, Play& play);
    void show_quests(const odl::data::Character& member);
    void show_items(Play& play);
    void show_spells(Play& play);
    void show_character(Play& play);
    void show_body(const odl::simulation::Actor& body, Play& play);
    void show_gains(const Play& play) const;
    void show_asides(const Play& play) const;
    void show_hit_points(const Play& play) const;

    const odl::data::ItemTable* item_table_;
    const odl::data::CharacterRules* character_rules_;
    const odl::data::SpellTable* spells_;
    bool steam_version_;
    // UTF-8 names, keyed by their ids in the game's files.
    Names strings_;
    Names items_;
    Names monsters_;
    Names quests_;
    Window window_ = Window::None;
    std::vector<SavedGame> saves_;
    std::optional<std::filesystem::path> chosen_save_;
    bool talks_ = false;
    bool searches_ = false;
    std::size_t lines_shown_ = 0;
    std::array<char, 32> name_{"Adventurer"};
    odl::rules::Choice choice_;
};
