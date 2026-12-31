#include "field.h"
#include "script_builder.h"

#include "engine/data/spell_table.h"
#include "engine/model/world_transform.h"
#include "engine/simulation/character_script.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

using namespace odl;
using data::Condition;
using data::ItemRecord;
using data::Status;
using formats::Vec3;
using rules::Refusal;

namespace {

namespace spell {
constexpr std::uint16_t magic_missile = 2;
constexpr std::uint16_t fireball = 3;
constexpr std::uint16_t heal = 4;
constexpr std::uint16_t fire_breath = 9;
constexpr std::uint16_t vines = 34;
constexpr std::uint16_t rune_shield = 106;
constexpr std::uint16_t drain = 65;
constexpr std::uint16_t freeze = 77;
constexpr std::uint16_t charm = 80;
constexpr std::uint16_t silence = 84;
constexpr std::uint16_t anti_magic = 120;
constexpr std::uint16_t vengeance = 125;
constexpr std::uint16_t possession = 63;
constexpr std::uint16_t charge = 142;
} // namespace spell

constexpr std::uint32_t third = second + 1;
constexpr std::uint16_t blessed_spirit = 736;
constexpr Vec3 ahead{0.0F, 0.0F, 4000.0F};

// A field where people cast. Every spell is of level 1, takes half a second and needs the action 30.
struct Battle : Field {
    enum : std::uint16_t { scroll = 4, wand, shield };

    data::SpellTable spells;

    explicit Battle(bool steam = false, simulation::SceneEvents* events = nullptr) : Field(steam, {}, events) {
        for (std::uint16_t number = 1; number < 146; ++number) {
            spells.spells.push_back({.number = number,
                                     .level = 1,
                                     .purpose = number == spell::heal ? data::Spell::Heals : data::Spell::Harms,
                                     .cast_time_ms = 500,
                                     .caster_action = 30});
        }
        items.items.resize(shield);
        auto& reads = items.items[scroll - 1U];
        reads.category = ItemRecord::Scroll;
        reads.use_effect = ItemRecord::AttackSpell;
        reads.use_parameter = spell::magic_missile;
        reads.use_time_ms = 500;
        auto& shoots = items.items[wand - 1U];
        shoots.category = ItemRecord::Weapon;
        shoots.kind = 3;
        shoots.charge_type = 7;
        shoots.range = 16384;
        auto& guards = items.items[shield - 1U];
        guards.category = ItemRecord::Shield;
        guards.armour = 10;
        simulation->cast_by(spells, character_rules);
    }

    data::Afflictions& on(std::uint32_t number) {
        return number == me ? character.afflictions : actor(number).life.afflictions;
    }
    void work(std::uint16_t number, std::uint32_t caster, std::uint32_t target) {
        const auto at = target == me ? simulation->leader()->movement.feet() : actor(target).creature.position;
        simulation->work(number, caster, at + Vec3{0.0F, 800.0F, 0.0F}, target);
    }
    // Whether `happens` within so many seconds.
    template <typename Happens>
    bool comes_true(float seconds, Happens happens) {
        for (float left = seconds; left > 0.0F; left -= frame) {
            live(frame);
            if (happens()) {
                return true;
            }
        }
        return false;
    }
};

} // namespace

TEST_CASE("a creature casts a missile that flies to the leader and harms it, and what it casts takes from its pool") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Battle battle(steam);
        battle.add(start + ahead, first, monster, {.speed = 0, .spell = spell::magic_missile, .strike = 0});
        const auto before = battle.hit_points_of(first);
        REQUIRE(battle.comes_true(5.0F, [&] { return !battle.simulation->spell_flights().empty(); }));
        CHECK(battle.character.hit_points == 100000);
        CHECK(battle.actor(first).pool[0] < 1000);
        CHECK(battle.comes_true(3.0F, [&] { return battle.character.hit_points < 100000; }));
        CHECK(battle.hit_points_of(first) == before);
    }
}

TEST_CASE("a blast harms those near the point where it arrives, but neither its caster nor those far off") {
    Battle battle;
    battle.add(start + ahead, first, monster, {.speed = 0, .strike = 0});
    battle.add(start + ahead + Vec3{900.0F, 0.0F, 0.0F}, second, monster, {.speed = 0, .strike = 0});
    battle.add(start + ahead + Vec3{9000.0F, 0.0F, 0.0F}, third, monster, {.speed = 0, .strike = 0});
    battle.work(spell::magic_missile, me, first);
    CHECK(battle.hit_points_of(first) < 1000);
    CHECK(battle.hit_points_of(second) < 1000);
    CHECK(battle.hit_points_of(third) == 1000);
    CHECK(battle.character.hit_points == 100000);
}

