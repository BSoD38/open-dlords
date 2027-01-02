#pragma once

#include "controls.h"
#include "films.h"
#include "key_rows.h"
#include "play.h"
#include "ui_held_item.h"
#include "ui_menu.h"
#include "ui_new_character.h"
#include "ui_options.h"
#include "ui_parts.h"
#include "ui_pointer.h"
#include "ui_sounds.h"
#include "ui_windows.h"

#include "engine/data/save_files.h"
#include "engine/render/sprite_renderer.h"
#include "engine/rules/item_description.h"
#include "engine/rules/spell_description.h"
#include "engine/ui/art.h"
#include "engine/ui/character_page.h"
#include "engine/ui/compass.h"
#include "engine/ui/conversation.h"
#include "engine/ui/conversation_page.h"
#include "engine/ui/custom/breath_meter.h"
#include "engine/ui/gear_page.h"
#include "engine/ui/heraldry_page.h"
#include "engine/ui/item_frame.h"
#include "engine/ui/lock_screen.h"
#include "engine/ui/main_menu.h"
#include "engine/ui/message_bar.h"
#include "engine/ui/message_box.h"
#include "engine/ui/mixture_panel.h"
#include "engine/ui/moon_bridge_page.h"
#include "engine/ui/mouse_page.h"
#include "engine/ui/pack_page.h"
#include "engine/ui/player_frame.h"
#include "engine/ui/quantity_box.h"
#include "engine/ui/quick_keys.h"
#include "engine/ui/remark_box.h"
#include "engine/ui/status_bar.h"
#include "engine/ui/steam_action_bar.h"
#include "engine/ui/steam_bag.h"
#include "engine/ui/steam_cast_bar.h"
#include "engine/ui/steam_classes.h"
#include "engine/ui/steam_combat_text.h"
#include "engine/ui/steam_conversation.h"
#include "engine/ui/steam_equipment.h"
#include "engine/ui/steam_heraldry_window.h"
#include "engine/ui/steam_lock_screen.h"
#include "engine/ui/steam_loot_window.h"
#include "engine/ui/steam_main_menu.h"
#include "engine/ui/steam_message_box.h"
#include "engine/ui/steam_moon_bridge_page.h"
#include "engine/ui/steam_notices.h"
#include "engine/ui/steam_quest_log.h"
#include "engine/ui/steam_spellbook.h"
#include "engine/ui/steam_target_frame.h"
#include "engine/ui/steam_text_panel.h"
#include "engine/ui/text_page.h"

#include <SDL3/SDL.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The entry of `names` for `number`, or the number after a # when there is none.
std::string name_of(const std::map<std::uint32_t, std::string>& names, std::uint32_t number);

// The entries of `names` from `first` on, up to an empty one.
std::vector<std::string> texts_from(const std::map<std::uint32_t, std::string>& names, std::uint32_t first);

// The pointer that a page gets with `event`, from `pointer` at rest before it. Nothing for an event that is not of the
// mouse, and for a press or a turn of the wheel over a window of Dear ImGui.
std::optional<Pointer> pointer_after(Pointer pointer, const SDL_Event& event, bool is_over_plain_window);

// The lines of a description as the frames draw them. They show the texts of `lines`, which have to last.
std::vector<odl::ui::FrameLine> frame_lines(std::span<const odl::rules::DescriptionLine> lines);

// The two lines at the head of Steam's equipment window and of that of the classes and skills: the name, and the level,
// the race and the first class (steam `004ff950`, `00501a00`). `strings` are those of D6STRING.DAT.
std::array<std::string, 2> steam_heading(const odl::data::Character& character,
                                         const std::map<std::uint32_t, std::string>& strings);

// The line that a notice shows. `name` is that of its item or of the thief, `gold` what the player has now, and
// `strings` are those of D6STRING.DAT with the places for their values.
std::string text_of(const odl::simulation::Notice& notice, std::string_view name, std::int32_t gold,
                    const std::map<std::uint32_t, std::string>& strings);

// The text of a line of a conversation, without the name of who says it. `item` is the name of the item that the line
// is about, and `strings` are as for a notice.
std::string text_of(const odl::simulation::NpcScript::Line& line, std::string_view item,
                    const std::map<std::uint32_t, std::string>& strings);

// What the message box says of the saved game in `file` that `error` keeps from loading. `strings` are as above.
std::string text_of(const std::exception& error, const std::filesystem::path& file,
                    const std::map<std::uint32_t, std::string>& strings);

// The player-facing UI: the main menu, character creation, saved games, conversations, quests, the inventory, the
// spells, notices, a corpse's loot, a lock or a trap, hit points, the character page, the message box, and the text
// over NPCs' heads.
// Each is a role of docs/systems/ui/README.md, shown by the part that `ui_skin_of` picks for it. The plain parts are
// drawn with Dear ImGui between `begin_frame` and `draw` of an `odl::platform::Overlay`, the others as sprites
// by `draw`.
// shortcut: nearly every part is a plain one, an English stand-in with nothing of the game's own interface; the UI
// layer of docs/roadmap.md takes their place.
class Ui {
public:
    // Reads the game's names for items, monsters, quests and so on, and the art of the parts that are not plain.
    // `game` and `device` have to outlive this object.
    // `colour_format` is that of the target that `render_pass` draws into.
    Ui(const Game& game, const odl::render::Device& device, VkRenderPass render_pass, odl::data::UiChoice skins = {},
       VkFormat colour_format = VK_FORMAT_R8G8B8A8_UNORM);
    Ui(const Ui&) = delete;
    Ui& operator=(const Ui&) = delete;

