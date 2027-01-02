#pragma once

#include "engine/rules/casting.h"

#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace odl::simulation {

// The casts of a creature or a player character, until the last of their spells has left.
class Casting {
public:
    struct Progress {
        std::uint16_t spell = 0;
        // From 0 to 1.
        float done = 0;

        bool operator==(const Progress&) const = default;
    };

    void begin(const rules::Cast& cast);
    void update(float seconds);
    // What has not left yet never does: after a hold or death, and in the Collector's Edition a stagger.
    void stop();
    // The caster, who has `max_hit_points`, takes damage. True when that does not stagger the caster. In the Steam
    // version it can delay the cast.
    bool bears(int damage, int max_hit_points);

    // What left since the last call.
    std::vector<rules::Launch> take_launches() { return std::exchange(left_, {}); }
    // Those that are on the hands of the caster now.
    std::span<const rules::HandEmitter> emitters() const { return emitters_; }
    // Whether something of a cast is still to come.
    bool under_way() const { return !coming_.empty(); }
    // Whether the caster cannot begin another cast, however ready it is to attack.
    bool is_steady() const { return steady_seconds_ > 0.0F; }
    // For how many more seconds the caster `is_steady`. Below 0 when it is not.
    float steady_seconds() const { return steady_seconds_; }
    // Steam: whether damage can still delay the cast. Until then its caster uses nothing else.
    bool is_held() const { return held_for_ > 0.0F; }
    // How far a cast that `is_held` is. Damage sets it back.
    std::optional<Progress> progress() const;

private:
    std::vector<rules::Launch> coming_;
    std::vector<rules::Launch> left_;
    std::vector<rules::HandEmitter> emitters_;
    float steady_seconds_ = 0;
    // How long damage can still delay the last cast, and how long it could at first.
    float held_for_ = 0;
    float duration_ = 0;
    std::uint16_t held_spell_ = 0;
    int delay_count_ = 0;
};

} // namespace odl::simulation
