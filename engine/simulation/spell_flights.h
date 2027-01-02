#pragma once

#include "engine/effects/active_effects.h"
#include "engine/effects/random.h"
#include "engine/effects/stream.h"
#include "engine/formats/vec3.h"

#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace odl::simulation {

// The effects that carry a spell: they fly as `effects::ActiveEffects` and `effects::Flow` have them fly, and this says
// where each spell arrives and whom it touches. The drawn effects copy them (`effects::Bound::flight`). Positions are
// in world units, and creatures go by their numbers.
class SpellFlights {
public:
    struct Launch {
        std::uint8_t kind = 0;
        // The first number of the spell's record.
        std::uint16_t spell = 0;
        std::optional<std::uint32_t> caster{};
        std::optional<std::uint32_t> target{};
        // The socket on the caster's body that a beam or a stream starts from. Without one it starts in front of the
        // caster's chest.
        std::optional<std::uint8_t> socket{};
        formats::Vec3 from;
        formats::Vec3 to;
    };
    // A spell arrives, once: that of a missile where the missile ends, and that of an effect that does not fly where
    // the effect is.
    struct Arrival {
        std::uint16_t spell = 0;
        // The creature that it counts as cast by: once a guard has sent a missile back, the one that guards.
        std::optional<std::uint32_t> caster;
        formats::Vec3 at;
        // The creature that stopped the missile, or the target of an effect that does not fly.
        std::optional<std::uint32_t> on;
        // What it was launched at, unless a guard has sent it back. In the game a missile that the world stopped still
        // has it as its target.
        std::optional<std::uint32_t> launched_at;
    };
    // A beam, a stream, a cloud or another effect that gives a spell for as long as it lasts touches a creature other
    // than the caster.
    struct Touch {
        std::uint16_t spell = 0;
        std::optional<std::uint32_t> caster;
        std::uint32_t creature = 0;
        // What the spell's stream damage is multiplied by: seconds, or for a spell whose damage is that of the whole
        // breath, a share of it.
        float share = 0;
        // From the place of the effect to the creature's body; 0 for a beam or a sprite. The damage of a few spells
        // falls with it.
        float distance = 0;
        formats::Vec3 at;
    };

    explicit SpellFlights(bool steam_version = false) : effects_(effects::ActiveEffects::undrawn(steam_version)) {}

    // Returns the number of the flight. Nothing for a kind that is not implemented, and for a missile or a beam of
    // zero length.
    std::optional<std::uint32_t> launch(const Launch& launch);
    // `obstacle` is what stops a flight besides the creatures: the world and the props.
    void advance(float seconds, const effects::Obstacle& obstacle, const effects::Surroundings& around);
    // Forgets the flights that are over. Until then the drawn effects see where they ended, so this is to be called
    // once for each frame, before the first `advance`.
    void remove_finished();
    void clear();

    // The flights launched since the last call, and what happened since the last call.
    std::vector<std::pair<std::uint32_t, Launch>> take_launched() { return std::exchange(launched_, {}); }
    std::vector<Arrival> take_arrivals() { return std::exchange(arrivals_, {}); }
    std::vector<Touch> take_touches() { return std::exchange(touches_, {}); }
    // Null once it is forgotten.
    const effects::Flight* flight(std::uint32_t number) const;
    bool empty() const { return flying_.empty(); }

private:
    struct Flying {
        std::uint32_t number = 0;
        Launch launch;
        effects::Flight flight;
        float seconds = 0;
        // The spell has arrived.
        bool given = false;
    };

    void touch(const Flying& flying, std::optional<std::uint32_t> caster, std::uint32_t creature, float share,
               float distance, const formats::Vec3& at);
    void touch_all_in_range(const Flying& flying, float reach, float seconds, const formats::Vec3& place,
                            const effects::Surroundings& around);
    void stream(Flying& flying, float seconds, const effects::Obstacle& obstacle, const effects::Surroundings& around);

    effects::ActiveEffects effects_;
    effects::Random random_;
    std::vector<Flying> flying_;
    std::vector<std::pair<std::uint32_t, Launch>> launched_;
    std::vector<Arrival> arrivals_;
    std::vector<Touch> touches_;
};

} // namespace odl::simulation