    // Where the saved games are. `report` gets why one cannot be read, written or deleted. Without this call there are
    // none.
    void keep_saves_in(std::filesystem::path folder, odl::data::ReportDamagedSave report) {
        saves_folder_ = std::move(folder);
        report_save_ = std::move(report);
    }
    // Opens the main menu, and keeps nothing of the game that was played.
    void open_main_menu();
    // Whether the main menu is open, or a screen that leads back to it. `Play` is then neither advanced nor drawn nor
    // heard, and the next game has not begun yet.
    bool is_in_menu() const { return windows_.is_in_menu(); }
    // What the entries of the main menu do. New Game: opens the window where the player creates a character.
    void create_character();
    // Load Game, with the page `OpenWindows::main_menu_list`. Opens the list of the saved games of all characters,
    // to load one.
    void choose_save(std::size_t page = OpenWindows::list_to_load);
    // Options: opens the page of the settings that the version in play has, or the plain window.
    void open_options();
    void quit() { quits_ = true; }
    // Opens the menu in play. What else is open closes, and a conversation ends.
    void open_menu(Play& play);
    // Writes the quick save of the player. Tells the player when that fails.
    void save_quickly(Play& play) { save(play, {}, {}, take_screenshot(play)); }
    // Writes the one autosave of the character over the last one. Does nothing in the Collector's Edition or for a dead
    // player. Returns false when it fails, which is a notice and holds nothing up.
    bool autosave(Play& play);
    // Whether the player has asked to end the program.
    bool quits() const { return quits_; }
    // Whether the player has asked for the start screen, to choose another main game.
    bool wants_other_main_game() const { return wants_other_main_game_; }
    // Whether the player types a name into a naming box, which needs the text input of SDL.
    bool is_typing_name() const { return menu_.typed || (is_new_character_open() && new_character_->typed); }
    // The file of the saved game that the player has chosen since the last call.
    std::optional<std::filesystem::path> take_chosen_save() { return std::exchange(chosen_save_, std::nullopt); }
    // The films to play now, which the player has asked for, or the end of the game, or a main menu left alone.
    Films take_films() { return std::exchange(films_, {}); }
    // To be called once a saved game is loaded: the window that it was chosen in stays open until then.
    void close_window() { reset_game_ui(); }
    // Opens the message box. Once it has closed, `answered` gets the answer.
    void ask(OpenWindows::Message message, std::function<void(OpenWindows::Answer)> answered = {});
    void tell_not_loaded(const std::filesystem::path& file, const std::exception& error) {
        ask({.text = text_of(error, file, strings_with_places_)});
    }
    void tell_not_saved(const std::filesystem::path& file);
    // The sounds that the interface asks for, which the main loop takes once a frame.
    UiSounds& sounds() { return sounds_; }
    // Returns true when a window consumes the event, so that the game must ignore it. `action` is that of the key that
    // the event presses, from `Controls::action_of`.
    bool handle(const SDL_Event& event, Play& play, Controls::Action action = Controls::Action::None);
    // The key of a quick slot was pressed. In the pack of the Collector's Edition it puts the item under the pointer on
    // the slot. Behind any other page of that edition it does nothing, by its rules nothing in a conversation, and in
    // both versions nothing at a lock, in the menu or while the player types.
    void press_quick_slot(std::size_t slot, Play& play);
    // In ui_mouse_help.cpp. Opens, turns or closes the page of the mouse or the help, or locks the Y axis of the mouse.
    // Returns false when the key of `action` does none of it, as always in a game of Steam.
    bool press_page_key(Controls::Action action);
    // Moves the parts that are animated on by `seconds`. To be called once a frame.
    void advance(float seconds, const Play& play);
    // Lays out the UI for this frame and performs what the player asks for.
    void show(Play& play);
    // Takes the images of the player that the parts show and that are stale, for a screen of `screen` pixels. To be
    // called once a frame, before its render pass.
    void prepare(Play& play, VkExtent2D screen);
    // Draws the parts that are not plain. To be called inside the render pass, after the scene and before the
    // overlay.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const Play& play);
    // Reads the art of the parts that `skins` asks for, in place of those shown now.
    void set_skins(const Game& game, odl::data::UiChoice skins);
    // To be called with the options of the settings at the start and after each change.
    void set_options(const odl::formats::GameOptions& options) { options_ = options; }
    // The same with their keys.
    void set_keys(const decltype(odl::data::Settings::keys)& keys) { keys_ = keys; }
    // `loading` is called before the window for a new character starts its game, which takes a while.
    void set_on_new_game(std::function<void()> loading) { on_new_game_ = std::move(loading); }
    // In ui_cursor.cpp. Where the game puts the cursor as it frees the mouse for what is open, in pixels of a screen of
    // `screen`. Nothing where it leaves the cursor alone.
    std::optional<SDL_FPoint> cursor_place(const Play& play, VkExtent2D screen) const;
    // Whether the icon of what the pointer holds is in the place of the cursor, or the help is open, which has none.
    bool hides_cursor(const Play& play) const;
    // Lays out the debug window that Pause opens, which offers the display, the volumes, the fixes, the rules and the
    // skins of `settings`, the compass, and the cone over the target.
    // Returns the settings that the player has changed there or on a page of the game, if any. The options of
    // `settings` are those of the last `set_options`. `window` is on the display whose modes it lists.
    std::optional<odl::data::Settings> show_settings(const odl::data::Settings& settings, SDL_Window* window);
    // Whether the player holds a thumb of the page of the settings, whose changes go into the file once it is let go.
    bool is_dragging_slider() const;
    // Gives the key that the event presses to the box of the page of the keys, while that asks for one. To be called
    // before anything else gets the event. Returns whether the box has taken it.
    bool bind_pressed_key(const SDL_Event& event);
    // To be played once the settings of the last `show_settings` apply.
    std::optional<VolumeSound> take_volume_sound() { return std::exchange(volume_sound_, std::nullopt); }
    // Whether a window has the mouse. It also has the keyboard, unless it is the window of a corpse's loot, that of a
    // conversation by the rules of Steam, Steam's window of the heraldries or the debug window of the settings.
    bool is_open() const {
        return has_keyboard_focus() || talks_ || searched_ || settings_open_ || is_choosing_heraldry();
    }
    // For `Play::set_behind_page`. A conversation and a lock are not among them.
    bool is_page_open() const {
        return windows_.has_page(steam_version_) || (!steam_version_ && is_heraldry_page_open());
    }
    // Whether the message box stops the whole play, with its clock: 1.5C `0049eed0`, `0049f2d0`, steam `004b76e0`.
    // Behind a question of Steam it goes on as behind a page. The main menu and the screens that load a game stop it
    // too.
    bool is_play_stopped() const {
        return (windows_.box() != nullptr && !is_steam_question()) || is_in_menu() || is_load_screen_open() ||
               (menu_.steam && is_menu_open() && !menu_.steam->state.in_play);
    }

private:
    using Role = odl::data::UiRole;
    using Names = std::map<std::uint32_t, std::string>;