TEST_CASE("a missile of a summoned creature flies at its foe, and not at the leader") {
    Battle battle;
    const auto foe = battle.add(start + ahead, first, monster, {.speed = 0, .strike = 0});
    const auto ally = battle.summon_one(beast, {.body_type = 2, .speed = 0, .spell = spell::magic_missile, .strike = 0});
    battle.actor(ally).life.put(start + Vec3{2500.0F, 0.0F, 0.0F});
    CHECK(battle.comes_true(10.0F, [&] { return battle.hit_points_of(foe) < 1000; }));
    CHECK(battle.target_of(ally) == foe);
    CHECK(battle.character.hit_points == 100000);
}

TEST_CASE("a caster that reels loses its spell in the Collector's Edition, and puts it off in the Steam version") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Battle battle(steam);
        battle.add(start + ahead, first, monster,
                   {.hit_points = 1000, .speed = 0, .spell = spell::fireball, .strike = 0});
        auto& caster = battle.actor(first);
        REQUIRE(battle.comes_true(5.0F, [&] { return caster.life.casting().under_way(); }));
        for (int tries = 0; tries < 20 && caster.life.casting().under_way() && !steam; ++tries) {
            caster.be_hurt(40, false, true);
        }
        caster.be_hurt(40, false, true);
        CHECK(caster.life.casting().under_way() == steam);
        if (steam) {
            CHECK(battle.comes_true(3.0F, [&] { return !battle.simulation->spell_flights().empty(); }));
        }
    }
}

TEST_CASE("a hold and death end a cast in both versions") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Battle battle(steam);
        battle.add(start + ahead, first, monster, {.speed = 0, .spell = spell::fireball, .strike = 0});
        auto& caster = battle.actor(first);
        const auto casts = [&] { return caster.life.casting().under_way(); };
        REQUIRE(battle.comes_true(5.0F, casts));
        while (!battle.on(first).has(Condition::Frozen)) {
            battle.work(spell::freeze, me, first);
        }
        battle.live(2.0F * frame);
        CHECK(!casts());
        REQUIRE(battle.comes_true(60.0F, casts));
        caster.be_hurt(100000, false);
        battle.live(2.0F * frame);
        CHECK(!casts());
        battle.live(3.0F);
        CHECK(battle.character.hit_points == 100000);
    }
}

TEST_CASE("fire burns on for some time, and frost puts it out") {
    Battle battle;
    battle.add(start + ahead, first, monster, {.hit_points = 100000, .speed = 0, .strike = 0});
    for (int i = 0; i < 100 && battle.on(first).burn.left <= 0.0F; ++i) {
        battle.work(spell::fireball, me, first);
    }
    REQUIRE(battle.on(first).burn.left > 0.0F);
    const auto before = battle.hit_points_of(first);
    CHECK(battle.comes_true(battle.on(first).burn.left, [&] { return battle.hit_points_of(first) < before; }));
    while (battle.on(first).burn.left <= 0.0F) {
        battle.work(spell::fireball, me, first);
    }
    battle.work(spell::freeze, me, first);
    CHECK(battle.on(first).has(Condition::Frozen));
    CHECK(battle.on(first).burn.left == 0.0F);
}

TEST_CASE("vines hold a creature, a charmed one lets the leader be, and a silenced one casts nothing") {
    Battle battle;
    battle.add(start + ahead, first, monster, {.strike = 0});
    battle.live(1.0F);
    battle.work(spell::vines, me, first);
    REQUIRE(battle.on(first).has(Condition::InVines));
    battle.live(0.5F);
    const auto at = battle.actor(first).creature.position;
    battle.live(1.0F);
    CHECK(battle.actor(first).creature.position == at);

    battle.add(start - ahead, second, monster, {}, 0.0F);
    REQUIRE(battle.comes_true(3.0F, [&] { return battle.target_of(second) == me; }));
    battle.work(spell::charm, me, second);
    REQUIRE(battle.on(second).has(Condition::Charmed));
    battle.live(1.0F);
    CHECK(!battle.target_of(second));
    battle.actor(second).be_hurt(1, true);
    battle.live(1.0F);
    CHECK(battle.target_of(second) == me);

    battle.add(start + Vec3{4000.0F, 0.0F, 0.0F}, third, monster,
               {.hit_points = 100000, .speed = 0, .spell = spell::magic_missile, .strike = 0}, 768.0F);
    battle.on(third).conditions[static_cast<std::size_t>(Condition::Silenced)] = 5.0F;
    CHECK(!battle.comes_true(4.5F, [&] { return !battle.simulation->spell_flights().empty(); }));
    CHECK(battle.comes_true(5.0F, [&] { return !battle.simulation->spell_flights().empty(); }));
}

