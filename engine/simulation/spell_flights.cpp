#include "engine/simulation/spell_flights.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace odl::simulation {

namespace {

using formats::Vec3;

// Around itself, an effect gives its spell to every creature within `reach`, once it is this old.
struct Area {
    float reach = 0;
    float after = 0;
};

// 1.5C `00522c20`, `00520f50`, `005211c0` and `005231d0`, and for clouds `00527a80`.
std::optional<Area> area_of(std::uint8_t kind) {
    switch (kind) {
    case 22:
    case 33: return Area{2457.6F, 0.0F};
    case 32:
    case 42: return Area{1024.0F, 0.25F};
    case 34: return Area{1536.0F, 0.25F};
    case 117: return Area{3072.0F, 1.0F};
    case 133: return Area{5120.0F, 0.6F};
    default: return std::nullopt;
    }
}

// The age at which an effect that does not fly gives its spell, if that is before its end: rings (1.5C `00521940`)
// and radiance (`00520d70`).
float arrival_age(std::uint8_t kind) {
    if (kind >= 26 && kind <= 29) {
        return 0.25F;
    }
    return kind >= 60 && kind <= 65 ? 1.0F : std::numeric_limits<float>::infinity();
}

constexpr float lightning_strike_delay = 0.35F;

// 1.5C `0041f1d0`, Steam `00421ed0`.
bool is_whole_breath(std::uint16_t spell) {
    constexpr std::array<std::uint16_t, 8> breaths{8, 9, 10, 18, 20, 21, 43, 129};
    return std::ranges::find(breaths, spell) != breaths.end();
}

// Any other damage of a sprite is multiplied by the length of the frame in which the sprite lands. This is that of a
// game at 60 frames a second.
constexpr float sprite_frame_seconds = 1.0F / 60.0F;

// 1.5C `00527bb0`, Steam `00549f00`.
float distance_between(const Vec3& place, float reach, const effects::Body& body) {
    const float beside = std::hypot(body.position.x - place.x, body.position.z - place.z) - body.radius;
    const float over = std::max(place.y - (body.position.y + body.height), body.position.y - (place.y + reach));
    return std::max({beside, over - body.radius * 0.5F, 0.0F});
}

} // namespace

std::optional<std::uint32_t> SpellFlights::launch(const Launch& launch) {
    const effects::EffectKind kind{launch.kind};
    const effects::Bound bound{
        .source = launch.caster, .target = launch.target, .source_socket = launch.socket};
    const auto number = effects_.launch(kind, launch.from, launch.to, bound);
    if (number) {
        flying_.push_back({.number = *number, .launch = launch, .flight = {.effect = effects_.alive().back()}});
        launched_.emplace_back(*number, launch);
    }
    return number;
}

const effects::Flight* SpellFlights::flight(std::uint32_t number) const {
    const auto found = std::ranges::find(flying_, number, &Flying::number);
    return found != flying_.end() ? &found->flight : nullptr;
}

void SpellFlights::remove_finished() {
    std::erase_if(flying_, [](const Flying& flying) { return flying.flight.over; });
}

void SpellFlights::clear() {
    effects_.clear();
    flying_.clear();
    launched_.clear();
    arrivals_.clear();
    touches_.clear();
}

void SpellFlights::touch(const Flying& flying, std::optional<std::uint32_t> caster, std::uint32_t creature,
                         float share, float distance, const Vec3& at) {
    if (creature != caster) {
        touches_.push_back({flying.launch.spell, caster, creature, share, distance, at});
    }
}

void SpellFlights::touch_all_in_range(const Flying& flying, float reach, float seconds, const Vec3& place,
                                      const effects::Surroundings& around) {
    if (!around.creatures) {
        return;
    }
    for (const auto& [number, body] : around.creatures()) {
        if (const float distance = distance_between(place, reach, body); distance < reach) {
            touch(flying, flying.flight.effect.bound.source, number, seconds, distance, place);
        }
    }
}

void SpellFlights::stream(Flying& flying, float seconds, const effects::Obstacle& obstacle,
                          const effects::Surroundings& around) {
    auto& flight = flying.flight;
    const auto stream = effects::stream_of(flight.effect.kind);
    for (const auto& landed : flight.flow.advance(*stream, flight.effect, seconds, random_, obstacle, around)) {
        const float share =
            is_whole_breath(flying.launch.spell) ? stream->interval / stream->seconds : sprite_frame_seconds;
        touch(flying, landed.source, landed.creature, share, 0.0F, landed.at);
    }
    if (flight.flow.is_over(*stream)) {
        effects_.end(flying.number);
        flight.over = true;
    }
}

// 1.5C `0044f740` applies the spell of an effect once the effect has come to its end.
void SpellFlights::advance(float seconds, const effects::Obstacle& obstacle, const effects::Surroundings& around) {
    if (flying_.empty() || !(seconds > 0.0F)) {
        return;
    }
    effects_.advance(seconds, obstacle, {}, around);
    for (auto& flying : flying_) {
        auto& flight = flying.flight;
        if (flight.over) {
            continue;
        }
        const auto alive = std::ranges::find(effects_.alive(), flying.number, &effects::Effect::id);
        const auto ending = std::ranges::find(effects_.endings(), flying.number, &effects::Ending::id);
        const bool ends = ending != effects_.endings().end();
        const float lasted = alive != effects_.alive().end() ? seconds : std::min(seconds, flight.effect.seconds_left);
        if (alive != effects_.alive().end()) {
            flight.effect = *alive;
        } else {
            flight.over = true;
            if (ends) {
                flight.effect.position = ending->at;
                flight.effect.met = ending->met;
            }
        }
        const auto& effect = flight.effect;
        const auto behaviour = effects_.behaviour_of(effect.kind);
        const bool flies = behaviour.speed > 0.0F;
        flying.seconds += seconds;
        if (behaviour.stream) {
            stream(flying, seconds, obstacle, around);
        }
        const auto area = area_of(effect.kind.number);
        if (area && flying.seconds > area->after) {
            touch_all_in_range(flying, area->reach, lasted, flight.flow.cloud_at.value_or(effect.position), around);
        }
        if (behaviour.beam) {
            // As in the game, lightning strikes its target even through a wall.
            const bool strikes = !effects::is_lightning(effect.kind) || flying.seconds > lightning_strike_delay;
            const auto struck = effects::is_lightning(effect.kind) && !effect.met
                                    ? effects::target_of(effect.bound, around)
                                    : effect.met;
            if (strikes && struck) {
                touch(flying, effect.bound.source, *struck, lasted, 0.0F, effect.end);
            }
        }
        const bool arrives = !area && !behaviour.stream && !behaviour.beam && !flying.given &&
                             (ends || (!flies && flying.seconds > arrival_age(effect.kind.number)));
        if (arrives) {
            const bool sent_back = effect.bound.source != flying.launch.caster;
            flying.given = true;
            arrivals_.push_back({flying.launch.spell, effect.bound.source, effect.position,
                                 flies ? effect.met : effect.bound.target,
                                 sent_back ? std::nullopt : flying.launch.target});
        }
    }
}

} // namespace odl::simulation
