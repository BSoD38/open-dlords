#include "engine/simulation/animation_sounds.h"

#include "engine/level/gear.h"
#include "engine/simulation/simulation.h"
#include "engine/simulation/walking.h"

#include <algorithm>
#include <cmath>

namespace odl::simulation {

namespace {

using Cue = data::AnimationSoundTable::Cue;
using Layer = model::Playback::Layer;

constexpr double seconds_until_again = 0.2;
constexpr std::uint16_t to_the_other_take = 2;

bool has_two_takes(std::uint16_t sound) { return (sound >= 370 && sound <= 391) || (sound >= 608 && sound <= 613); }

// How many times an animation has reached `seconds` from its start, `played` seconds of it after it started.
double times_reached(double seconds, double played, double duration, std::uint32_t loops) {
    const double times = std::max(0.0, std::floor((played - seconds) / duration) + 1.0);
    return loops == 0 ? times : std::min(times, static_cast<double>(loops));
}

bool reached_by(const Cue& cue, const Layer& layer, double duration, double now, double seconds) {
    const double at = cue.frame / double{data::AnimationSoundTable::frames_per_second};
    const auto times_by = [&](double when) {
        return times_reached(at, (when - layer.started) * double{layer.speed}, duration, layer.loops);
    };
    return at < duration && now >= layer.started && times_by(now) > times_by(now - seconds);
}

bool stands_rigid(const data::StatusEffects& statuses) {
    return statuses.has(data::Condition::Frozen) || statuses.has(data::Condition::InVines);
}

} // namespace

// 1.5C `0046fdd0`, Steam `00485830`.
std::vector<Cue> AnimationSounds::due(const Creature& creature, double now, float seconds, std::minstd_rand& random) {
    std::erase_if(played_, [&](const Played& played) { return now - played.at >= seconds_until_again; });
    std::vector<Cue> cues;
    for (const auto& layer : creature.playback.layers) {
        const auto* animation = layer.sound_track ? creature.animations.find(layer.number) : nullptr;
        if (animation == nullptr) {
            continue;
        }
        for (auto cue : table_->track(creature.body_type, *layer.sound_track, on_terrain_)) {
            const auto is_this = [&](const Played& played) {
                return played.creature == creature.number && played.sound == cue.sound;
            };
            if (!reached_by(cue, layer, double{animation->duration}, now, double{seconds}) ||
                std::ranges::any_of(played_, is_this)) {
                continue;
            }
            played_.push_back({creature.number, cue.sound, now});
            if (has_two_takes(cue.sound) && random_below(random, 2) == 0) {
                cue.sound += to_the_other_take;
            }
            cues.push_back(cue);
        }
    }
    return cues;
}

void Simulation::sound_the_animations(const Actor& actor, float seconds, double now) {
    const auto& life = actor.life;
    const auto* playing = actor.playing();
    if (playing == nullptr || !actor.is_seen() || (!life.dead() && stands_rigid(life.status_effects))) {
        return;
    }
    constexpr std::size_t goblin_mage = 155;
    constexpr std::size_t goblin_with_its_sounds = 20;
    const std::size_t body_type = goblin_mage_footsteps_ && actor.creature.body_type == goblin_mage
                                      ? goblin_with_its_sounds
                                      : actor.creature.body_type;
    play_cues({actor.creature.number, body_type, *playing, actor.animation_set()}, life.position(), seconds, now);
}

void Simulation::sound_the_animations(const PlayerCharacter& player, float seconds, double now) {
    if (player.character != nullptr && !player.dead() && stands_rigid(player.character->status_effects)) {
        return;
    }
    play_cues({level::player_number, player.body_type(), player.playing(), player.animation_set()},
              player.movement.feet(), seconds, now);
}

void Simulation::play_cues(const AnimationSounds::Creature& creature, const formats::Vec3& feet, float seconds,
                           double now) {
    if (!animation_sounds_) {
        return;
    }
    for (const auto& cue : animation_sounds_->due(creature, now, seconds, random_)) {
        start_sound(cue.sound, feet, creature.number);
        if (cue.dust != 0) {
            dust_.push_back({feet, cue.dust > 1});
        }
    }
}

} // namespace odl::simulation
