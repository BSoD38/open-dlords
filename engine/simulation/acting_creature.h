#pragma once

#include "engine/data/segment_state.h"
#include "engine/formats/data_tables.h"
#include "engine/level/creatures.h"
#include "engine/simulation/character_script.h"
#include "engine/simulation/push.h"
#include "engine/simulation/walking.h"
#include "engine/simulation/world_flags.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <random>
#include <utility>

namespace odl::simulation {

// The number that the scripts have for the overworld, in place of a level's.
inline constexpr std::int32_t the_open = -1;

// A member of the party as the creatures meet them, in world units.
struct Member {
    formats::Vec3 feet;
    Body body;
    // See `CharacterScript::Member`.
    data::Character* character = nullptr;
    // Whether it swings, and the number of the creature that it has ahead to fight.
    bool strikes = false;
    std::optional<std::uint32_t> foe{};

    // As high as a creature's eyes are, and halfway up.
    formats::Vec3 eyes() const { return {feet.x, feet.y + Walk::eye_height, feet.z}; }
    formats::Vec3 middle() const { return {feet.x, feet.y + body.height / 2.0F, feet.z}; }
};

// A member of the usual size who stands at `feet`.
// shortcut: those of one race are half as wide again; ask for the race once there is a party.
inline Member member_at(const formats::Vec3& feet) { return {feet, body_of(formats::MonsterRecord{})}; }

// What a creature acts in.
struct Surroundings {
    const Paths& paths;
    // The number that the scripts have for the level it is in, or `the_open`.
    std::int32_t level = the_open;
    WorldFlags& flags;
    std::minstd_rand& random;
    // shortcut: a party of one, and creatures mind no other creature; give each a list to choose
    // from once there are more or creatures fight each other.
    std::optional<Member> member;
};

// How a creature strikes, in seconds.
struct Striking {
    // The action of a blow, and how long after its start the blow lands.
    struct Blow {
        std::size_t action = 0;
        float lands_after = 0;
    };
    Blow blow;
    // How long after a blow the creature strikes again.
    float wait = 0;
    // For a body with two blows in a row: two times in three the second follows once the first has taken
    // from `first_takes` to a tenth of a second more, if the creature still reaches its target then.
    std::optional<Blow> second = std::nullopt;
    float first_takes = 0;
};
// How a creature of a body strikes, the wait left out (1.5C `0042cbb0`, and `00498090` for the second).
// shortcut: the blows of the goblins and the plain one that most bodies have; the game's routine has rows
// of blows and blows of their own for some sixty bodies, to be imported as the table of actions is.
Striking blow_of(std::size_t body);
// A creature and what it does by itself: it strolls about by the waypoints of its level or does
// what its script has it do, wakes, notices the party, goes after it, and strikes at it. How is in
// docs/systems/creature-behaviour.md.
// shortcut: next to its target it does nothing but strike and hold its shield up; have it step aside or
// back, leap, shoot and cast as its record has the chances for.
class ActingCreature {
public:
    // `radius` is that of its bounding sphere, in world units.
    ActingCreature(const level::Creature& creature, const formats::MonsterRecord& kind, float radius,
                   std::optional<CharacterScript> script = std::nullopt);
    void set_radius(float radius) { walk_.radius = radius; }
    // From now on it strikes at a target that it fights.
    void strike(const Striking& how) { strikes_ = how; }
    // And holds its shield up now and then: `chance` is that of its record, in percent.
    void hold_shield(int chance) { shield_chance_ = chance; }

    // What a saved game has of it, but for its number and its hit points, and how it goes on from there.
    // A blow or a walk that is on its way is not in it.
    data::CreatureState state() const;
    void resume(const data::CreatureState& was);

    void update(float seconds, const Surroundings& around);
    // The member of the party speaks to it. False when it does not hear them.
    bool speak();
    // An event wakes it, if it is dormant.
    void wake();
    // It loses its last hit point. It lies there for a while, and is gone.
    void die();
    void lie_for(float seconds) { until_gone_ = seconds; }
    // It loses others, and does nothing else for as long as it reels: its blow that is on its way never lands.
    void flinch(float seconds, bool thrown_down = false);
    // It has warded a blow off, and answers it: its guard comes down, and its wait is over.
    void answer();
    // A blow throws it back, dead or alive, by so much a second at first.
    void push(const formats::Vec3& velocity) { push_.add(velocity); }
    // A door pushes or carries it to a place.
    void put(const formats::Vec3& feet);
    // To be called when it has done an action to its end.
    void finish(std::size_t action);