TEST_CASE("a trap that goes off sends the missile of its effect from above its prop at the member") {
    using Result = rules::LockAttempt::Outcome;
    struct Missile {
        int effect;
        std::uint8_t kind;
    };
    for (const auto& [effect, kind] :
         {Missile{1, 115}, Missile{6, 25}, Missile{8, 115}, Missile{12, 111}, Missile{13, 115}}) {
        CAPTURE(effect);
        constexpr std::uint32_t chest = 7;
        simulation::SceneTables tables;
        tables.traps.traps.push_back({.object = {chest}, .effects = 1U << effect, .armed = true, .level = 2});
        const formats::EventScripts scripts;
        simulation::WorldFlags flags;
        simulation::SceneEvents events(0, tables, scripts, flags);
        Battle battle(false, &events);
        const auto place = start + Vec3{0.0F, 0.0F, 2000.0F};
        const model::Drawable drawable;
        const model::AnimationSet animations;
        simulation::ModelledProp prop;
        prop.prop.object = chest;
        prop.prop.position = place;
        prop.model = {&drawable, &animations, std::nullopt};
        battle.simulation->add_prop(prop, battle.now);

        REQUIRE(battle.simulation->use(chest, battle.now));
        const auto attempt = battle.simulation->take_attempt();
        REQUIRE(attempt);
        battle.simulation->conclude(*attempt, Result::Missed);
        battle.live(frame);
        CHECK(battle.simulation->spell_flights().empty());

        battle.simulation->conclude(*attempt, Result::Failed);
        battle.live(frame);
        const auto effects = battle.simulation->blow_effects();
        REQUIRE(effects.size() == 1);
        CHECK(effects[0].kind == kind);
        CHECK_FALSE(effects[0].source);
        CHECK(effects[0].creature == me);
        CHECK(effects[0].from == place + Vec3{0.0F, 512.0F, 0.0F});
        CHECK(effects[0].to.y > start.y);
        REQUIRE(effects[0].flight);
        CHECK(battle.simulation->spell_flights().flight(*effects[0].flight) != nullptr);
        CHECK(battle.comes_true(5.0F, [&] { return battle.character.hit_points < 100000; }));
    }
}

TEST_CASE("an event launches an effect at a prop, and one with a spell from the prop's bone harms who is before it") {
    constexpr std::uint32_t statue = 7;
    using formats::EventScripts;
    formats::EventScripts scripts;
    simulation::SceneTables tables;
    const auto on_change = [&](std::int16_t flag, EventScripts::Opcode opcode,
                               const std::vector<std::int32_t>& arguments) {
        EventScripts::Instruction instruction{opcode, false, {}, std::nullopt};
        formats::SceneTriggers::Trigger trigger;
        for (std::size_t i = 0; i < arguments.size(); ++i) {
            instruction.arguments.push_back(static_cast<std::uint16_t>(i));
            trigger.arguments[i] = arguments[i];
        }
        trigger.event = std::to_string(flag);
        trigger.active = true;
        trigger.state = flag;
        scripts.events.push_back({trigger.event, {}, {}, {instruction}});
        tables.triggers.triggers.push_back(trigger);
    };
    on_change(1, EventScripts::LaunchAtProp, {121, 0, 0, statue, 500});
    on_change(2, EventScripts::LaunchFromProp, {25, 19, spell::fire_breath, statue, 512});
    on_change(3, EventScripts::LaunchFromProp, {25, 19, spell::fire_breath, statue, 0});
    simulation::WorldFlags flags;
    simulation::SceneEvents events(0, tables, scripts, flags);
    Battle battle(false, &events);
    const auto place = start + Vec3{0.0F, 0.0F, 1500.0F};
    model::Drawable drawable;
    // The z axis of a model is up.
    drawable.models.push_back(
        {"statue", {{"EmitBase", std::nullopt, {.flags = 1, .position = {0, 0, 900}}, model::identity}}});
    const model::AnimationSet animations;
    simulation::ModelledProp prop;
    prop.prop.object = statue;
    prop.prop.position = place;
    prop.prop.transform = model::world_transform(place, {}, 1.0F);
    prop.model = {&drawable, &animations, std::nullopt};
    battle.simulation->add_prop(prop, battle.now);
    const auto shown_after = [&](std::int32_t flag) {
        flags.set(0, flag, 1);
        battle.live(frame);
        battle.live(frame);
        const auto effects = battle.simulation->blow_effects();
        return std::vector(effects.begin(), effects.end());
    };
    const auto swirl = shown_after(1);
    REQUIRE(swirl.size() == 1);
    CHECK(swirl[0].kind == 121);
    CHECK(swirl[0].from == place);
    CHECK(swirl[0].to == place + Vec3{0.0F, 500.0F, 0.0F});
    CHECK(battle.simulation->spell_flights().empty());

    shown_after(3);
    CHECK(!battle.simulation->spell_flights().empty());
    battle.live(4.0F);
    CHECK(battle.character.hit_points == 100000);
    shown_after(2);
    battle.live(4.0F);
    CHECK(battle.character.hit_points < 100000);
}

