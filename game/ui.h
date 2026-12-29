#pragma once

#include "play.h"

#include <SDL3/SDL.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>

// The player-facing UI, drawn with Dear ImGui between `begin_frame` and `draw` of an
// `odl::platform::Overlay`: new member creation, conversations, quests, the inventory, recently received
// loot, a corpse's loot, hit points, and the text over characters' heads.
// shortcut: English stand-ins with nothing of the game's own interface; the UI layer of docs/roadmap.md takes
// their place.
class Ui {
public:
    // Reads the game's names for items, monsters, quests and so on. `game` has to outlive this object.
    explicit Ui(const Game& game);

    // Opens the window where the player creates the starting member of a new game.
    void make_a_member() { window_ = Window::NewMember; }
    // Returns true when a window consumes the event, so that the game must ignore it.
    bool handle(const SDL_Event& event, Play& play);
    // Lays out the UI for this frame and performs what the player asks for.
    void show(Play& play);
    // Whether a window has the mouse. It also has the keyboard, unless it is the window of a corpse's loot.
    bool is_open() const { return takes_keys() || searches_; }

private:
    enum class Window { None, NewMember, Quests, Items };
    using Names = std::map<std::uint32_t, std::string>;

    bool takes_keys() const { return window_ != Window::None || talks_; }
    void show_new_member(Play& play);
    void show_talk(const Play::Talk& talk, Play& play);
    void show_quests(const odl::data::Character& member);
    void show_items(const odl::data::Character& member);
    void show_body(const odl::simulation::Actor& body, Play& play);
    void show_gains(const Play& play) const;
    void show_asides(const Play& play) const;
    void show_hit_points(const Play& play) const;

    const odl::data::ItemTable* item_table_;
    // UTF-8 names, keyed by their ids in the game's files.
    Names strings_;
    Names items_;
    Names monsters_;
    Names quests_;
    Window window_ = Window::None;
    bool talks_ = false;
    bool searches_ = false;
    std::size_t lines_shown_ = 0;
    std::array<char, 32> name_{"Adventurer"};
    odl::rules::Choice choice_;
};
