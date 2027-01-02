#include "engine/simulation/casting.h"

#include <algorithm>

namespace odl::simulation {

void Casting::begin(const rules::Cast& cast) {
    coming_.insert(coming_.end(), cast.launches.begin(), cast.launches.end());
    emitters_.insert(emitters_.end(), cast.emitters.begin(), cast.emitters.end());
    steady_seconds_ = cast.steady_seconds;
    // The shot of a magic weapon leaves an earlier cast held.
    if (cast.held_for > 0.0F) {
        held_for_ = duration_ = cast.held_for;
        delay_count_ = 0;
        // No spell that damage can delay launches another one.
        held_spell_ = cast.launches.front().spell;
    }
}

void Casting::update(float seconds) {
    steady_seconds_ -= seconds;
    held_for_ -= seconds;
    std::erase_if(emitters_, [&](rules::HandEmitter& emitter) { return (emitter.until -= seconds) <= 0.0F; });
    std::erase_if(coming_, [&](rules::Launch& launch) {
        launch.after -= seconds;
        if (launch.after > 0.0F || (launch.held && held_for_ > 0.0F)) {
            return false;
        }
        left_.push_back(launch);
        return true;
    });
}

void Casting::stop() {
    coming_.clear();
    held_for_ = 0.0F;
}

std::optional<Casting::Progress> Casting::progress() const {
    return is_held() ? std::optional(Progress{held_spell_, std::max(1.0F - held_for_ / duration_, 0.0F)})
                     : std::nullopt;
}

bool Casting::bears(int damage, int max_hit_points) {
    if (held_for_ > 0.0F) {
        held_for_ += rules::put_off(duration_, damage, max_hit_points, delay_count_++);
        return true;
    }
    return is_steady();
}

} // namespace odl::simulation