TEST_CASE("a trap that is disarmed is practice for Disarm Trap and Inspect, and Steam's Bash for Bash") {
    using Result = rules::LockAttempt::Outcome;
    constexpr std::uint8_t bash = 36;
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const auto skills = rules::LockAttempt::skills(steam);
        const auto disarm_trap = static_cast<std::uint8_t>(skills.disarm_trap);
        const auto inspect = static_cast<std::uint8_t>(skills.inspect);
        const auto pick_locks = static_cast<std::uint8_t>(skills.pick_locks);
        simulation::SceneTables tables;
        for (const std::uint32_t chest : {1U, 2U, 3U, 4U}) {
            tables.traps.traps.push_back({.object = {chest}, .effects = chest == 4 ? 1U : 1U << 8, .armed = true,
                                          .level = 2});
        }
        const formats::EventScripts scripts;
        simulation::WorldFlags flags;
        simulation::SceneEvents events(0, tables, scripts, flags);
        Battle battle(steam, &events);
        battle.character_rules.skills.resize(data::CharacterRules::max_skills);
        auto& member = battle.character;
        member.skills = {{disarm_trap, 1}, {inspect, 4}, {pick_locks, 1}, {bash, 1}};
        const auto comes_to = [&](std::uint32_t chest, Result result) {
            member.practice.clear();
            battle.simulation->use(chest, battle.now);
            const auto attempt = battle.simulation->take_attempt();
            REQUIRE(attempt);
            battle.simulation->conclude(*attempt, result);
            battle.simulation->conclude(*attempt, result);
        };

        comes_to(1, Result::Missed);
        CHECK(member.practice.empty());
        // 7 to 13 points for a trap of level 2, and none for a skill that is two levels above it.
        comes_to(1, Result::Solved);
        CHECK(member.practice[disarm_trap] >= 7);
        CHECK(member.practice[disarm_trap] <= 13);
        CHECK(member.practice.size() == 1);

        comes_to(2, Result::Bashed);
        CHECK(member.practice[bash] >= (steam ? 4 : 0));
        CHECK(member.practice[bash] <= (steam ? 7 : 0));
        CHECK(member.practice.size() == 1);

        comes_to(4, Result::Solved);
        CHECK(member.practice.empty());
    }
}

TEST_CASE("a stream harms for as long as it touches, and one that drains heals its caster") {
    Battle battle;
    battle.add(start + Vec3{0.0F, 0.0F, 1500.0F}, first, monster, {.hit_points = 30000, .speed = 0, .strike = 0});
    const auto spit = [&](std::uint16_t number, std::uint8_t kind) {
        const auto from = start + Vec3{0.0F, 900.0F, 0.0F};
        REQUIRE(battle.simulation->spell_flights().launch(
            {kind, number, me, first, {}, from, from + Vec3{0.0F, 0.0F, 3000.0F}}));
    };
    spit(spell::fire_breath, 25);
    battle.live(4.0F);
    const auto burnt = battle.hit_points_of(first);
    CHECK(burnt < 30000);
    battle.character.hit_points = 5;
    battle.character.attributes.fill(20);
    spit(spell::drain, 92);
    battle.live(3.0F);
    CHECK(battle.hit_points_of(first) < burnt);
    CHECK(battle.character.hit_points > 5);
    CHECK(battle.character.hit_points <= 5 + burnt - battle.hit_points_of(first));
}