    bool has_keyboard_focus() const {
        return windows_.any() || is_held_by_conversation_ || is_at_lock_ || is_at_moon_bridge_ ||
               windows_.box() != nullptr || is_heraldry_page_open();
    }
    bool is_steam_question() const { return steam_version_ && windows_.box() != nullptr && windows_.box()->asks; }
    std::optional<odl::data::UiSkin> skin_of(Role role) const {
        return ui_skin_of(role, skins_, steam_version_, has_both_versions_);
    }
    bool plain(Role role) const { return skin_of(role) == odl::data::UiSkin::Plain; }
    // Reads the bitmap font that the game has in `slot`, in the colours that the game draws it in, and gives its
    // sheet to the renderer, with the glyphs of the fallback font.
    odl::ui::Font bitmap_font(const Game& game, std::size_t slot);
    // The same for the atlas font that Steam draws with `number`. `with_fallback` is for a font that draws a text
    // of any characters.
    odl::ui::Font atlas_font(const Game& game, std::size_t number, bool with_fallback);
    // Reads a bitmap of the game's interface and gives it to the renderer.
    odl::ui::Texture art(const Game& game, std::string_view file, odl::ui::Transparency transparency);
    odl::ui::Texture texture(const odl::formats::Image& image);
    // The window that is open, when a plain part shows it.
    void show_plain_window(Play& play);
    void show_character_creation(Play& play);
    void show_talk(const Play::Talk& talk, Play& play);
    void show_quest(std::uint32_t quest) const;
    void show_quests();
    void show_items(Play& play);
    void show_spells(Play& play);
    void show_character(Play& play);
    void show_body(const odl::simulation::Actor& body, Play& play);
    void show_text();
    void show_message_box();
    void show_lock(const Play::Lock& lock, Play& play);
    void show_moon_bridge(const odl::rules::MoonBridgeChoice& choice, Play& play);
    // In ui_pages.cpp, for the pages with the game's own art: reads the art that `skins_` asks for, and adds the sprites
    // of the pages that are open, for a screen of `width` by `height` pixels.
    void load_pages(const Game& game);
    void add_pages(const Play& play, float width, float height);
    void load_message_box(const Game& game);
    void add_message_box(float width, float height);
    void press_message_box(float x, float y);
    void load_lock_screen(const Game& game);
    bool is_lock_screen_open(const Play& play) const {
        return play.lock() != nullptr && (lock_screen_ || steam_lock_screen_);
    }
    void add_lock_screen(const Play& play, float width, float height);
    // What the key and the button of a window do. Returns false when that is nothing.
    bool toggle(Role window, std::size_t page, Play& play);
    // Gives the pointer to the page that is on top, at each event of the mouse.
    void use_pointer(const Pointer& pointer, Play& play);
    // Does what a press of the left mouse button at `x`, `y` asks of the lock screen, in pixels of the screen that
    // `draw` last drew on.
    void press_lock_screen(float x, float y, Play& play);
    // In ui_moon_bridge.cpp, for the page of the Moon Bridge.
    void load_moon_bridge_page(const Game& game);
    bool is_moon_bridge_page_open(const Play& play) const {
        return play.moon_bridge() != nullptr && (moon_bridge_page_ || steam_moon_bridge_page_);
    }
    void add_moon_bridge_page(const Play& play, float width, float height);
    void press_moon_bridge_page(float x, float y, Play& play);
    // Steam's icon of an item as its slot shows it while the item is on the pointer.
    std::optional<odl::ui::Region> grey_item_icon(std::int32_t item) const;
    void load_steam_bags(const Game& game);
    void add_steam_bags(const Play& play, float width, float height);
    void describe_steam_bag(const Play& play, float width, float height);
    // Of what the pointer holds.
    std::optional<odl::ui::Region> held_icon(const Play& play) const;
    // Adds what the pointer holds, over all pages.
    void add_held_item(const Play& play, float width, float height);
    // Returns true for an event that the bags or the equipment window take from what is under them.
    bool use_steam_slots(const Pointer& pointer, Play& play);
    // Does what the player asks for with a press over the slots of its pack.
    void perform(const HeldItem::Asked& asked, Play& play);
    // What a right press on the item at `place` of `Character::carried` does.
    void use_pack_item(std::size_t place, Play& play);
    // Steam's equipment window: reads its art and its texts, adds its sprites, does what a press on `spot` asks for,
    // and says what it shows of the player.
    void load_steam_equipment(const Game& game);
    bool is_steam_equipment_open() const {
        return steam_equipment_ && windows_.window() == Role::Character && windows_.page() == OpenWindows::equipment;
    }
    void add_steam_equipment(const Play& play, float width, float height);
    void press_steam_equipment(const odl::ui::SteamEquipment::Spot& spot, Play& play);
    odl::ui::SteamEquipment::State shown_equipment(const Play& play) const;
    // What a lock screen shows of the lock or the trap that the player is at. `wanted_symbols` keeps the symbols to
    // find for it, and has room for `rules::LockAttempt::max_wanted_symbols`.
    odl::ui::LockScreen::Attempt shown_attempt(const Play& play,
                                               std::span<odl::ui::LockScreen::WantedSymbol> wanted_symbols) const;
    // Reads the art and the texts of the character page of the Collector's Edition.
    odl::ui::CharacterPage read_character_page(const Game& game);
    bool is_character_page_open() const { return character_page_ && windows_.window() == Role::Character; }
    void press_character_page(float x, float y, Play& play);
    // What the character page shows of a player.
    odl::ui::CharacterPage::State shown_character(const odl::data::Character& character) const;
    odl::ui::StatusBar read_status_bar(const Game& game);
    // `character` has to outlive it.
    odl::ui::StatusBar::Player shown_status(const odl::data::Character& character) const;
    // By `data::DamageType`, each without and with the gear.
    std::array<odl::ui::CharacterPage::Pair, odl::ui::CharacterPage::resistance_count>
    resistances_of(const odl::data::Character& character) const;
    // The same for Steam's window of the classes and the skills. `describe_steam_classes` adds what it says of what is
    // under the pointer, which goes over the bags.
    void load_steam_classes(const Game& game);
    bool is_steam_classes_open() const {
        return steam_classes_ && windows_.window() == Role::Character &&
               windows_.page() == OpenWindows::classes_and_skills;
    }
    void add_steam_classes(const Play& play, float width, float height);
    void describe_steam_classes(const Play& play, float width, float height);
    void press_steam_classes(float x, float y, Play& play);
    odl::ui::SteamClasses::State shown_classes(const Play& play) const;
    void load_item_icons(const Game& game);
    std::vector<odl::ui::Region> in_one_texture(std::span<const odl::formats::Image> images);
    // An icon by its number in the item table, or the one of an unknown item. Nothing without icons.
    std::optional<odl::ui::Region> icon(std::size_t number) const;
    // The icon of item `item`, the number of an item of the table, or the one that it has when it is worn. Nothing for
    // item 0 and without icons.
    std::optional<odl::ui::Region> item_icon(std::int32_t item, bool worn = false) const;
    // Reads the frames of the texts under the pointer, for the pages that `skins_` shows.
    void load_item_frames(const Game& game);
    // Adds the description of an item that the player carries, in the frame of the version in play. `x` and `y` are
    // those of `ui::ItemFrame::add` or `ui::SteamItemFrame::add`, and the screen is `width` by `height` pixels.
    void add_description(const odl::data::Character& character, const odl::data::Character::Carried& carried, float x,
                         float y, float width, float height);
    // The same for a spell of Steam, at the place that the action bar and the spellbook have for it. Returns false, and
    // adds nothing, for an item that casts no spell.
    bool add_spell_description(const odl::data::Character& character, const odl::data::Character::Carried& carried,
                               odl::rules::SpellDescriptions::On on, float width, float height);

