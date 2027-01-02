#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <string_view>
#include <vector>

namespace odl::rules {

// Chooses the music (docs/systems/audio.md, "Music"). The Collector's Edition has the theme of the main menu alone.
class Music {
public:
    // The seconds of a fade between silence and the full volume. At a lower volume a fade is as much shorter.
    static constexpr float full_fade_seconds = 127.0F / 64.0F;

    // What the music goes by. What has happened did so since the last call.
    struct Moment {
        bool is_in_menu = false;
        std::size_t segment = 0;
        // Differs from that of the last call when a game was loaded or begun.
        std::uint32_t loads = 0;
        // A creature chose what to do to the player.
        bool attacked = false;
        // A creature died.
        bool kill = false;
        bool player_is_dead = false;
        // The player sees a creature that it can fight. Only asked for `is_in_fight()`.
        bool foe_in_sight = false;
        // The track that was started or resumed last has not ended, and has not been silent since a `FadeOut`.
        bool playing = false;
    };
    struct Order {
        enum class What : std::uint8_t {
            // Starts `file` in place of the track that is heard.
            Play,
            // Pauses that track and starts `file`.
            Interrupt,
            // Stops that track and resumes the interrupted one, with a fade in.
            GoBack,
            FadeOut,
            // Stops both.
            Silence,
        };
        What what = What::Silence;
        // In the folder `music`.
        std::string_view file{};

        bool operator==(const Order&) const = default;
    };

    explicit Music(bool steam_version) : steam_version_(steam_version) {}

    std::vector<Order> advance(float seconds, const Moment& now, std::minstd_rand& random);
    // The caller has stopped the music. The next call of `advance` starts a track again.
    void stopped() { fall_silent(); }
    bool is_in_fight() const { return fight_left_ > 0; }
    bool is_steam_version() const { return steam_version_; }

private:
    void order(Order::What what, std::string_view file = {});
    void play(std::size_t track);
    void advance_music(float seconds, std::minstd_rand& random);
    std::size_t next_track(std::minstd_rand& random);
    void update_combat_music(float seconds, const Moment& now, std::minstd_rand& random);
    void start_interlude(std::size_t track);
    void end_interlude();
    void fall_silent();

    bool steam_version_;
    std::vector<Order> orders_;
    bool is_in_menu_ = false;
    std::size_t segment_ = 0;
    std::uint32_t loads_ = 0;
    bool playing_ = false;
    bool is_fading_out_ = false;
    // The last track that `next_track` chose.
    std::optional<std::size_t> last_;
    // The seconds of silence before the next track. Without them it follows at once.
    std::optional<float> pause_;
    // The track of a fight, a victory or a death, and whether another waits for its end.
    std::optional<std::size_t> interlude_;
    bool interrupts_ = false;
    float fight_left_ = 0;
    bool victory_follows_ = false;
    bool player_was_dead_ = false;
};

} // namespace odl::rules