TEST_CASE("the leader casts from a scroll, which is used up, and heals itself") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Battle battle(steam);
        battle.add(start + ahead, first, monster, {.speed = 0, .strike = 0});
        battle.character.carried = {{.item = Battle::scroll, .amount = 2}};
        const auto before = battle.hit_points_of(first);
        battle.live(0.5F);
        REQUIRE(battle.simulation->cast(0) == Refusal::None);
        CHECK(battle.character.carried.front().amount == 1);
        CHECK(battle.simulation->cast(0) == Refusal::Busy);
        CHECK(battle.comes_true(4.0F, [&] { return battle.hit_points_of(first) < before; }));
        battle.actor(first).be_hurt(100000, true);
        battle.live(0.5F);
        CHECK(battle.character.experience > 0);

        battle.character.hit_points = 1;
        battle.work(spell::heal, me, me);
        CHECK(battle.character.hit_points > 1);
        CHECK(battle.character.hit_points <= rules::Fights(steam).most_hit_points(battle.character));
        battle.character.afflictions.conditions[static_cast<std::size_t>(Condition::Paralysed)] = 2.0F;
        battle.character.afflictions.held = 2.0F;
        CHECK(battle.simulation->state_of_the_caster().held);
        CHECK(battle.simulation->cast(0) == Refusal::Held);
        battle.live(2.5F);
        CHECK(!battle.simulation->state_of_the_caster().held);
    }
}

TEST_CASE("a magic weapon shoots its spell in the hand of the leader and of a creature") {
    Battle battle;
    battle.add(start + ahead, first, monster, {.speed = 0, .strike = 0});
    battle.character.carried = {{.item = Battle::wand, .worn = true}};
    battle.character.ranged_in_hand = true;
    battle.simulation->steer({.strikes = true});
    CHECK(battle.comes_true(3.0F, [&] { return battle.hit_points_of(first) < 1000; }));

    Battle other;
    other.add(start + ahead, first, monster, {.speed = 0, .bow = Battle::wand});
    CHECK(other.comes_true(8.0F, [&] { return !other.simulation->spell_flights().empty(); }));
    CHECK(other.simulation->missiles().empty());
    CHECK(other.comes_true(3.0F, [&] { return other.character.hit_points < 100000; }));
}

TEST_CASE("a magic weapon shoots at the foe of a creature that has just healed another, and in the Steam version keeps "
          "the creature from reeling") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Battle battle(steam);
        battle.add(start + ahead, first, monster, {.speed = 0, .bow = Battle::wand});
        battle.actor(first).casts_on = first;
        const auto& casting = battle.actor(first).life.casting();
        REQUIRE(battle.comes_true(8.0F, [&] { return casting.under_way(); }));
        CHECK(casting.is_steady() == steam);
        CHECK(battle.comes_true(4.0F, [&] { return battle.character.hit_points < 100000; }));
        CHECK(battle.hit_points_of(first) >= 1000);
    }
}

TEST_CASE("no creature begins a cast while a character talks with the leader") {
    constexpr std::uint8_t talk = 0x48;
    constexpr std::uint8_t delay = 0x21;
    Battle battle;
    battle.add(start + ahead, first, monster, {.speed = 0, .spell = spell::magic_missile, .strike = 0});
    battle.actor(first).pool.fill(0);
    battle.live(1.0F);
    REQUIRE(battle.target_of(first) == me);
    level::Creature creature;
    creature.body_type = 3;
    creature.position = start + Vec3{1000.0F, 0.0F, 0.0F};
    creature.number = second;
    formats::MonsterRecord kind;
    kind.hit_points = {0, 0, 100};
    // The character greets the leader too, and so says all of it twice.
    const auto script = ScriptBuilder().then(talk, {1}).then(delay, {8000}).then(talk, {0});
    REQUIRE(battle.simulation->add_creature(creature, kind, simulation::CharacterScript(script.code, 0, 0),
                                            battle.actions));
    battle.live(1.0F);
    REQUIRE(battle.actor(second).life.script()->talks());
    auto& caster = battle.actor(first);
    caster.pool.fill(1000);
    CHECK(!battle.comes_true(6.0F, [&] { return caster.pool[0] < 1000; }));
    CHECK(battle.comes_true(20.0F, [&] { return caster.pool[0] < 1000; }));
}