    // In ui_pack.cpp: the pack of the Collector's Edition, with the panels beside it.
    struct PackPages {
        odl::ui::PackPage pack;
        odl::ui::GearPage gear;
        odl::ui::QuantityBox box;
        odl::ui::MixturePanel mixture;
    };
    // What the pack keeps while it is open on one of its tabs.
    struct PackInUse {
        enum class Dragged : std::uint8_t { Nothing, Scroll, Slider };

        std::size_t tab = 0;
        odl::ui::PackScroll scroll;
        // Of the quantity box, or of the mixture.
        odl::ui::AmountSlider slider;
        // The item that the quantity box is open for, by its number in the table.
        std::int32_t quantity_item = 0;
        // The reagents of the mixture, by theirs.
        std::vector<std::int32_t> reagents;
        Dragged dragged = Dragged::Nothing;
    };
    struct ShownPack {
        // What the tab lists, as places in `Character::carried`, and the icon of each.
        std::vector<std::size_t> places;
        std::vector<odl::ui::PackIcon> icons;
        // It shows `icons`.
        odl::ui::PackPage::State state;
    };
    struct ShownGear {
        // What is at each place of the page, as places in `Character::carried`.
        std::array<std::optional<std::size_t>, odl::ui::GearPage::place_count> places;
        odl::ui::GearPage::State state;
    };
    struct ShownMixture {
        // The place of each reagent in `Character::carried`.
        std::vector<std::size_t> places;
        std::vector<odl::ui::PackIcon> icons;
        // Null while the reagents make nothing.
        const odl::data::SpellRecipe* recipe = nullptr;
        odl::ui::MixturePanel::State state;
    };
    void load_pack(const Game& game);
    bool is_pack_open() const { return pack_pages_ && windows_.window() == Role::Inventory; }
    bool is_gear_shown(const Play& play) const;
    bool is_mixture_open() const;
    // Starts anew when the player has opened another tab, and forgets a box whose item is gone.
    void sync_pack(const Play& play);
    odl::ui::PackIcon pack_icon(const odl::data::Character::Carried& carried) const;
    ShownPack shown_pack(const Play& play) const;
    ShownGear shown_gear(const Play& play) const;
    ShownMixture shown_mixture(const Play& play) const;
    odl::ui::QuantityBox::State shown_box(const Play& play, std::size_t place) const;
    // How many the slider goes up to: of the item in the quantity box, or of the mixture.
    int slider_maximum(const Play& play) const;
    void add_pack(const Play& play, float width, float height);
    void use_pack(const Pointer& pointer, Play& play);
    void press_item(std::size_t place, Pointer::Button button, Play& play);
    void close_and_use(std::size_t place, Play& play);
    void press_quantity_box(std::size_t place, Play& play);
    void press_mixture(Play& play);

    // In ui_quick_keys.cpp: the quick keys of the Collector's Edition.
    void load_quick_keys(const Game& game);
    bool has_pack_quick_keys() const;
    odl::ui::QuickKeys::State shown_quick_keys(const Play& play) const;
    // The place in `Character::carried` of the item that the pointer is over on the panel.
    std::optional<std::size_t> quick_key_hover(const Play& play, float width, float height) const;
    // Adds the panel beside the pack, and in play while a spell is ready.
    void add_quick_keys(const Play& play, float width, float height);
    void describe_quick_key(const Play& play, float width, float height);
    void assign_quick_key(std::size_t key, Play& play);

    // In ui_main_menu.cpp: the main menu, and where one game ends and another begins.
    void load_main_menu(const Game& game);
    bool is_main_menu_open() const {
        return (main_menu_ || steam_main_menu_) && windows_.window() == Role::MainMenu;
    }
    void advance_main_menu(float seconds);
    void wait_for_films(float seconds);
    void add_main_menu(float width, float height);
    void press_main_menu(float x, float y);
    // Opens what the menu has closed for. Once the player is back, the menu of the Collector's Edition begins anew.
    void apply_main_menu_choice();
    void show_plain_main_menu();
    // The window for a new character begins its game with this, in every skin.
    void begin_new_game(const odl::rules::Choice& choice, Play& play);
    // Closes every window and clears what the parts keep of a game: to be called as one ends, begins or is loaded.
    void reset_game_ui();

    // In ui_menu.cpp: the menu in play, and the screens that load a game.
    void load_menu(const Game& game);
    void read_load_screen(const Game& game);
    bool is_menu_open() const {
        return windows_.window() == Role::SavedGames && (menu_.steam || menu_.collectors);
    }
    // The screen of the Collector's Edition, in place of its menu or of Steam's.
    bool is_load_screen_open() const {
        return menu_.load_screen && windows_.window() == Role::SavedGames &&
               windows_.page() != OpenWindows::menu_in_play;
    }
    // Returns false and reports the failure when `work` throws.
    bool attempt(const std::function<void()>& work) const;
    void read_saves();
    std::optional<odl::formats::Image> take_screenshot(Play& play);
    // Saves the game in `slot`, whose character becomes the player's. Returns false when it cannot, and tells the
    // player, for an autosave without the message box.
    bool save(Play& play, odl::data::SaveSlot slot, std::string name,
              const std::optional<odl::formats::Image>& screenshot);
    void list_slots(std::string_view character_id);
    // `save` in a slot, with its picture under the number of `picture`.
    odl::ui::SaveSlots::SavedGame to_saved_slot(const odl::data::SaveSummary& save, odl::ui::Texture& picture);
    // Lists the saved games of the page that the load screen is on, and chooses the first.
    void list_page();
    void use_load_screen(const Pointer& pointer);
    odl::data::SaveSlot chosen_slot(const Play& play) const;
    void add_menu(float width, float height);
    // Does `does` when the player says YES.
    void ask_in_menu(std::string text, std::function<void()> does);
    void ask_to_quit(Play& play);
    void use_menu(const Pointer& pointer, Play& play);
    void list_rows();
    void show_preview();
    // What the pointer is over in Steam's menu, and nothing while a question is open.
    std::optional<odl::ui::SteamGameMenu::Press> menu_hover() const;
    void use_steam_menu(const Pointer& pointer, Play& play);
    // The question with the number `string` about the chosen saved game.
    std::string chosen_save_text(std::uint32_t string) const;
    void save_new_file(Play& play);
    void delete_chosen_save();
    // Returns true for an event of the keyboard that the menu takes.
    bool use_menu_key(const SDL_Event& event, Play& play);
    void close_name_box(odl::ui::TypedName::Answer answer, Play& play);
    void show_saves(Play& play);
    void list_saves();

