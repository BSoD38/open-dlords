#pragma once

#include "play.h"

#include <SDL3/SDL.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>

// What the game shows the player of its state, drawn with Dear ImGui between `begin_frame` and
// `draw` of an `odl::platform::Overlay`: who the new member of the party is, a conversation, the
// quests, what the member carries and has got, what is on a body, its hit points, and what characters say
// over their heads.
// shortcut: stand-ins in English with nothing of the game's own interface; the UI layer of
// docs/roadmap.md takes their place.
class Ui {
public:
    // Reads the names that the game has for things. The game has to outlive it.
    explicit Ui(const Game& game);

    // Asks the player who the member is that a new game starts with.
    void make_a_member() { window_ = Window::NewMember; }
    // True for an event that a window takes, which is then not the game's.
    bool handle(const SDL_Event& event, Play& play);
    // Lays out the frame, and does what the player asks for in it.
    void show(Play& play);
    // Whether a window has the mouse. It has the keys too, unless it shows what is on a body.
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
    // In UTF-8, by their numbers in the game's files.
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