    // Under the ground while it hides there.
    formats::Vec3 position() const { return {walk_.position.x, height_ - depth_, walk_.position.z}; }
    float heading() const { return walk_.heading; }
    const Body& body() const { return walk_.body; }
    // How tall its body is and the radius of its kind, whatever it collides by.
    float tall() const { return tall_; }
    float record_radius() const { return record_radius_; }
    const Behaviour& behaviour() const { return behaviour_; }
    // Whether it waits in the ground or its script has it unseen, and nothing shows of it.
    bool hidden() const { return hides_ || (script_ && script_->orders().unseen); }
    // Null for one that has none.
    CharacterScript* script() { return script_ ? &*script_ : nullptr; }
    const CharacterScript* script() const { return script_ ? &*script_ : nullptr; }
    bool dead() const { return until_gone_.has_value(); }
    // Whether its script has taken it away, or its body no longer lies there.
    bool gone() const { return (script_ && script_->orders().gone) || (until_gone_ && *until_gone_ <= 0.0F); }
    bool can_be_hurt() const { return !dead() && !gone() && !(script_ && script_->orders().cannot_be_hurt); }
    // Whether its shield is up.
    bool guards() const { return until_guard_falls_ > 0.0F; }
    // Whether it stands as in a fight.
    bool fights() const { return behaviour_.has_target && behaviour_.provoked; }
    // The action that it starts with this update, once.
    std::optional<std::size_t> take_action() { return std::exchange(action_, std::nullopt); }
    // Whether a blow of its lands with this update, once.
    bool take_blow() { return std::exchange(blow_lands_, false); }
    // Whether a blow of its would meet the member (1.5C `00417e90`).
    bool reaches(const Member& member) const;
    // How far it is from a blow of a member's that reaches so far: the least is met. Nothing for one that
    // the blow does not reach.
    std::optional<float> away_from_a_blow(const Member& member, float heading, float reach,
                                          const Paths& paths) const;
    // How far it is from a member that faces along `heading` and has it ahead as one to fight, within `reach`
    // and `arc` units of angle to either side: the least is its target (1.5C `00494910`). Nothing for one
    // that is not ahead, and for one with a script that nothing provoked.
    std::optional<float> away_as_a_foe(const Member& member, float heading, float reach, float arc,
                                       const Paths& paths) const;
    // A blow of the member's has met it (1.5C `0041cdc0`): its script is told, and it turns on the
    // party unless no blow strikes it. False when the blow does it no harm.
    bool be_struck();

private:
    void act(float seconds, const Surroundings& around);
    void be_thrown_back(float seconds, const Paths& paths);
    void look(float seconds, const Surroundings& around);
    bool notices() const;
    void follow_script(float seconds, const Surroundings& around, const std::optional<formats::Vec3>& sent_to);
    void come_to(float seconds, const Surroundings& around);
    // It may hold its shield up in place of what it does next (1.5C `00429dc0`, Steam `00435ac0`).
    bool raises_shield(const Surroundings& around);
    void move(float seconds, const Surroundings& around, const std::optional<formats::Vec3>& sent_to);
    // Where its script sends it, when that is in this level.
    std::optional<formats::Vec3> destination(const Surroundings& around) const;
    // Whether it is as near its target as it wants to be.
    bool is_near_enough(const Member& member) const;
    void choose_way(const Surroundings& around, const std::optional<formats::Vec3>& destination);
    void choose_pace();
    std::size_t gait() const;
    void start(std::size_t action);

    Walk walk_;
    Push push_;
    // Follows that of the floor under it, which has steps.
    float height_ = 0;
    std::optional<CharacterScript> script_;
    Behaviour behaviour_;
    // Of its body, whatever it collides by.
    float tall_ = 0;
    // As its record has it, and that of its weapon.
    float record_radius_ = 0;
    float reach_ = 0;
    bool can_run_ = false;
    bool stalks_from_afar_ = false;
    bool hunts_ = false;
    bool hides_ = false;
    bool comes_out_by_itself_ = false;
    // How far under the ground it is.
    float depth_ = 0;
    // The seconds until it has woken, once it does.
    float until_awake_ = 0;
    // The seconds until a dead one is gone, and until it has got over a blow.
    std::optional<float> until_gone_;
    float until_recovered_ = 0;
    std::optional<Striking> strikes_;
    // The seconds until its shield comes down, and until it thinks of it again.
    int shield_chance_ = 0;
    float until_guard_falls_ = 0;
    float until_shield_ = 0;
    // The seconds until it may strike again, until the blow that it has started lands, and until the
    // second blow of a row is due.
    float until_ready_ = 0;
    std::optional<float> until_blow_;
    std::optional<float> until_second_;
    bool second_is_due_ = false;
    bool blow_lands_ = false;
    // What it knows of the member of the party: how far apart the two are, and by its last look
    // whether anything is in between.
    float distance_ = std::numeric_limits<float>::infinity();
    bool in_sight_ = false;
    bool in_front_ = false;
    float until_look_ = 0;
    // Where it was sent with the last update, and whether it went after its target.
    std::optional<formats::Vec3> sent_to_;
    bool pursues_ = false;
    // The seconds until it looks again for where to go, until it stands after a walk, and until
    // it runs again.
    float until_choice_ = 0;
    float until_standing_ = 0;
    float until_running_ = 0;
    // The action that it goes by, while it does, and the one that it has started last.
    std::optional<std::size_t> gait_;
    std::size_t doing_ = 0;
    std::optional<std::size_t> action_;
};

} // namespace odl::simulation