TEST_CASE("the leader drinks nothing while harm puts off its cast in the Steam version") {
    Battle battle(true);
    const auto number = static_cast<std::uint16_t>(battle.items.items.size() + 1);
    ItemRecord potion;
    potion.category = ItemRecord::Potion;
    potion.use_effect = ItemRecord::RestoreHealth;
    potion.use_parameter = 1;
    battle.items.items.push_back(potion);
    battle.add(start + ahead, first, monster, {.speed = 0, .strike = 0});
    battle.character.carried = {{.item = Battle::scroll, .amount = 1}, {.item = number, .amount = 1}};
    battle.live(0.5F);
    REQUIRE(battle.simulation->cast(0) == Refusal::None);
    REQUIRE(battle.character.carried.size() == 1);
    const auto& leader = *battle.simulation->leader();
    for (int n = 0; n < 60 && !leader.can_use_items(); ++n) {
        battle.work(spell::magic_missile, first, me);
        battle.live(frame);
    }
    REQUIRE(leader.can_use_items());
    REQUIRE(leader.casting().is_held());
    CHECK(!battle.simulation->use_item(0));
    CHECK(battle.comes_true(1.0F, [&] { return battle.simulation->use_item(0); }));
    CHECK(!leader.casting().is_held());
}

TEST_CASE("a leader that goes to another level leaves its casts, its charge and the flying spells behind") {
    Battle battle(true);
    const auto foe = battle.add(start + ahead, first, monster, {.speed = 0, .strike = 0});
    battle.character.carried = {{.item = Battle::scroll, .amount = 2}};
    battle.live(0.5F);
    REQUIRE(battle.simulation->cast(0) == Refusal::None);
    battle.simulation->leave_casts_behind();
    battle.live(3.0F);
    CHECK(battle.hit_points_of(foe) >= 1000);

    REQUIRE(battle.simulation->cast(0) == Refusal::None);
    REQUIRE(battle.comes_true(2.0F, [&] { return !battle.simulation->spell_flights().empty(); }));
    battle.simulation->work(spell::charge, me, battle.actor(foe).creature.position, foe);
    battle.simulation->leave_casts_behind();
    CHECK(battle.simulation->spell_flights().empty());
    battle.live(3.0F);
    CHECK(battle.hit_points_of(foe) >= 1000);
    CHECK(battle.simulation->leader()->movement.feet() == start);
}

TEST_CASE("a creature with the Anti-Magic Shield sends a missile back while its guard is up") {
    Battle battle;
    battle.work(spell::anti_magic, me, me);
    REQUIRE(battle.character.afflictions.has(Status::AntiMagicShield));
    battle.add(start + ahead, first, monster,
               {.hit_points = 100000, .speed = 0, .spell = spell::magic_missile, .strike = 0});
    battle.character.carried = {{.item = Battle::shield, .worn = true}};
    battle.simulation->steer({.blocks = true});
    CHECK(battle.comes_true(8.0F, [&] { return battle.hit_points_of(first) < 100000; }));
    CHECK(battle.character.hit_points == 100000);
}

TEST_CASE("vengeance gives back a part of the harm of a spell and of a blow") {
    Battle battle(true);
    battle.add(start + ahead, first, monster, {.hit_points = 100000, .speed = 0, .strike = 0});
    battle.work(spell::vengeance, me, me);
    REQUIRE(battle.character.afflictions.has(Status::Vengeance));
    battle.work(spell::magic_missile, first, me);
    CHECK(battle.character.hit_points < 100000);
    const auto after_a_spell = battle.hit_points_of(first);
    CHECK(after_a_spell < 100000);

    battle.add(start - Vec3{0.0F, 0.0F, 1200.0F}, second, monster, {.hit_points = 100000}, 0.0F);
    CHECK(battle.comes_true(10.0F, [&] { return battle.hit_points_of(second) < 100000; }));
}

TEST_CASE("a creature that the leader possesses fights for it for half a minute") {
    Battle battle(true);
    battle.character.level = 60;
    battle.add(start + ahead, first, monster, {.speed = 0});
    battle.add(start + ahead + Vec3{0.0F, 0.0F, 1200.0F}, second, monster, {.body_type = 2, .speed = 0});
    for (int i = 0; i < 200 && !battle.on(first).owner; ++i) {
        battle.work(spell::possession, me, first);
    }
    REQUIRE(battle.on(first).owner);
    CHECK(battle.actor(first).life.behaviour().ally);
    battle.live(29.0F);
    CHECK(battle.actor(first).life.behaviour().ally);
    CHECK(battle.target_of(first) != me);
    battle.live(2.0F);
    CHECK(!battle.on(first).owner);
    CHECK(!battle.actor(first).life.behaviour().ally);
}

