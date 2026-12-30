#include "engine/simulation/simulation.h"

#include "engine/rules/dice.h"

#include <algorithm>
#include <array>
#include <limits>

// Who goes for whom, and whom a blow meets: docs/systems/creature-behaviour.md.
namespace odl::simulation {

namespace {

// Where a creature on the side of the party looks for a target, and how much nearer than its target another has to be
// to take that one's place.
constexpr float farthest_for_an_ally = 10240.0F;
constexpr float nearer_by = 256.0F;
// The scripts of characters that no creature goes for by itself, but one with the last script.
constexpr std::array<std::int32_t, 5> spared_scripts{46, 76, 78, 100, 103};
constexpr std::int32_t script_that_spares_nobody = 104;


template <typename Number>
bool are_both_of(Number one, Number other, std::array<Number, 2> pair) {
    return std::ranges::find(pair, one) != pair.end() && std::ranges::find(pair, other) != pair.end();
}

// 1.5C `00497710`, Steam `004ace10`.
bool never_go_for_each_other(const Actor& one, const Actor& other) {
    return are_both_of<std::size_t>(one.creature.body_type, other.creature.body_type, {38, 57}) ||
           are_both_of<std::uint16_t>(one.creature.kind, other.creature.kind, {600, 695});
}

bool stands_out(const Actor& actor) {
    const auto& disposition = actor.life.disposition();
    return actor.life.behaviour().ally || disposition.insane || disposition.hated;
}

bool is_there(const Actor& actor) { return actor.is_seen() && !actor.life.dead(); }

} // namespace

Actor* Simulation::actor_with(std::uint32_t number) {
    const auto found = std::ranges::find(actors_, number, [](const Actor& actor) { return actor.creature.number; });
    return found != actors_.end() ? &*found : nullptr;
}

bool Simulation::sides_matter() const {
    return std::ranges::any_of(actors_, [](const Actor& actor) {
        return stands_out(actor) || actor.life.disposition().charmed || actor.life.behaviour().target;
    });
}

bool Simulation::may_go_for(const Actor& actor, const Actor& other, bool for_the_party) {
    const auto& behaviour = other.life.behaviour();
    if (&actor == &other || !is_there(other) || !other.life.can_be_hurt() || never_go_for_each_other(actor, other)) {
        return false;
    }
    if (for_the_party) {
        return !behaviour.ally && behaviour.provoked && !other.is_bystander();
    }
    const auto* own_script = actor.life.script();
    const auto* script = other.life.script();
    if (script != nullptr && std::ranges::find(spared_scripts, script->number()) != spared_scripts.end() &&
        !(own_script != nullptr && own_script->number() == script_that_spares_nobody)) {
        return false;
    }
    return behaviour.ally || (other.life.disposition().hated && rules::below(random_, 2) == 0);
}

// 1.5C `004957e0` and `00494f20`, Steam `004ab0f0` and `004aa800`.
bool Simulation::look_for_a_target(Actor& actor, const std::optional<Member>& member) {
    auto& life = actor.life;
    const bool for_the_party =
        life.behaviour().ally || (life.disposition().insane && rules::below(random_, 2) == 0);
    if (for_the_party && life.target() == level::first_party_member) {
        life.drop_target();
    }
    float within = for_the_party ? farthest_for_an_ally : std::numeric_limits<float>::infinity();
    if (life.target() == level::first_party_member && member) {
        within = life.away_from(*member) - nearer_by;
    } else if (life.behaviour().target) {
        within = std::min(within, life.away_from(actor_with(*life.behaviour().target)->as_a_target()) - nearer_by);
    }
    std::optional<std::uint32_t> found;
    const auto consider = [&](const Member& somebody) {
        if (const auto away = life.notices(somebody, within, paths_)) {
            within = *away;
            found = somebody.number;
        }
    };
    if (!for_the_party && member) {
        consider(*member);
    }
    for (const auto& other : actors_) {
        if (may_go_for(actor, other, for_the_party)) {
            consider(other.as_a_target());
        }
    }
    if (found) {
        life.take_for_target(*found);
    }
    return for_the_party;
}

std::optional<Member> Simulation::minded_by(Actor& actor, float seconds, const std::optional<Member>& member) {
    auto& life = actor.life;
    const auto& behaviour = life.behaviour();
    if (behaviour.target) {
        const auto* target = actor_with(*behaviour.target);
        if (target == nullptr || !is_there(*target) || never_go_for_each_other(actor, *target)) {
            life.drop_target();
        }
    }
    if (life.disposition().charmed || (behaviour.ally && actor.creature.kind == rules::blessed_spirit)) {
        life.drop_target();
        return std::nullopt;
    }
    bool spares_the_party = behaviour.ally;
    if (sides_matter_ && life.looks_for_a_target() && life.looks_within(seconds)) {
        spares_the_party = look_for_a_target(actor, member);
    }
    if (behaviour.target) {
        return actor_with(*behaviour.target)->as_a_target();
    }
    return spares_the_party ? std::nullopt : member;
}

// shortcut: two monsters without a side never strike each other, though the blow of one that meets the other in its
// way lands on it in the game; drop the first condition once a fight of several monsters is compared with the original.
bool Simulation::lands_on(const Actor& striker, const Actor& other, bool sweeps) {
    if (!stands_out(striker) && !stands_out(other) && striker.life.target() != other.creature.number) {
        return false;
    }
    const auto one = striker.creature.body_type;
    const auto two = other.creature.body_type;
    if (&striker == &other || !is_there(other)) {
        return false;
    }
    if (sweeps) {
        return one != two;
    }
    const bool spare_each_other = one == two || are_both_of<std::size_t>(one, two, {38, 57}) ||
                                  are_both_of<std::size_t>(one, two, {20, 31});
    return other.life.disposition().hated || !spare_each_other;
}

bool Simulation::can_hurt_the_leader(const Actor& actor) const {
    return fights_ && leader_ && leader_->character != nullptr && !leader_->dead() &&
           !(fights_->is_steam_version() && actor.life.behaviour().ally);
}

// 1.5C `00417e90`, Steam `0041dc40`.
std::optional<std::uint32_t> Simulation::met_by_a_blow_of(const Actor& striker, float more_reach,
                                                          bool second) const {
    std::optional<std::uint32_t> met;
    float nearest = std::numeric_limits<float>::infinity();
    const auto consider = [&](const Member& somebody) {
        const auto away = striker.life.away_from_its_blow(somebody, more_reach, second, paths_);
        if (away && *away < nearest) {
            nearest = *away;
            met = somebody.number;
        }
    };
    if (can_hurt_the_leader(striker)) {
        consider(leader_->as_member());
    }
    if (sides_matter_) {
        for (const auto& other : actors_) {
            if (lands_on(striker, other, false)) {
                consider(other.as_a_target());
            }
        }
    }
    return met;
}

// 1.5C `0041ba50`, Steam `00427eb0`.
// shortcut: a monster that another one has shot by mistake does not turn on it; have it do so with `lands_on`.
void Simulation::turn_on(Actor& struck, const Actor& striker) {
    auto& life = struck.life;
    const bool are_foes = life.behaviour().ally != striker.life.behaviour().ally ||
                          striker.life.target() == struck.creature.number;
    if (are_foes && !life.target() && life.looks_for_a_target() && !life.disposition().charmed) {
        life.take_for_target(striker.creature.number);
    }
}

} // namespace odl::simulation
