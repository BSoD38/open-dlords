#include "surrounding_sounds.h"

#include "engine/simulation/collision.h"
#include "engine/terrain/day.h"

#include <algorithm>
#include <utility>

using namespace odl;

namespace {

using formats::Vec3;
using simulation::Liquid;

constexpr std::int32_t glow_loop = 18;
constexpr std::int32_t flying_emitter_loop = 31;

enum class LoopOf : std::uint8_t { Prop, Hand, Weapon, Effect, Liquid };

std::uint64_t key_of(LoopOf what, std::uint32_t number, std::uint8_t part = 0, std::uint8_t kind = 0) {
    return std::uint64_t{static_cast<std::uint8_t>(what)} << 48 | std::uint64_t{part} << 40 |
           std::uint64_t{kind} << 32 | number;
}

audio::Place object_sound_place(const Vec3& position) { return {position, 5120, 98304}; }

std::optional<Vec3> position_of(std::uint32_t creature, const simulation::Simulation& simulation) {
    if (creature == level::player_number) {
        return simulation.player()->movement.feet();
    }
    const auto actors = simulation.actors();
    const auto actor = std::ranges::find(actors, creature, [](const auto& one) { return one.creature.number; });
    return actor != actors.end() ? std::optional(actor->life.position()) : std::nullopt;
}

rules::LiquidSounds::Within liquid_of(const Play& play) {
    using Within = rules::LiquidSounds::Within;
    // The sounds go on while the player is no higher than this over the surface.
    constexpr float reach = 1512;
    const auto& movement = play.player().movement;
    const auto& paths = play.simulation().paths();
    const auto& feet = movement.feet();
    auto liquid = paths.liquid_at(feet);
    if (liquid == Liquid::None) {
        const auto ground = simulation::ground_below(paths, feet, 0);
        liquid = ground ? paths.liquid_at({feet.x, std::max(*ground + 1, feet.y - reach), feet.z}) : Liquid::None;
    }
    switch (liquid) {
    case Liquid::None: return Within::Nothing;
    case Liquid::Lava: return Within::Lava;
    case Liquid::Water: break;
    }
    const bool is_under = paths.liquid_at({feet.x, feet.y + movement.body().height, feet.z}) == Liquid::Water;
    return is_under ? Within::DeepWater : Within::Water;
}

} // namespace

std::vector<StatedLoop> nearby_loops(const Play& play) {
    std::vector<StatedLoop> loops;
    const auto& simulation = play.simulation();
    const auto& player = play.player().movement.feet();
    for (const auto& sound : play.prop_sounds()) {
        if (length(sound.position - player) < sound.range) {
            loops.push_back({key_of(LoopOf::Prop, sound.object), sound.number,
                             {sound.position + Vec3{0, sound.height, 0}, 1024, 2 * sound.range}});
        }
    }
    for (const auto& glow : simulation.hand_emitters()) {
        if (const auto position = glow.silent ? std::nullopt : position_of(glow.creature, simulation)) {
            loops.push_back(
                {key_of(LoopOf::Hand, glow.creature, glow.socket, glow.emitter), glow_loop,
                 object_sound_place(*position)});
        }
    }
    if (play.character().status_effects.enchantment.spell != 0) {
        loops.push_back({key_of(LoopOf::Weapon, 0), glow_loop, object_sound_place(player)});
    }
    if (play.effects() != nullptr) {
        for (const auto& effect : play.effects()->launched()) {
            if (effect.kind.number == 32 || effect.kind.number == 42) {
                loops.push_back(
                    {key_of(LoopOf::Effect, effect.id), flying_emitter_loop, object_sound_place(effect.position)});
            }
        }
    }
    return loops;
}

// shortcut: the time spell's loop, cue 15, and the slower rate of every other sound under it are left out; add both
// once the engine has that spell.
void SurroundingSounds::advance(float seconds, const Play& play, const FindSound& find, audio::Mixer& mixer) {
    auto stated = nearby_loops(play);
    const auto& movement = play.player().movement;
    const auto place = object_sound_place(movement.feet());
    const bool levitates = play.character().status_effects.has(data::Status::Levitates);
    const auto heard = liquid_sounds_.advance({liquid_of(play), play.level() != nullptr, play.character().is_female,
                                               movement.landed_in_liquid() && !levitates});
    if (heard.loop) {
        stated.push_back({key_of(LoopOf::Liquid, 0), *heard.loop, place});
    }
    for (const auto number : {heard.splash, heard.gasp}) {
        if (const auto* sound = number ? find(*number) : nullptr) {
            mixer.play(*sound, audio::Bus::Effects, place);
        }
    }
    std::vector<audio::Mixer::Loop> loops;
    for (const auto& loop : stated) {
        if (const auto* sound = find(loop.number)) {
            loops.push_back({loop.key, sound, audio::Bus::Effects, loop.place});
        }
    }
    mixer.set_loops(std::move(loops));
    play_ambience(seconds, play, find, mixer);
}

void SurroundingSounds::play_ambience(float seconds, const Play& play, const FindSound& find, audio::Mixer& mixer) {
    const auto view = play.camera().position();
    std::array<bool, rules::Ambience::slots> playing{};
    for (std::size_t slot = 0; slot < ambient_.size(); ++slot) {
        if (const auto& ambient = ambient_.at(slot); ambient && mixer.is_playing(ambient->voice)) {
            mixer.move(ambient->voice, view + ambient->offset);
            playing.at(slot) = true;
        }
    }
    // shortcut: the game also stops it on its rest screen; do so once there is one.
    if (play.under_water()) {
        return;
    }
    rules::Ambience::Surroundings here;
    if (const auto* level = play.level()) {
        here.segment = level->place.value_or(assets::LevelPlace{}).segment;
    } else {
        const auto& feet = play.player().movement.feet();
        here.red_sky = terrain::under_red_sky(feet.x, feet.z);
        here.hour = play.hour();
    }
    for (const auto& [slot, number, offset] : ambience_.advance(seconds, here, playing, random_)) {
        ambient_.at(slot).reset();
        const auto* sound = find(number);
        if (sound == nullptr) {
            continue;
        }
        if (const auto voice = mixer.play(*sound, audio::Bus::Ambient, audio::Place{view + offset, 2048, 65536})) {
            ambient_.at(slot) = Ambient{*voice, offset};
        }
    }
}