TEST_CASE("a leader that charges runs at its target until the two touch, and no further than what is in the way") {
    Battle battle(true);
    const auto foe = battle.add(start + Vec3{7000.0F, 0.0F, 7000.0F}, first, monster, {.speed = 0, .strike = 0});
    const auto& leader = battle.simulation->leader()->movement;
    battle.simulation->work(spell::charge, me, battle.actor(foe).creature.position, foe);
    battle.live(0.2F);
    CHECK(battle.from_the_leader(foe) == doctest::Approx(9899.0F - 0.2F * 24576.0F).epsilon(0.05));
    CHECK(leader.heading() == doctest::Approx(128.0F));
    battle.live(0.5F);
    const float apart = battle.from_the_leader(foe) - leader.body().radius - battle.actor(foe).life.record_radius();
    CHECK(apart >= -1.0F);
    CHECK(apart < 256.0F);
    const auto at = leader.feet();
    battle.live(0.5F);
    CHECK(leader.feet() == at);

    battle.add(start + Vec3{7000.0F, 0.0F, -7000.0F}, second, monster, {.speed = 0, .strike = 0});
    battle.simulation->work(spell::charge, me, {}, second);
    battle.actor(second).be_hurt(100000, false);
    battle.live(1.0F);
    CHECK(leader.feet() == at);
}

TEST_CASE("the Blessed Spirit heals the leader, and the pool of a creature fills again") {
    Battle battle;
    battle.character.hit_points = 1;
    battle.character.attributes.fill(30);
    battle.character.level = 10;
    level::Creature creature;
    creature.kind = blessed_spirit;
    creature.body_type = 3;
    creature.position = start + Vec3{0.0F, 0.0F, 2000.0F};
    creature.heading = 512.0F;
    creature.number = first;
    formats::MonsterRecord kind;
    kind.hit_points = {0, 0, 100};
    kind.magic.fill(1);
    kind.chances.cast = 100;
    REQUIRE(battle.simulation->add_creature(creature, kind, std::nullopt, battle.actions));
    battle.actor(first).life.side_with_party(true);
    CHECK(battle.comes_true(5.0F, [&] { return battle.character.hit_points > 1; }));
    const auto left = battle.actor(first).pool;
    CHECK(std::ranges::count(left, 0) == 1);
    battle.character.hit_points = rules::Fights(false).most_hit_points(battle.character);
    battle.live(16.0F);
    CHECK(std::ranges::count(battle.actor(first).pool, 0) == 0);
}

TEST_CASE("a character casts the spell that its script says at its target") {
    constexpr std::uint8_t casts_a_spell = 0x2A;
    constexpr std::uint8_t fights_the_foe = 0x2B;
    Battle battle;
    level::Creature creature;
    creature.body_type = 1;
    creature.position = start + ahead;
    creature.heading = 512.0F;
    creature.number = first;
    formats::MonsterRecord kind;
    kind.hit_points = {0, 0, 100};
    kind.magic.fill(1);
    const auto script = ScriptBuilder().then(fights_the_foe).then(casts_a_spell, {spell::magic_missile});
    REQUIRE(battle.simulation->add_creature(creature, kind, simulation::CharacterScript(script.code, 0, 0),
                                            battle.actions));
    const auto held = [&](float seconds) {
        auto& on = battle.on(first);
        on.conditions[static_cast<std::size_t>(Condition::Paralysed)] = on.held = seconds;
    };
    SUBCASE("at once") {
        CHECK(battle.comes_true(3.0F, [&] { return battle.character.hit_points < 100000; }));
        CHECK(std::ranges::count(battle.actor(first).pool, 0) == 1);
    }
    SUBCASE("but not while it is held") {
        held(5.0F);
        battle.live(4.0F);
        CHECK(battle.character.hit_points == 100000);
        CHECK(std::ranges::count(battle.actor(first).pool, 0) == 0);
    }
}