    // In ui_mouse_help.cpp: the two pages of the Collector's Edition without skins, the settings of the mouse and the
    // help.
    void load_mouse_page(const Game& game);
    void open_mouse_page();
    // Once the page of the mouse has closed, has its values in `options_`.
    void take_mouse_settings();
    void toggle_mouse_y_lock();
    void open_help();
    void turn_help_page(bool forward);
    void use_collectors_page(const Pointer& pointer);
    void add_collectors_page(float width, float height);

    // In ui_new_character.cpp: the screen where the player makes a new character. Its art is read as it first opens.
    void load_new_character(const Game& game);
    NewCharacter::Steam read_steam_new_character(const Game& game);
    odl::ui::NewCharacterPages read_new_character_pages(const Game& game);
    bool is_new_character_open() const { return new_character_ && windows_.window() == Role::NewCharacter; }
    void begin_new_hero();
    // The first step of the Collector's Edition: the hero that was made last, or the race and the class that were
    // chosen last. Does nothing on Steam's screen.
    void show_last_hero();
    bool is_hero_finished() const;
    // `hero` has to outlive it.
    odl::ui::NewCharacterPages::State shown_new_character(const odl::data::Character& hero) const;
    odl::ui::SteamNewCharacter::State shown_steam_new_character() const;
    // The hero of the Collector's Edition as it is in the present step.
    odl::data::Character new_hero() const;
    // Draws the backdrop and the hero, and adds the sprites that go over them.
    void draw_new_character(VkCommandBuffer commands, VkExtent2D extent);
    void press_new_character(float x, float y, Play& play);
    void press_steam_new_character(float x, float y, Play& play);
    void press_new_character_button(std::size_t button, Play& play);
    // Opens a step of the Collector's Edition.
    void go_to_step(odl::ui::NewCharacterPages::Step step);
    // Of the Collector's Edition.
    void raise_new_hero(const odl::ui::CharacterPage::Spot& raised);
    void clear_purchases();
    void choose_figure(std::uint8_t race, bool is_female);
    // Goes `step` further in a row of `ui::SteamNewCharacter::Look`, and round at its ends.
    void change_look(std::size_t row, int step);
    void open_name_entry();
    // Ends the typing. Returns false, and goes on with it, while there is no name.
    bool take_typed_name();
    // Returns true for an event of the keyboard that the screen takes.
    bool use_new_character_key(const SDL_Event& event);
    void play_new_hero(Play& play);

    // In ui_options.cpp: the page of the settings and that of the keys. Their art is read as one of them first opens.
    void load_settings_page(const Game& game);
    SettingsPage::Collectors read_settings_page(const Game& game);
    SettingsPage::Steam read_steam_settings_page(const Game& game);
    bool is_settings_page_open() const { return settings_page_ && windows_.window() == Role::Options; }
    // Has the page show `options_`, and offer the sizes of the display with `present`, that of the screen.
    void sync_settings_page(const ScreenSize& present, SDL_Window* window);
    void fill_settings_page();
    // Has the page show `keys_`.
    void fill_keys_page();
    std::string shown_command(const KeyCommand& command) const;
    // Of the page that is open of the two.
    void add_settings_page(float width, float height);
    void use_settings_page(const Pointer& pointer);
    void use_keys_page(const Pointer& pointer);
    // `Button` is that of either version.
    template <typename Button>
    void press_options_button(Button button);
    void set_defaults();
    void bind(const odl::ui::KeyField& field, const std::string& key);

    // In ui_action_bar.cpp: the action bar of Steam.
    void load_action_bar(const Game& game);
    // Only while the pointer is shown: without a window the mouse turns the player.
    bool action_bar_answers() const {
        return steam_action_bar_ && is_open() && !is_page_open() && !is_at_lock_ && !is_at_moon_bridge_ &&
               !is_held_by_conversation_;
    }
    odl::ui::SteamActionBar::State shown_action_bar(const Play& play) const;
    void add_action_bar(const Play& play, float width, float height);
    void describe_action_bar(const Play& play, float width, float height);
    // Returns true for an event that the bar takes from what is under it.
    bool use_action_bar(const Pointer& pointer, Play& play);
    bool use_bar_slot(const Pointer& pointer, std::size_t slot, Play& play);
    // The place in `Character::carried` of what the pointer holds, when it fits a quick slot.
    std::optional<std::size_t> held_quick_slot_item(const Play& play) const;

    // In ui_talk.cpp: the window of a conversation with what was said, and the box for what a character says in
    // passing.
    void load_talk(const Game& game);
    bool is_conversation_open(const Play& play) const {
        return play.talk() != nullptr && (conversation_page_ || steam_conversation_);
    }
    // To be called in each frame. By the rules of Steam a conversation closes the windows as it begins and as it ends.
    void sync_conversation(const Play& play);
    odl::ui::Conversation shown_talk(const Play& play) const;
    std::vector<odl::ui::SaidLine> shown_lines(const Play& play) const;
    std::optional<odl::ui::TalkSpot> conversation_hover(const odl::ui::Conversation& shown, float x, float y,
                                                        float width, float height) const;
    void add_talk(const Play& play, float width, float height);
    // Returns true for an event that the window takes from what is under it.
    bool use_conversation(const Pointer& pointer, Play& play);
    void press_conversation_key(Controls::Action action, Play& play);
    // Whether a window does not open because of the conversation, which ends in its place by the rules of Steam.
    bool talk_keeps_shut(Role window, std::size_t page, Play& play) const;
    void load_remark_box(const Game& game);
    void add_remark_box(const Play& play, float width, float height);

