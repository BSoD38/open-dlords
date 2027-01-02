#include "engine/simulation/simulation.h"

#include "engine/rules/dice.h"

#include <algorithm>
#include <array>
#include <limits>

// Who attacks whom, and whom an attack can hit: docs/systems/creature-behaviour.md.
namespace odl::simulation {

namespace {

// Where a creature on the side of the player looks for a target, and how much nearer than its target another has to be
// to take that one's place.
constexpr float max_ally_distance = 10240.0F;
constexpr float nearer_margin = 256.0F;
// The scripts of NPCs that no creature goes for by itself, but one with the last script.
constexpr std::array<std::int32_t, 5> spared_scripts{46, 76, 78, 100, 103};
constexpr std::int32_t merciless_script = 104;


template <typename Number>
bool are_both_of(Number one, Number other, std::array<Number, 2> pair) {
    return std::ranges::find(pair, one) != pair.end() && std::ranges::find(pair, other) != pair.end();
}

// 1.5C `00497710`, Steam `004ace10`.
bool are_never_hostile(const Actor& one, const Actor& other) {
    return are_both_of<std::size_t>(one.creature.body_type, other.creature.body_type, {38, 57}) ||
           are_both_of<std::uint16_t>(one.creature.kind, other.creature.kind, {600, 695});
}

bool has_own_side(const Actor& actor) {
    const auto& disposition = actor.life.disposition();
    return actor.life.behaviour().ally || disposition.insane || disposition.hated;
}

bool is_present(const Actor& actor) { return actor.is_seen() && !actor.life.dead(); }

} // namespace

Actor* Simulation::actor_with(std::uint32_t number) {
    const auto found = std::ranges::find(actors_, number, [](const Actor& actor) { return actor.creature.number; });
    return found != actors_.end() ? &*found : nullptr;
}

bool Simulation::can_creatures_fight() const {
    return std::ranges::any_of(actors_, [](const Actor& actor) {
        return has_own_side(actor) || actor.life.disposition().charmed || actor.life.behaviour().target;
    });
}

bool Simulation::can_target(const Actor& actor, const Actor& other, bool on_player_side) {
    const auto& behaviour = other.life.behaviour();
    if (&actor == &other || !is_present(other) || !other.life.can_be_hurt() || are_never_hostile(actor, other)) {
        return false;
    }
    if (on_player_side) {
        return !behaviour.ally && behaviour.provoked && !other.is_bystander();
    }
    const auto* own_script = actor.life.script();
    const auto* script = other.life.script();
    if (script != nullptr && std::ranges::find(spared_scripts, script->number()) != spared_scripts.end() &&
        !(own_script != nullptr && own_script->number() == merciless_script)) {
        return false;
    }
    return behaviour.ally || (other.life.disposition().hated && rules::below(random_, 2) == 0);
}

// 1.5C `004957e0` and `00494f20`, Steam `004ab0f0` and `004aa800`.
bool Simulation::find_target(Actor& actor, const std::optional<Target>& player) {
    auto& life = actor.life;
    const bool on_player_side = life.behaviour().ally || (life.disposition().insane && rules::below(random_, 2) == 0);
    if (on_player_side && life.target() == level::player_number) {
        life.drop_target();
    }
    float within = on_player_side ? max_ally_distance : std::numeric_limits<float>::infinity();
    if (life.target() == level::player_number && player) {
        within = life.away_from(*player) - nearer_margin;
    } else if (life.behaviour().target) {
        within = std::min(within, life.away_from(actor_with(*life.behaviour().target)->to_target()) - nearer_margin);
    }
    std::optional<std::uint32_t> found;
    const auto consider = [&](const Target& somebody) {
        if (const auto away = life.notices(somebody, within, paths_)) {
            within = *away;
            found = somebody.number;
        }
    };
    if (!on_player_side && player) {
        consider(*player);
    }
    for (const auto& other : actors_) {
        if (can_target(actor, other, on_player_side)) {
            consider(other.to_target());
        }
    }
    if (found) {
        life.set_target(*found);
    }
    return on_player_side;
}

std::optional<Target> Simulation::target_or_candidate(Actor& actor, float seconds,
                                                      const std::optional<Target>& player) {
    auto& life = actor.life;
    const auto& behaviour = life.behaviour();
    if (behaviour.target) {
        const auto* target = actor_with(*behaviour.target);
        if (target == nullptr || !is_present(*target) || are_never_hostile(actor, *target)) {
            life.drop_target();
        }
    }
    if (life.disposition().charmed || (behaviour.ally && actor.creature.kind == rules::blessed_spirit)) {
        life.drop_target();
        return std::nullopt;
    }
    bool spares_player = behaviour.ally;
    if (can_creatures_fight_ && !is_held(actor) && life.is_seeking_target() && life.is_look_due(seconds)) {
        spares_player = find_target(actor, player);
    }
    if (behaviour.target) {
        return actor_with(*behaviour.target)->to_target();
    }
    return spares_player ? std::nullopt : player;
}

// shortcut: two monsters without a side never hit each other, though in the game an attack that has the other in its
// way lands on it; drop the first condition once a fight of several monsters is compared with the original.
bool Simulation::lands_on(const Actor& attacker, const Actor& other, bool sweeps) {
    if (!has_own_side(attacker) && !has_own_side(other) && attacker.life.target() != other.creature.number) {
        return false;
    }
    const auto one = attacker.creature.body_type;
    const auto two = other.creature.body_type;
    if (&attacker == &other || !is_present(other)) {
        return false;
    }
    if (sweeps) {
        return one != two;
    }
    const bool spare_each_other = one == two || are_both_of<std::size_t>(one, two, {38, 57}) ||
                                  are_both_of<std::size_t>(one, two, {20, 31});
    return other.life.disposition().hated || !spare_each_other;
}

bool Simulation::can_hurt_player(const Actor& actor) const {
    return combat_rules_ && player_ && player_->character != nullptr && !player_->dead() &&
           !(combat_rules_->is_steam_version() && actor.life.behaviour().ally);
}

// 1.5C `00417e90`, Steam `0041dc40`.
std::optional<std::uint32_t> Simulation::find_hit_target(const Actor& attacker, float more_reach, bool second) const {
    std::optional<std::uint32_t> met;
    float nearest = std::numeric_limits<float>::infinity();
    const auto consider = [&](const Target& somebody) {
        const auto away = attacker.life.hit_score_on(somebody, more_reach, second, paths_);
        if (away && *away < nearest) {
            nearest = *away;
            met = somebody.number;
        }
    };
    if (can_hurt_player(attacker)) {
        consider(player_->to_target());
    }
    if (can_creatures_fight_) {
        for (const auto& other : actors_) {
            if (lands_on(attacker, other, false)) {
                consider(other.to_target());
            }
        }
    }
    return met;
}

// 1.5C `0041ba50`, Steam `00427eb0`.
// shortcut: a monster that another one has shot by mistake does not turn on it; have it do so with `lands_on`.
void Simulation::retaliate(Actor& struck, const Actor& attacker) {
    auto& life = struck.life;
    const bool are_foes =
        life.behaviour().ally != attacker.life.behaviour().ally || attacker.life.target() == struck.creature.number;
    if (are_foes && !life.target() && life.is_seeking_target() && !life.disposition().charmed) {
        life.set_target(attacker.creature.number);
    }
}

} // namespace odl::simulation