TEST_CASE("an item that is consumed when it is picked up burns all who are near") {
    Battle battle;
    const auto number = static_cast<std::uint16_t>(battle.items.items.size() + 1);
    ItemRecord bomb;
    bomb.flags = ItemRecord::ConsumedWhenPickedUp;
    battle.items.items.push_back(bomb);
    battle.add(start + Vec3{0.0F, 0.0F, 1000.0F}, first, monster, {.speed = 0, .strike = 0});
    battle.add(start + ahead, second, monster, {.speed = 0, .strike = 0});
    level::LyingItem lying;
    lying.item = number;
    lying.position = start;
    battle.simulation->add_items(std::array{lying});
    REQUIRE(battle.simulation->items().all().size() == 1);
    CHECK(!battle.simulation->pick_up(battle.simulation->items().all().front().id));
    CHECK(battle.character.hit_points < 100000);
    CHECK(battle.hit_points_of(first) < 1000);
    CHECK(battle.hit_points_of(second) == 1000);
}

TEST_CASE("the statuses and the casts of the leader show") {
    Battle battle;
    CHECK(battle.simulation->status_effects().empty());
    CHECK(battle.simulation->hand_emitters().empty());
    battle.work(spell::rune_shield, me, me);
    REQUIRE(battle.character.afflictions.has(Status::RuneShield));
    const auto effects = battle.simulation->status_effects();
    REQUIRE(!effects.empty());
    CHECK(effects.front().creature == me);
    battle.live(120.0F);
    CHECK(battle.simulation->status_effects().empty());
}

TEST_CASE("the lit claws of a creature show on its hands until its blow is over or it dies") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Battle battle(steam);
        battle.items.items[Battle::club - 1U].attack_flags = ItemRecord::Claw;
        const Vec3 beside_the_leader{0.0F, 0.0F, 1000.0F};
        const auto shown = [&] { return battle.simulation->hand_emitters(); };
        const auto lit = [&] { return !shown().empty(); };
        const auto dark = [&] { return shown().empty(); };

        battle.add(start + beside_the_leader, first, monster, {.body_type = 12});
        REQUIRE(battle.comes_true(10.0F, lit));
        CHECK(shown() == std::vector<simulation::HandEmitter>{{first, level::RightHand, 50, {95}}});
        CHECK(battle.comes_true(10.0F, dark));
        REQUIRE(battle.comes_true(10.0F, lit));
        battle.actor(first).be_hurt(100000, false);
        CHECK(shown().empty());

        battle.add(start - beside_the_leader, second, monster, {.body_type = 85}, 0.0F);
        REQUIRE(battle.comes_true(10.0F, lit));
        CHECK(shown() == std::vector<simulation::HandEmitter>{{second, level::RightHand, 74, {9, 10, 11}},
                                                              {second, level::LeftHand, 74, {9, 10, 11}}});
    }
}

TEST_CASE("a spell does nothing to the dead, and nothing where nobody casts") {
    Battle battle;
    battle.add(start + ahead, first, monster, {.speed = 0, .strike = 0});
    battle.actor(first).be_hurt(100000, false);
    battle.work(spell::vines, me, first);
    battle.work(spell::magic_missile, me, first);
    CHECK(!battle.on(first).has(Condition::InVines));

    Field field;
    field.add(start + ahead, first, monster, {.speed = 0, .spell = spell::magic_missile, .strike = 0});
    field.simulation->work(spell::magic_missile, me, start + ahead, first);
    CHECK(field.hit_points_of(first) == 1000);
    CHECK(field.simulation->cast(0) == Refusal::Busy);
    field.live(3.0F);
    CHECK(field.character.hit_points == 100000);
    CHECK(field.simulation->spell_flights().empty());
}

TEST_CASE("a creature casts nothing in a leap, and casts again once it has landed") {
    Battle battle;
    battle.add(start + Vec3{0.0F, 0.0F, 9000.0F}, first, monster,
               {.spell = spell::magic_missile, .strike = 1, .leap = 100});
    auto& leaper = battle.actor(first);
    leaper.pool.fill(0);
    REQUIRE(battle.comes_true(10.0F, [&] { return leaper.life.leaps(); }));
    leaper.pool.fill(1000);
    int frames_in_the_air = 0;
    for (; leaper.life.leaps(); ++frames_in_the_air) {
        CHECK(leaper.pool[0] == 1000);
        battle.live(frame);
    }
    CHECK(frames_in_the_air > 5);
    CHECK(battle.comes_true(5.0F, [&] { return leaper.pool[0] < 1000; }));
}