    // In ui_heraldry.cpp: the choice of a heraldry, in the skin of the conversation that it comes from.
    void load_heraldries(const Game& game);
    // To be called in each frame.
    void sync_heraldries(const Play& play);
    // A page hides the choice, which goes on after it.
    bool is_choosing_heraldry() const {
        return !offered_heraldries_.empty() && !windows_.has_page_below_box(steam_version_) && !is_text_page_open();
    }
    // Whether the choice is in place of the conversation, and has the keys: in every part but Steam's.
    bool is_heraldry_page_open() const { return is_choosing_heraldry() && !steam_heraldry_window_; }
    void add_heraldries(float width, float height);
    // Returns true for an event that the page or the window takes from what is under it.
    bool press_heraldries(const Pointer& pointer, Play& play);
    void take_heraldry(std::uint8_t number, Play& play);
    // The plain list.
    void show_heraldries(Play& play);
    // The name of a heraldry and what it does, line by line.
    std::vector<std::string> about_heraldry(std::uint32_t heraldry) const;

    // In ui_loot.cpp: Steam's window of a body that the player searches.
    void load_loot_window(const Game& game);
    bool is_loot_window_open(const Play& play) const { return steam_loot_window_ && play.searched() != nullptr; }
    odl::ui::SteamLootWindow::State shown_loot(const Play& play) const;
    void add_loot_window(const Play& play, float width, float height);
    // Returns true for an event that the window takes from what is under it.
    bool press_loot_window(const Pointer& pointer, Play& play);
    // `ui::SteamBags::pressed` for the bags that are open, and nothing where the window of a body lies over them.
    std::optional<odl::ui::SteamBags::Press> pressed_bag(const Play& play, float x, float y, float width,
                                                         float height) const;

    // In ui_spellbook.cpp: Steam's spellbook.
    struct ShownSpellbook {
        odl::ui::SteamSpellbook::State state;
        // The place in `Character::carried` of each of its spells that the player knows.
        std::array<std::size_t, odl::ui::SteamSpellbook::spell_count> places{};
    };
    void load_steam_spellbook(const Game& game);
    bool is_steam_spellbook_open() const { return steam_spellbook_ && windows_.window() == Role::Spells; }
    // As the book opens, it goes on from a school that the player has no level in.
    void leave_empty_school(const Play& play);
    ShownSpellbook shown_spellbook(const Play& play) const;
    // What the pointer is over, and nothing where a bag lies over the book.
    std::optional<odl::ui::SteamSpellbook::Spot> spellbook_hover(const Play& play,
                                                                 const odl::ui::SteamSpellbook::State& state,
                                                                 float width, float height) const;
    void add_steam_spellbook(const Play& play, float width, float height);
    void describe_steam_spellbook(const Play& play, float width, float height);
    // `is_empty_handed` says that the pointer held nothing before the press.
    void press_steam_spellbook(const Pointer& pointer, bool is_empty_handed, Play& play);

    // In ui_target.cpp: Steam's frame of whom the player speaks to, or else has as its target.
    void load_target_frame(const Game& game);
    // Null for nobody.
    const odl::simulation::Actor* target_frame_actor(const Play& play) const;
    void take_target_portrait(Play& play);
    void add_target_frame(const Play& play, float width, float height);

    // In ui_hits.cpp: what shows the hits, the name of what the use key takes, and in Steam why an ability cannot be
    // used.
    void load_hits(const Game& game);
    void advance_hits(float seconds);
    void tell_hits(Play& play);
    void tell_why_not(odl::rules::Refusal refusal);
    void add_hits(const Play& play, float width, float height);
    std::string name_of_creature(std::uint16_t kind) const;
    // An NPC that looks like a chest has the name of one.
    static bool is_chest(const odl::simulation::Actor& actor);
    std::string name_of_actor(const odl::simulation::Actor& actor) const;
    // An item on the ground as its description has it.
    odl::data::Character::Carried as_carried(const odl::simulation::GroundItems::Item& lying) const;
    struct InteractableName {
        // Empty for nothing.
        std::string name{};
        bool is_passage = false;
    };
    InteractableName name_of_interaction_target(const Play& play) const;
    InteractableName name_of_prop(const Play& play, std::uint32_t object, bool is_for_tooltip = false) const;
    std::string name_of_prop_kind(std::size_t kind) const;

    // In ui_tooltip.cpp: Steam's tooltip of what the free pointer is over, in the scene or on the frame of the player.
    void load_tooltip(const Game& game);
    void add_tooltip(const Play& play, float width, float height);
    void describe_mouse_pick(const Play& play, float width, float height);
    void describe_player(const Play& play, float width, float height);

    // Has the part for the notices show `text`, which is of `kind` in Steam. One that `waits` lets the bar of the
    // Collector's Edition finish what it shows.
    void tell(odl::ui::SteamNotices::Kind kind, std::string text, bool waits = false);

    // In ui_quests.cpp: the quest log, a new quest and the text of an item.
    struct QuestTexts {
        // In the Collector's Edition the task is in it, after who gave it and a colon.
        std::string name;
        // Steam's alone, and empty for a quest that no log lists.
        std::string task;
    };
    QuestTexts texts_of_quest(std::uint32_t quest) const;
    // Opens what an NPC or an item that is picked up shows the player.
    void take_texts(Play& play);
    void open_text(OpenWindows::Text text);
    // Closes a text when the game would: as a conversation ends and as the player comes to another segment.
    void close_outdated_text(const Play& play);
    void load_text_page(const Game& game);
    bool is_text_page_open() const {
        return text_page_ && (windows_.text() || windows_.window() == Role::Quests);
    }
    bool is_item_text_open() const {
        return windows_.text() && windows_.text()->of == OpenWindows::Text::Of::Item;
    }
    std::vector<std::string> page_texts() const;
    void add_text_page(float width, float height);
    void use_text_page(const Pointer& pointer);
    // Steam's panel and its quest log.
    void load_steam_quests(const Game& game);
    // Steam `00453d80`: not over the choice of a heraldry.
    bool is_steam_text_panel_open() const { return steam_text_panel_ && windows_.text() && !is_choosing_heraldry(); }
    void add_steam_text_panel(float width, float height);
    // Returns true for a press that the panel takes from what is under it.
    bool press_steam_text_panel(const Pointer& pointer);
    bool is_steam_quest_log_open() const { return steam_quest_log_ && windows_.window() == Role::Quests; }
    // `names` and `task` keep what the log shows of the quests.
    odl::ui::SteamQuestLog::State shown_quests(std::vector<std::string>& names, std::string& task) const;
    void add_steam_quest_log(float width, float height);
    void press_steam_quest_log(float x, float y);

    void show_notices() const;
    void show_overhead_texts(const Play& play) const;
    // The plain line of the vitals and of the breath, with what is plain of the two.
    void show_vitals(const Play& play) const;

    const Game* game_;
    const odl::data::ItemTable* item_table_;
    const odl::data::CharacterRules* character_rules_;
    const odl::data::SpellTable* spells_;
    const odl::assets::Tables* tables_;
    bool steam_version_;
    // Whether the player has given the folder of the other version too.
    bool has_both_versions_;
    odl::data::UiChoice skins_;
    // UTF-8 names, keyed by their ids in the game's files.
    Names strings_;
    // The same with the places for their numbers, as in "LEVEL: %d".
    Names strings_with_places_;
    Names items_;
    Names monsters_;
    // The text pak, with its markers.
    Names quests_;
    // The same of Steam, for its parts: the Collector's Edition lacks words of theirs and the names of the quests. They
    // are those of the version in play when the player has not given Steam's folder.
    Names steam_strings_;
    Names steam_quests_;
    odl::rules::ItemDescriptions descriptions_;
    odl::rules::SpellDescriptions spell_descriptions_;
    OpenWindows windows_;
    std::filesystem::path saves_folder_;
    odl::data::ReportDamagedSave report_save_ = [](const std::string&) {};
    // The newest first.
    std::vector<odl::data::SaveSummary> saves_;
    Menu menu_;
    bool quits_ = false;
    bool wants_other_main_game_ = false;
    std::optional<std::filesystem::path> chosen_save_;
    std::function<void()> on_new_game_ = [] {};
    // From `create_character` until the new game begins or a saved one is loaded.
    UiSounds sounds_{steam_version_};
    std::minstd_rand random_{std::random_device{}()};
    std::int32_t offered_sound_ = 25;
    bool talks_ = false;
    // By the rules of the Collector's Edition the player stands still in a conversation.
    bool is_held_by_conversation_ = false;
    bool is_steam_conversation_ = false;
    // `Play::Talk::speaker` of the conversation that the scroll is of.
    std::optional<std::size_t> speaker_;
    odl::ui::TopicScroll talk_scroll_;
    // `Creature::number` of the body that the player searches, and the page of its window.
    std::optional<std::uint32_t> searched_;
    std::size_t loot_page_ = 0;
    bool is_at_lock_ = false;
    bool is_at_moon_bridge_ = false;
    bool settings_open_ = false;
    std::size_t lines_shown_ = 0;
    std::array<char, 32> name_{"Adventurer"};
    // With Steam's screen it has a name once the hero is finished.
    odl::rules::Choice choice_;
    // shortcut: the hero that was made last, until the program ends; read it from the file of the heroes once there is
    // one.
    std::optional<odl::rules::Choice> finished_hero_;
    odl::render::SpriteRenderer renderer_;
    // How many textures the renderer has.
    std::uint32_t textures_ = 0;
    // There when the Collector's Edition's part shows the vitals.
    std::optional<odl::ui::StatusBar> status_bar_;
    // There when Steam's part shows the vitals.
    std::optional<odl::ui::PlayerFrame> player_frame_;
    // There when the Collector's Edition's part shows the compass.
    std::optional<odl::ui::Compass> compass_;
    // What the settings have, with what the player has changed on a page of the game since.
    odl::formats::GameOptions options_;
    decltype(odl::data::Settings::keys) keys_ = odl::data::Settings().keys;
    // What an image of the player was last taken of, and for which screen.
    struct PlayerImage {
        std::optional<odl::level::PlayerOutfit> dress;
        VkExtent2D screen{};

        bool is_of(const odl::level::PlayerOutfit& worn, VkExtent2D target_extent) const {
            return dress == worn && screen.width == target_extent.width && screen.height == target_extent.height;
        }
    };
    // Has `image` under the number of `shown`, or under the next free one when that has no size yet.
    void show_image(odl::ui::Texture& shown, const odl::formats::Image& image);
    void take_portrait(Play& play, VkExtent2D screen);
    void take_figure(Play& play, VkExtent2D screen);
    // For the page of the gear or Steam's equipment window, whichever is loaded: what the play draws the player into,
    // made for the size of the screen.
    const odl::render::Device* device_;
    VkRenderPass render_pass_;
    VkFormat colour_format_;
    std::unique_ptr<odl::render::OffscreenTarget> figure_target_;
    PlayerImage figure_;
    // For the portraits of the player frame and of the target frame: what the play draws a creature into, and the image
    // of the frames' texture, which has the mask.
    odl::render::OffscreenTarget portrait_target_;
    // For the pictures of the saved games.
    odl::render::OffscreenTarget screenshots_;
    PlayerImage portrait_;
    odl::formats::Image frame_art_;
    // There when the part of either version shows the message box: a message of Steam has the box of the Collector's
    // Edition too.
    std::optional<odl::ui::MessageBox> message_box_;
    // There when Steam's part shows the message box.
    std::optional<odl::ui::SteamMessageBox> steam_message_box_;
    // There when the Collector's Edition's part shows a lock or a trap, and when Steam's does.
    std::optional<odl::ui::LockScreen> lock_screen_;
    std::optional<odl::ui::SteamLockScreen> steam_lock_screen_;
    // There when the Collector's Edition's part shows the Moon Bridge, and when Steam's does.
    std::optional<odl::ui::MoonBridgePage> moon_bridge_page_;
    std::optional<odl::ui::SteamMoonBridgePage> steam_moon_bridge_page_;
    // There when the Collector's Edition's part shows the character.
    std::optional<odl::ui::CharacterPage> character_page_;
    // The icon of an item for each icon number: in one texture in a game of the Collector's Edition, on the three
    // atlases of the game in one of Steam. Empty when no part shows them.
    std::vector<odl::ui::Region> item_icons_;
    // There in every game of the Collector's Edition.
    std::optional<odl::ui::MousePage> mouse_page_;
    // What the page of the mouse shows. There from its opening until `take_mouse_settings`.
    std::optional<odl::ui::MousePage::State> mouse_settings_;
    // An index into `ui::HelpPage::pages`.
    std::size_t help_page_ = 0;
    // There when the version's own part shows the pack or the character, and in every game of the Collector's Edition.
    std::optional<odl::ui::ItemFrame> item_frame_;
    std::optional<odl::ui::SteamItemFrame> steam_item_frame_;
    // There when Steam's part shows the pack.
    std::optional<odl::ui::SteamBags> steam_bags_;
    // There when Steam's part shows the character.
    std::optional<odl::ui::SteamClasses> steam_classes_;
    std::optional<odl::ui::SteamEquipment> steam_equipment_;
    // The quests that the log lists, by number. There while the log is open.
    std::optional<std::vector<std::uint8_t>> quest_log_;
    // There when the Collector's Edition's part shows the quests.
    std::optional<odl::ui::TextPage> text_page_;
    std::size_t text_scroll_ = 0;
    // There when Steam's part shows the quests.
    std::optional<odl::ui::SteamTextPanel> steam_text_panel_;
    std::optional<odl::ui::SteamQuestLog> steam_quest_log_;
    // The page of that log, which stays from one opening to the next, and an index into `quest_log_`.
    std::size_t quest_page_ = 0;
    std::optional<std::size_t> chosen_quest_;
    // The segment that the player is in, 0 for the overworld.
    std::size_t segment_ = 0;
    HeldItem held_item_;
    // What the plain part tells the player, oldest first.
    struct Notice {
        std::string text;
        float seconds_left = 0;
    };
    std::vector<Notice> notices_;
    // There when Steam's part shows the notices.
    std::optional<odl::ui::SteamNotices> steam_notices_;
    // There when the Collector's Edition's part shows them.
    std::optional<odl::ui::MessageBar> message_bar_;
    // There when Steam's part shows them.
    std::optional<odl::ui::SteamCombatText> steam_combat_text_;
    // Of the last hits: `Play::loads` and the level, which is that of the overworld outside the levels.
    std::pair<std::uint32_t, std::optional<odl::assets::LevelPlace>> hit_scene_;
    // There when the Collector's Edition's part shows a conversation, and when Steam's does.
    std::optional<odl::ui::ConversationPage> conversation_page_;
    std::optional<odl::ui::SteamConversation> steam_conversation_;
    // There when the Collector's Edition's part shows a conversation, and when Steam's does.
    std::optional<odl::ui::HeraldryPage> heraldry_page_;
    std::optional<odl::ui::SteamHeraldryWindow> steam_heraldry_window_;
    // What `Play` offers, and the one that Steam's window takes.
    std::vector<std::uint8_t> offered_heraldries_;
    std::uint8_t chosen_heraldry_ = 0;
    // There when the Collector's Edition's part shows the main menu, and when Steam's does.
    std::optional<odl::ui::MainMenu> main_menu_;
    std::optional<odl::ui::SteamMainMenu> steam_main_menu_;
    // shortcut: what the engine does not have is grey; take it out once there are network games.
    odl::ui::MainMenu::State main_menu_state_{.unavailable = {odl::ui::MainMenuEntry::Multiplayer}};
    odl::ui::SteamMainMenu::State steam_main_menu_state_{
        .unavailable = {odl::ui::MainMenuEntry::Multiplayer, odl::ui::MainMenuEntry::Tutorial}};
    // How long the main menu has been open without a click.
    float idle_seconds_ = 0;
    Films films_;
    // There once the version's own part has shown the making of a new character.
    std::optional<NewCharacter> new_character_;
    // There once the version's own part has shown the settings.
    std::optional<SettingsPage::Either> settings_page_;
    // Which of the two pages was open last.
    bool is_keys_page_last_ = false;
    // What its resolution can be, from the narrowest on, and the index of the present one.
    std::vector<ScreenSize> sizes_;
    std::size_t present_size_ = 0;
    // What the player has chosen on it since the last `show_settings`.
    std::optional<ScreenSize> chosen_size_;
    std::optional<VolumeSound> volume_sound_;
    // There when Steam's part shows a body that the player searches.
    std::optional<odl::ui::SteamLootWindow> steam_loot_window_;
    // There when Steam's part shows the spells.
    std::optional<odl::ui::SteamSpellbook> steam_spellbook_;
    // The item that teaches each spell, by the number of the spell.
    std::map<std::uint16_t, std::int32_t> teaching_items_;
    // They stay from one opening to the next.
    std::size_t spellbook_tab_ = 0;
    std::size_t spellbook_page_ = 0;
    // There when the Collector's Edition's part shows what a character says in passing, and when Steam's does.
    std::optional<odl::ui::RemarkBox> remark_box_;
    std::optional<odl::ui::SteamRemarkBox> steam_remark_box_;
    // There when the Collector's Edition's part shows the pack.
    std::optional<PackPages> pack_pages_;
    PackInUse pack_;
    // The size of the screen that `draw` last drew on, in pixels, and the pointer on it, at rest.
    VkExtent2D drawn_extent_{};
    Pointer pointer_;
    // There in a game of the Collector's Edition, and of no role: a game of Steam has the action bar.
    std::optional<odl::ui::QuickKeys> quick_keys_;
    // By the small icon number of an item record, and after all of them the grey ones.
    std::vector<odl::ui::Region> small_icons_;
    // There when the custom part shows the breath.
    std::optional<odl::ui::custom::BreathMeter> breath_meter_;
    // There in a game of Steam. It is of no role, as the Collector's Edition shows nothing of a cast.
    std::optional<odl::ui::SteamCastBar> steam_cast_bar_;
    // There in a game of Steam, and of no role: the Collector's Edition has neither its art nor a target that lasts.
    std::optional<odl::ui::SteamTargetFrame> steam_target_frame_;
    // Over the head of the same creature. Loaded with the frame.
    odl::ui::SteamTargetName target_name_;
    // What its portrait was taken of.
    struct PortraitOf {
        std::uint32_t creature = 0;
        std::size_t body_type = 0;

        bool operator==(const PortraitOf&) const = default;
    };
    std::optional<PortraitOf> target_portrait_;
    // There in a game of Steam, and of no role: the install of the Collector's Edition does not have its art.
    std::optional<odl::ui::SteamActionBar> steam_action_bar_;
    // Of the name of a passage under the pointer, in a game of Steam.
    odl::ui::Font passage_font_;
    struct UsedSlot {
        std::size_t slot = 0;
        float seconds_left = 0;
    };
    // The quick slot that the pointer used a moment ago.
    std::optional<UsedSlot> used_slot_;
    // A new level has brought a spell since the spellbook was last open.
    bool has_new_spell_ = false;
    std::vector<odl::ui::Sprite> sprites_;
};
