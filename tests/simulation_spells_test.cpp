#include "field.h"
#include "flagged_events.h"
#include "script_builder.h"

#include "engine/data/spell_table.h"
#include "engine/model/world_transform.h"
#include "engine/simulation/npc_script.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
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
using simulation::HitReport;
using Kind = simulation::HitReport::Kind;

namespace {

namespace spell {
constexpr std::uint16_t magic_missile = 2;
constexpr std::uint16_t fireball = 3;
constexpr std::uint16_t heal = 4;
constexpr std::uint16_t fire_breath = 9;
constexpr std::uint16_t pain_sting = 13;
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
constexpr std::initializer_list<std::int32_t> hit_by_spell{478, 479};

// A field where people cast. Every spell is of level 1, takes half a second and needs the action 30.
struct Battle : Field {
    enum : std::uint16_t { scroll = 4, wand, shield };

    data::SpellTable spells;

    explicit Battle(bool steam = false, simulation::SceneEvents* events = nullptr) : Field(steam, {}, events) {
        for (std::uint16_t number = 1; number < 146; ++number) {
            spells.spells.push_back({.number = number,
                                     .level = 1,
                                     .purpose = number == spell::heal ? data::Spell::Heals : data::Spell::Attacks,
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
        simulation->set_spell_rules(spells, character_rules);
    }

    data::StatusEffects& on(std::uint32_t number) {
        return number == me ? character.status_effects : actor(number).life.status_effects;
    }
    void apply_spell(std::uint16_t number, std::uint32_t caster, std::uint32_t target) {
        const auto at = target == me ? simulation->player()->movement.feet() : actor(target).creature.position;
        simulation->apply_spell(number, caster, at + Vec3{0.0F, 800.0F, 0.0F}, target);
    }
    // Those of the sounds since the last call that have one of these numbers.
    std::vector<simulation::Simulation::SoundStart> heard(std::initializer_list<std::int32_t> numbers) {
        auto sounds = simulation->take_sounds();
        std::erase_if(sounds,
                      [&](const auto& sound) { return std::ranges::find(numbers, sound.number) == numbers.end(); });
        return sounds;
    }
    // Whether `happens` within so many seconds.
    template <typename Happens>
    bool happens_within(float seconds, Happens happens) {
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

TEST_CASE("a creature casts a missile that flies to the player and damages it, and what it casts takes from its pool") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        constexpr std::uint16_t chant = 105;
        std::array<formats::MonsterSoundRecord, 1> sounds;
        sounds[0].groups[rules::CreatureVoices::Casts].sounds = {chant};
        Battle battle(steam);
        battle.simulation->set_voices(rules::CreatureVoices(sounds));
        battle.add(start + ahead, first, monster, {.speed = 0, .spell = spell::magic_missile, .strike = 0, .sounds = 1});
        const auto before = battle.hit_points_of(first);
        REQUIRE(battle.happens_within(5.0F, [&] { return !battle.simulation->spell_flights().empty(); }));
        CHECK(battle.heard({chant}).size() == 1);
        CHECK(battle.character.hit_points == 100000);
        CHECK(battle.actor(first).pool[0] < 1000);
        CHECK(battle.happens_within(3.0F, [&] { return battle.character.hit_points < 100000; }));
        CHECK(battle.hit_points_of(first) == before);
    }
}

TEST_CASE("a blast damages those near the point where it arrives, but neither its caster nor those far off") {
    Battle battle;
    battle.add(start + ahead, first, monster, {.speed = 0, .strike = 0});
    battle.add(start + ahead + Vec3{900.0F, 0.0F, 0.0F}, second, monster, {.speed = 0, .strike = 0});
    battle.add(start + ahead + Vec3{9000.0F, 0.0F, 0.0F}, third, monster, {.speed = 0, .strike = 0});
    battle.apply_spell(spell::magic_missile, me, first);
    CHECK(battle.hit_points_of(first) < 1000);
    CHECK(battle.hit_points_of(second) < 1000);
    CHECK(battle.hit_points_of(third) == 1000);
    CHECK(battle.character.hit_points == 100000);
}

TEST_CASE("a missile of a summoned creature flies at its foe, and not at the player") {
    Battle battle;
    const auto foe = battle.add(start + ahead, first, monster, {.speed = 0, .strike = 0});
    const auto ally = battle.summon_one(beast, {.body_type = 2, .speed = 0, .spell = spell::magic_missile, .strike = 0});
    battle.actor(ally).life.set_position(start + Vec3{2500.0F, 0.0F, 0.0F});
    CHECK(battle.happens_within(10.0F, [&] { return battle.hit_points_of(foe) < 1000; }));
    CHECK(battle.target_of(ally) == foe);
    CHECK(battle.character.hit_points == 100000);
}

TEST_CASE("a staggered caster loses its spell in the Collector's Edition, and delays it in the Steam version") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Battle battle(steam);
        battle.add(start + ahead, first, monster,
                   {.hit_points = 1000, .speed = 0, .spell = spell::fireball, .strike = 0});
        auto& caster = battle.actor(first);
        REQUIRE(battle.happens_within(5.0F, [&] { return caster.life.casting().under_way(); }));
        for (int tries = 0; tries < 20 && caster.life.casting().under_way() && !steam; ++tries) {
            caster.be_hurt(40, false, true);
        }
        caster.be_hurt(40, false, true);
        CHECK(caster.life.casting().under_way() == steam);
        if (steam) {
            CHECK(battle.happens_within(3.0F, [&] { return !battle.simulation->spell_flights().empty(); }));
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
        REQUIRE(battle.happens_within(5.0F, casts));
        while (!battle.on(first).has(Condition::Frozen)) {
            battle.apply_spell(spell::freeze, me, first);
        }
        battle.live(2.0F * frame);
        CHECK(!casts());
        REQUIRE(battle.happens_within(60.0F, casts));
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
        battle.apply_spell(spell::fireball, me, first);
    }
    REQUIRE(battle.on(first).burn.left > 0.0F);
    const auto before = battle.hit_points_of(first);
    battle.heard({});
    CHECK(battle.happens_within(battle.on(first).burn.left, [&] { return battle.hit_points_of(first) < before; }));
    CHECK(battle.heard(hit_by_spell).size() == 1);
    while (battle.on(first).burn.left <= 0.0F) {
        battle.apply_spell(spell::fireball, me, first);
    }
    battle.apply_spell(spell::freeze, me, first);
    CHECK(battle.on(first).has(Condition::Frozen));
    CHECK(battle.on(first).burn.left == 0.0F);
}

TEST_CASE("vines hold a creature, a charmed one lets the player be, and a silenced one casts nothing") {
    Battle battle;
    battle.add(start + ahead, first, monster, {.strike = 0});
    battle.live(1.0F);
    battle.apply_spell(spell::vines, me, first);
    REQUIRE(battle.on(first).has(Condition::InVines));
    battle.live(0.5F);
    const auto at = battle.actor(first).creature.position;
    battle.live(1.0F);
    CHECK(battle.actor(first).creature.position == at);

    battle.add(start - ahead, second, monster, {}, 0.0F);
    REQUIRE(battle.happens_within(3.0F, [&] { return battle.target_of(second) == me; }));
    battle.apply_spell(spell::charm, me, second);
    REQUIRE(battle.on(second).has(Condition::Charmed));
    battle.live(1.0F);
    CHECK(!battle.target_of(second));
    battle.actor(second).be_hurt(1, true);
    battle.live(1.0F);
    CHECK(battle.target_of(second) == me);

    battle.add(start + Vec3{4000.0F, 0.0F, 0.0F}, third, monster,
               {.hit_points = 100000, .speed = 0, .spell = spell::magic_missile, .strike = 0}, 768.0F);
    battle.on(third).conditions[static_cast<std::size_t>(Condition::Silenced)] = 5.0F;
    CHECK(!battle.happens_within(4.5F, [&] { return !battle.simulation->spell_flights().empty(); }));
    CHECK(battle.happens_within(5.0F, [&] { return !battle.simulation->spell_flights().empty(); }));
}

TEST_CASE("a trap that goes off sends the missile of its effect from above its prop at the player") {
    using Result = rules::LockAttempt::Outcome;
    struct Missile {
        int effect;
        std::uint8_t kind;
        std::int32_t sound;
    };
    for (const auto& [effect, kind, sound] : {Missile{1, 115, 16}, Missile{6, 25, 11}, Missile{8, 115, 16},
                                              Missile{12, 111, 11}, Missile{13, 115, 16}}) {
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
        const auto effects = battle.simulation->effect_launches();
        REQUIRE(effects.size() == 1);
        CHECK(effects[0].kind == kind);
        CHECK_FALSE(effects[0].source);
        CHECK(effects[0].creature == me);
        CHECK(effects[0].from == place + Vec3{0.0F, 512.0F, 0.0F});
        CHECK(effects[0].to.y > start.y);
        const auto heard = battle.heard({11, 16});
        REQUIRE(heard.size() == 1);
        CHECK(heard[0].number == sound);
        CHECK(heard[0].from == effects[0].from);
        REQUIRE(effects[0].flight);
        CHECK(battle.simulation->spell_flights().flight(*effects[0].flight) != nullptr);
        CHECK(battle.happens_within(5.0F, [&] { return battle.character.hit_points < 100000; }));
    }
}

TEST_CASE("an event launches an effect at a prop, and one with a spell from the prop's bone damages who is before it") {
    constexpr std::uint32_t statue = 7;
    using formats::EventScripts;
    FlaggedEvents logic;
    logic.on_change(1, EventScripts::LaunchAtProp, {121, 0, 0, statue, 500});
    logic.on_change(2, EventScripts::LaunchFromProp, {25, 19, spell::fire_breath, statue, 512});
    logic.on_change(3, EventScripts::LaunchFromProp, {25, 19, spell::fire_breath, statue, 0});
    simulation::WorldFlags flags;
    simulation::SceneEvents events(0, logic.tables, logic.scripts, flags);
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
        const auto effects = battle.simulation->effect_launches();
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

TEST_CASE("a trap that is disarmed gives experience in Disarm Trap and Inspect, and Steam's Bash for Bash") {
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
        auto& character = battle.character;
        character.skills = {{disarm_trap, 1}, {inspect, 4}, {pick_locks, 1}, {bash, 1}};
        const auto check_result = [&](std::uint32_t chest, Result result) {
            character.skill_experience.clear();
            battle.simulation->use(chest, battle.now);
            const auto attempt = battle.simulation->take_attempt();
            REQUIRE(attempt);
            battle.simulation->conclude(*attempt, result);
            battle.simulation->conclude(*attempt, result);
        };

        check_result(1, Result::Missed);
        CHECK(character.skill_experience.empty());
        // 7 to 13 points for a trap of level 2, and none for a skill that is two levels above it.
        check_result(1, Result::Solved);
        CHECK(character.skill_experience[disarm_trap] >= 7);
        CHECK(character.skill_experience[disarm_trap] <= 13);
        CHECK(character.skill_experience.size() == 1);

        check_result(2, Result::Bashed);
        CHECK(character.skill_experience[bash] >= (steam ? 4 : 0));
        CHECK(character.skill_experience[bash] <= (steam ? 7 : 0));
        CHECK(character.skill_experience.size() == 1);

        check_result(4, Result::Solved);
        CHECK(character.skill_experience.empty());
    }
}

TEST_CASE("a lockpick that helped a player's own attempt loses one of its stack when the attempt is solved or fails, "
          "and the last one is gone from what the player carries") {
    using Result = rules::LockAttempt::Outcome;
    constexpr std::int32_t lockpicks = 1;
    constexpr std::int32_t potions = 2;
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        simulation::SceneTables tables;
        tables.traps.traps.push_back({.object = {1}, .effects = 1U << 8, .armed = true, .level = 2});
        const formats::EventScripts scripts;
        simulation::WorldFlags flags;
        simulation::SceneEvents events(0, tables, scripts, flags);
        Battle battle(steam, &events);
        battle.items.items[lockpicks - 1].category = ItemRecord::Tool;
        battle.items.items[potions - 1].category = ItemRecord::Potion;
        auto& carried = battle.character.carried;
        carried = {{.item = potions, .amount = 2}, {.item = lockpicks, .amount = 3}};
        battle.simulation->use(1, battle.now);
        const auto attempt = battle.simulation->take_attempt();
        REQUIRE(attempt);
        const auto left_after = [&](Result result, std::int32_t helper) {
            battle.simulation->conclude(*attempt, result, helper);
            const auto found = std::ranges::find(carried, lockpicks, &data::Character::Carried::item);
            return found != carried.end() ? found->amount : 0;
        };
        // A miss at a lock and a Bash use nothing, and neither does an attempt without a lockpick.
        CHECK(left_after(Result::Missed, lockpicks) == 3);
        CHECK(left_after(Result::BashFailed, lockpicks) == 3);
        CHECK(left_after(Result::Bashed, lockpicks) == 3);
        CHECK(left_after(Result::Failed, 0) == 3);
        CHECK(left_after(Result::Failed, lockpicks) == 2);
        CHECK(left_after(Result::Solved, lockpicks) == 1);
        // Another item that was chosen stays whole.
        CHECK(left_after(Result::Solved, potions) == 1);
        CHECK(carried.front().amount == 2);
        CHECK(left_after(Result::Solved, lockpicks) == 0);
        CHECK(carried.size() == 1);
    }
}

TEST_CASE("a stream does damage for as long as it touches, and one that drains heals its caster") {
    Battle battle;
    battle.add(start + Vec3{0.0F, 0.0F, 1500.0F}, first, monster, {.hit_points = 30000, .speed = 0, .strike = 0});
    const auto spit = [&](std::uint16_t number, std::uint8_t kind) {
        const auto from = start + Vec3{0.0F, 900.0F, 0.0F};
        REQUIRE(battle.simulation->spell_flights().launch(
            {kind, number, me, first, {}, from, from + Vec3{0.0F, 0.0F, 3000.0F}}));
    };
    spit(spell::fire_breath, 25);
    battle.live(4.0F);
    const auto hits = battle.heard(hit_by_spell);
    CHECK(std::ranges::any_of(hits, [](const auto& hit) { return hit.creature == first; }));
    CHECK(std::ranges::any_of(hits, [](const auto& hit) { return !hit.creature; }));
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

TEST_CASE("the player casts from a scroll, which is used up, and heals itself") {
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
        CHECK(battle.happens_within(4.0F, [&] { return battle.hit_points_of(first) < before; }));
        battle.actor(first).be_hurt(100000, true);
        battle.live(0.5F);
        CHECK(battle.character.experience > 0);

        battle.character.hit_points = 1;
        battle.apply_spell(spell::heal, me, me);
        CHECK(battle.character.hit_points > 1);
        CHECK(battle.character.hit_points <= rules::CombatRules(steam).max_hit_points(battle.character));
        battle.character.status_effects.conditions[static_cast<std::size_t>(Condition::Paralysed)] = 2.0F;
        battle.character.status_effects.held = 2.0F;
        CHECK(battle.simulation->caster_state().held);
        CHECK(battle.simulation->cast(0) == Refusal::Held);
        battle.live(2.5F);
        CHECK(!battle.simulation->caster_state().held);
    }
}

TEST_CASE("a cast is heard as the hand lights up, as the missile leaves and as it hits") {
    constexpr std::int32_t lights_up = 17;
    constexpr std::int32_t magic_missile_leaves = 16;
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Battle battle(steam);
        battle.add(start + ahead, first, monster, {.speed = 0, .strike = 0});
        battle.character.carried = {{.item = Battle::scroll}};
        battle.live(0.5F);
        const auto before = battle.hit_points_of(first);
        REQUIRE(battle.simulation->cast(0) == Refusal::None);
        REQUIRE(battle.happens_within(4.0F, [&] { return battle.hit_points_of(first) < before; }));
        const auto heard = battle.heard({lights_up, magic_missile_leaves, 478, 479});
        REQUIRE(heard.size() == 3);
        CHECK(heard[0].number == lights_up);
        CHECK(heard[0].creature == me);
        CHECK(heard[1].number == magic_missile_leaves);
        CHECK_FALSE(heard[1].creature);
        CHECK(heard[1].from->y > start.y);
        CHECK(heard[2].creature == first);
    }
}

TEST_CASE("whoever resists a spell is heard if the spell is for one alone") {
    Battle battle;
    battle.add(start + ahead, first, monster, {.speed = 0, .strike = 0});
    for (auto& race : battle.character_rules.races) {
        race.resistances.fill(100);
    }
    battle.apply_spell(spell::pain_sting, first, me);
    const auto heard = battle.heard(hit_by_spell);
    REQUIRE(heard.size() == 1);
    CHECK(heard[0].creature == me);
    battle.apply_spell(spell::magic_missile, first, me);
    CHECK(battle.heard(hit_by_spell).empty());
    CHECK(battle.character.hit_points == 100000);
}

TEST_CASE("an attack and a cast stop the natural healing of the Steam version for five seconds") {
    Battle battle(true);
    battle.character.attributes[data::Vitality] = 40;
    battle.character.hit_points = 10;
    battle.live(1.0F);
    CHECK(battle.character.hit_points > 10);

    SUBCASE("a cast at a foe") {
        battle.add(start + ahead, first, monster, {.speed = 0, .strike = 0});
        battle.character.carried = {{.item = Battle::scroll}};
        battle.live(0.5F);
        REQUIRE(battle.simulation->cast(0) == Refusal::None);
        const auto left = battle.character.hit_points;
        battle.live(4.5F);
        CHECK(battle.character.hit_points == left);
        battle.live(1.5F);
        CHECK(battle.character.hit_points > left);
    }
    SUBCASE("a cast at nobody, for as long as it takes") {
        battle.character.carried = {{.item = Battle::scroll}};
        REQUIRE(battle.simulation->cast(0) == Refusal::None);
        CHECK(!battle.simulation->player()->in_combat());
        const auto left = battle.character.hit_points;
        battle.live(0.4F);
        CHECK(battle.character.hit_points == left);
        battle.live(2.0F);
        CHECK(battle.character.hit_points > left);
    }
    SUBCASE("an attack on the player") {
        battle.add(start + Vec3{0.0F, 0.0F, 1000.0F}, first);
        CHECK(battle.happens_within(5.0F, [&] { return battle.simulation->player()->in_combat(); }));
    }
    SUBCASE("a spell at the player") {
        battle.add(start + ahead, first, monster, {.speed = 0, .spell = spell::magic_missile, .strike = 0});
        CHECK(battle.happens_within(5.0F, [&] { return battle.simulation->player()->in_combat(); }));
    }
}

TEST_CASE("the rules of natural healing change during play, and nothing saved up by the old ones is left") {
    Battle battle;
    battle.character.attributes[data::Vitality] = 40;
    battle.character.hit_points = rules::CombatRules(false).max_hit_points(battle.character);
    battle.live(3.0F);
    CHECK(battle.simulation->player()->healing_clock > 2.0F);
    battle.character.hit_points = 10;
    battle.simulation->set_rulesets({.steam_healing = true});
    CHECK(battle.simulation->player()->healing_clock == 0.0F);
    battle.live(1.0F);
    const auto left = battle.character.hit_points;
    CHECK(left > 10);
    battle.simulation->set_rulesets({});
    battle.live(3.0F);
    CHECK(battle.character.hit_points == left);
}

TEST_CASE("the natural healing of the Steam version goes on through drowning and burning, unless damage stops it") {
    for (const bool damage_stops_healing : {false, true}) {
        CAPTURE(damage_stops_healing);
        bool under_water = false;
        data::SpellTable spells;
        Field field(true, [&](const Vec3&) { return under_water; });
        field.simulation->set_spell_rules(spells, field.character_rules);
        field.simulation->set_damage_stops_healing(damage_stops_healing);
        field.character.attributes[data::Vitality] = 40;
        const auto most = rules::CombatRules(true).max_hit_points(field.character);
        // Whether the player regains any hit points in the seconds after its first loss.
        const auto heals_wounded = [&](float seconds) {
            field.character.hit_points = most;
            bool hurt = false;
            bool healed = false;
            for (float left = seconds; left > 0.0F; left -= frame) {
                const auto before = field.character.hit_points;
                field.live(frame);
                hurt = hurt || field.character.hit_points < before;
                healed = healed || field.character.hit_points > before;
            }
            CHECK(hurt);
            return healed;
        };

        field.character.status_effects.burn = {.left = 4.0F, .strength = 3, .place = {}, .size = 512.0F};
        CHECK(heals_wounded(4.0F) == !damage_stops_healing);
        CHECK(!field.simulation->player()->in_combat());

        field.live(6.0F);
        under_water = true;
        field.character.under_water_for = 1000.0F;
        CHECK(heals_wounded(8.5F) == !damage_stops_healing);

        under_water = false;
        field.live(6.0F);
        field.character.status_effects.poison = 5;
        CHECK(!heals_wounded(10.0F));
    }
}

TEST_CASE("a magic weapon shoots its spell in the hand of the player and of a creature") {
    Battle battle;
    battle.add(start + ahead, first, monster, {.speed = 0, .strike = 0});
    battle.character.carried = {{.item = Battle::wand, .worn = true}};
    battle.character.ranged_in_hand = true;
    battle.simulation->set_steering({.strikes = true});
    CHECK(battle.happens_within(3.0F, [&] { return battle.hit_points_of(first) < 1000; }));

    Battle other;
    other.add(start + ahead, first, monster, {.speed = 0, .bow = Battle::wand});
    CHECK(other.happens_within(8.0F, [&] { return !other.simulation->spell_flights().empty(); }));
    CHECK(other.simulation->missiles().empty());
    CHECK(other.happens_within(3.0F, [&] { return other.character.hit_points < 100000; }));
}

TEST_CASE("item 215 in the hand of the NPC of script 102 shows effect 21 on the NPC of script 103 once its script has "
          "it attack, hurts nobody, and is only heard without that NPC") {
    constexpr std::uint16_t rod = 215;
    constexpr std::uint8_t delays = 0x21;
    constexpr std::uint8_t equips = 0x6A;
    constexpr std::uint8_t fights_foe = 0x2B;
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const auto add_bearer = [&](Battle& battle) {
            battle.items.items.resize(rod);
            auto& shoots = battle.items.items[rod - 1U];
            shoots.category = ItemRecord::Weapon;
            shoots.kind = 3;
            shoots.charge_type = 6;
            return ScriptBuilder().then(equips, {rod, 1}).then(delays, {1000}).then(fights_foe);
        };
        const auto add = [&](Battle& battle, std::uint32_t number, std::int32_t script_number,
                             const ScriptBuilder& script, const Vec3& feet) {
            level::Creature creature;
            creature.kind = monster;
            creature.position = feet;
            creature.number = number;
            formats::MonsterRecord kind;
            kind.hit_points = {0, 0, 1000};
            REQUIRE(battle.simulation->add_creature(
                creature, kind, simulation::NpcScript(script.code, 0, script_number), battle.actions));
        };
        Battle battle(steam);
        add(battle, first, 102, add_bearer(battle), start + ahead);
        add(battle, second, 103, ScriptBuilder().then(delays, {60000}), start + ahead + Vec3{3000.0F, 0.0F, 0.0F});
        battle.live(0.5F);
        const auto whole = battle.hit_points_of(second);
        CHECK(battle.actor(first).creature.weapon == rod);
        CHECK(battle.actor(first).magic_weapon() == 6);
        std::optional<simulation::Simulation::EffectLaunch> shown;
        const auto is_shown = [&] {
            for (const auto& launch : battle.simulation->effect_launches()) {
                if (launch.kind == 21) {
                    shown = launch;
                }
            }
            return shown.has_value();
        };
        CHECK(!battle.happens_within(1.0F, is_shown));
        REQUIRE(battle.happens_within(1.0F, is_shown));
        CHECK(shown->creature == second);
        CHECK(shown->source == first);
        CHECK(battle.heard({41}).size() == 1);
        CHECK(battle.target_of(first) == second);
        battle.live(2.0F);
        CHECK(battle.hit_points_of(second) == whole);
        CHECK(battle.character.hit_points == 100000);

        Battle alone(steam);
        add(alone, first, 102, add_bearer(alone), start + ahead);
        alone.live(2.5F);
        CHECK(alone.heard({4, 41}).size() == 1);
        CHECK(alone.simulation->spell_flights().empty());
    }
}

TEST_CASE("a magic weapon of the Steam version shoots at the target only, and that of the Collector's Edition at the foe "
          "ahead") {
    for (const bool steam : {false, true}) {
        for (const bool has_any_target : {false, true}) {
            CAPTURE(steam);
            CAPTURE(has_any_target);
            Battle battle(steam);
            battle.add(start + Vec3{3000.0F, 0.0F, 4000.0F}, first, monster, {.speed = 0, .strike = 0});
            battle.character.carried = {{.item = Battle::wand, .worn = true}};
            battle.character.ranged_in_hand = true;
            battle.live(frame);
            REQUIRE(battle.simulation->player()->foe() == first);
            if (has_any_target) {
                battle.simulation->player()->target = first;
            }
            const auto before = battle.hit_points_of(first);
            battle.simulation->set_steering({.strikes = true});
            CHECK(battle.happens_within(3.0F, [&] { return battle.hit_points_of(first) < before; }) ==
                  (!steam || has_any_target));
        }
    }
}

TEST_CASE("a spell that the player casts at the foe ahead makes it the target of the Steam version") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Battle battle(steam);
        battle.add(start + ahead, first, monster, {.speed = 0, .strike = 0});
        battle.character.carried = {{.item = Battle::scroll}};
        battle.live(0.5F);
        REQUIRE((battle.simulation->target() != nullptr) == !steam);
        REQUIRE(battle.simulation->cast(0) == Refusal::None);
        CHECK(battle.simulation->target() != nullptr);
        battle.simulation->player()->movement.face(512.0F);
        battle.live(frame);
        CHECK((battle.simulation->target() != nullptr) == steam);
    }
}

TEST_CASE("the player of the Steam version loses its target when it kills another creature, and not when somebody else "
          "does") {
    for (const bool is_by_player : {false, true}) {
        CAPTURE(is_by_player);
        Battle battle(true);
        battle.add(start + ahead, first, monster, {.hit_points = 1, .speed = 0, .strike = 0});
        battle.add(start - ahead, second, monster, {.speed = 0, .strike = 0});
        battle.add(start - ahead - ahead, third, monster, {.body_type = 2, .speed = 0, .strike = 0});
        battle.simulation->player()->target = second;
        battle.live(frame);
        REQUIRE(battle.simulation->target() != nullptr);
        battle.apply_spell(spell::magic_missile, is_by_player ? me : third, first);
        REQUIRE(battle.actor(first).life.dead());
        CHECK((battle.simulation->target() == nullptr) == is_by_player);
    }
}

TEST_CASE("a magic weapon shoots at the foe of a creature that has just healed another, and in the Steam version keeps "
          "the creature from staggering") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Battle battle(steam);
        battle.add(start + ahead, first, monster, {.speed = 0, .bow = Battle::wand});
        battle.actor(first).casts_on = first;
        const auto& casting = battle.actor(first).life.casting();
        REQUIRE(battle.happens_within(8.0F, [&] { return casting.under_way(); }));
        CHECK(casting.is_steady() == steam);
        CHECK(battle.happens_within(4.0F, [&] { return battle.character.hit_points < 100000; }));
        CHECK(battle.hit_points_of(first) >= 1000);
    }
}

TEST_CASE("no creature begins a cast while an NPC talks with the player") {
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
    // The NPC greets the player too, and so says all of it twice.
    const auto script = ScriptBuilder().then(talk, {1}).then(delay, {8000}).then(talk, {0});
    REQUIRE(battle.simulation->add_creature(creature, kind, simulation::NpcScript(script.code, 0, 0), battle.actions));
    battle.live(1.0F);
    REQUIRE(battle.actor(second).life.script()->talks());
    auto& caster = battle.actor(first);
    caster.pool.fill(1000);
    CHECK(!battle.happens_within(6.0F, [&] { return caster.pool[0] < 1000; }));
    CHECK(battle.happens_within(20.0F, [&] { return caster.pool[0] < 1000; }));
}

TEST_CASE("a spell that is being cast leaves and flies while the creatures are held, and none begins another cast") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Battle battle(steam);
        battle.add(start + ahead, first, monster, {.speed = 0, .spell = spell::magic_missile, .strike = 0});
        const auto& caster = battle.actor(first);
        REQUIRE(battle.happens_within(20.0F, [&] { return caster.life.casting().under_way(); }));
        battle.simulation->hold_creatures(true);
        battle.live(5.0F);
        CHECK(battle.character.hit_points < 100000);
        CHECK(!battle.happens_within(10.0F, [&] { return caster.life.casting().under_way(); }));
        battle.simulation->hold_creatures(false);
        CHECK(battle.happens_within(20.0F, [&] { return caster.life.casting().under_way(); }));
    }
}

TEST_CASE("the conditions and the poison of a held creature stand still, but neither its statuses and its fire nor the "
          "poison of the player") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Battle battle(steam);
        battle.add(start + ahead, first, monster, {.hit_points = 30000, .speed = 0, .strike = 0});
        auto& on = battle.on(first);
        on.statuses.push_back({Status::Hated, 2.0F});
        on.conditions[static_cast<std::size_t>(Condition::Paralysed)] = on.held = 3.0F;
        on.burn.left = 30.0F;
        on.burn.strength = 10;
        on.burn.size = 512.0F;
        on.poison = battle.on(me).poison = 5;
        on.next_poison = battle.on(me).next_poison = 1.0F;
        const auto hit_points = battle.hit_points_of(first);
        battle.simulation->hold_creatures(true);
        battle.live(4.0F);
        CHECK(!on.has(Status::Hated));
        CHECK(battle.hit_points_of(first) < hit_points);
        CHECK(on.has(Condition::Paralysed));
        CHECK(on.held == 3.0F);
        CHECK(on.next_poison == 1.0F);
        CHECK(battle.character.hit_points < 100000);
        battle.simulation->hold_creatures(false);
        battle.live(4.0F);
        CHECK(!on.has(Condition::Paralysed));
        CHECK(on.next_poison != 1.0F);
    }
}

TEST_CASE("the player drinks nothing while damage delays its cast, and within a second of one, in the Steam version") {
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
    const auto& player = *battle.simulation->player();
    for (int n = 0; n < 60 && !player.can_use_items(); ++n) {
        battle.apply_spell(spell::magic_missile, first, me);
        battle.live(frame);
    }
    REQUIRE(player.can_use_items());
    REQUIRE(player.casting().is_held());
    CHECK(!battle.simulation->use_item(0));
    CHECK(battle.happens_within(1.0F, [&] { return battle.simulation->use_item(0); }));
    CHECK(!player.casting().is_held());

    battle.character.carried = {{.item = number, .amount = 1}};
    battle.simulation->player()->cast({.steady_seconds = 1.0F});
    CHECK(battle.simulation->caster_state().on_cooldown);
    CHECK(!battle.simulation->use_item(0));
    CHECK(battle.happens_within(1.5F, [&] { return battle.simulation->use_item(0); }));
}

TEST_CASE("a player that goes to another level leaves its casts, its charge and the flying spells behind") {
    Battle battle(true);
    const auto foe = battle.add(start + ahead, first, monster, {.speed = 0, .strike = 0});
    battle.character.carried = {{.item = Battle::scroll, .amount = 2}};
    battle.live(0.5F);
    REQUIRE(battle.simulation->cast(0) == Refusal::None);
    battle.simulation->end_casts();
    battle.live(3.0F);
    CHECK(battle.hit_points_of(foe) >= 1000);

    REQUIRE(battle.simulation->cast(0) == Refusal::None);
    REQUIRE(battle.happens_within(2.0F, [&] { return !battle.simulation->spell_flights().empty(); }));
    battle.simulation->apply_spell(spell::charge, me, battle.actor(foe).creature.position, foe);
    battle.simulation->end_casts();
    CHECK(battle.simulation->spell_flights().empty());
    battle.live(3.0F);
    CHECK(battle.hit_points_of(foe) >= 1000);
    CHECK(battle.simulation->player()->movement.feet() == start);
}

TEST_CASE("a creature with the Anti-Magic Shield sends a missile back while its guard is up") {
    Battle battle;
    battle.apply_spell(spell::anti_magic, me, me);
    REQUIRE(battle.character.status_effects.has(Status::AntiMagicShield));
    battle.add(start + ahead, first, monster,
               {.hit_points = 100000, .speed = 0, .spell = spell::magic_missile, .strike = 0});
    battle.character.carried = {{.item = Battle::shield, .worn = true}};
    battle.simulation->set_steering({.blocks = true});
    CHECK(battle.happens_within(8.0F, [&] { return battle.hit_points_of(first) < 100000; }));
    CHECK(battle.character.hit_points == 100000);
}

TEST_CASE("vengeance reflects a part of the damage of a spell and of an attack") {
    Battle battle(true);
    battle.add(start + ahead, first, monster, {.hit_points = 100000, .speed = 0, .strike = 0});
    battle.apply_spell(spell::vengeance, me, me);
    REQUIRE(battle.character.status_effects.has(Status::Vengeance));
    battle.apply_spell(spell::magic_missile, first, me);
    CHECK(battle.character.hit_points < 100000);
    const auto after_spell = battle.hit_points_of(first);
    CHECK(after_spell < 100000);

    battle.add(start - Vec3{0.0F, 0.0F, 1200.0F}, second, monster, {.hit_points = 100000}, 0.0F);
    CHECK(battle.happens_within(10.0F, [&] { return battle.hit_points_of(second) < 100000; }));
}

namespace {

// What the game shows of the hits over `seconds`. In each frame the damage has to be what `hurt` lost, and the last
// report has to say what it has left.
std::vector<HitReport> shown_hits(Battle& battle, float seconds, std::uint32_t hurt) {
    const auto hit_points = [&] { return hurt == me ? battle.character.hit_points : battle.hit_points_of(hurt); };
    std::vector<HitReport> shown;
    for (float left = seconds; left > 0.0F; left -= frame) {
        const auto before = hit_points();
        battle.live(frame);
        const auto reports = battle.simulation->take_hit_reports();
        std::int32_t lost = 0;
        for (const auto& report : reports) {
            CHECK(report.on == hurt);
            lost += report.amount;
        }
        CHECK(lost == before - hit_points());
        if (!reports.empty()) {
            CHECK(reports.back().left == hit_points());
        }
        shown.insert(shown.end(), reports.begin(), reports.end());
    }
    return shown;
}

std::ptrdiff_t count_reports(const std::vector<HitReport>& reports, HitReport::Kind kind) {
    return std::ranges::count(reports, kind, &HitReport::kind);
}

} // namespace

TEST_CASE("the game shows the damage of the player's attacks, and the Steam version also their misses and what is "
          "critical") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Battle battle(steam);
        battle.items.items[Battle::club - 1U].reach = 1536;
        battle.add(start + Vec3{0.0F, 0.0F, 1200.0F}, first, monster, {.hit_points = 30000, .speed = 0, .strike = 0});
        std::vector<HitReport> shown;
        for (int i = 0; i < 400; ++i) {
            battle.actor(first).life.set_position(start + Vec3{0.0F, 0.0F, 1200.0F});
            battle.simulation->set_steering({.strikes = true});
            const auto now = shown_hits(battle, 0.25F, first);
            shown.insert(shown.end(), now.begin(), now.end());
        }
        CHECK(count_reports(shown, Kind::Damage) > 10);
        CHECK((count_reports(shown, Kind::Missed) > 0) == steam);
        CHECK(std::ranges::any_of(shown, &HitReport::critical) == steam);
        const auto max = battle.actor(first).max_hit_points();
        CHECK(std::ranges::all_of(shown, [&](const HitReport& report) {
            return report.by == me && (report.kind == Kind::Damage) == (report.amount > 0) &&
                   report.max_hit_points == max;
        }));
    }
}

TEST_CASE("a killing blow shows as critical, with the damage of the attack and nothing left") {
    constexpr std::uint8_t killing_blow = 13;
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Battle battle(steam);
        auto& club = battle.items.items[Battle::club - 1U];
        club.reach = 1536;
        club.damage = {0, 0, 5};
        club.hit_effects[0] = {killing_blow, 100, 0};
        battle.add(start + Vec3{0.0F, 0.0F, 1200.0F}, first, monster, {.hit_points = 100, .speed = 0, .strike = 0});
        std::vector<HitReport> shown;
        REQUIRE(battle.happens_within(60.0F, [&] {
            battle.actor(first).life.set_position(start + Vec3{0.0F, 0.0F, 1200.0F});
            battle.simulation->set_steering({.strikes = true});
            shown = battle.simulation->take_hit_reports();
            return battle.actor(first).life.dead();
        }));
        REQUIRE(!shown.empty());
        CHECK(shown.back().critical);
        CHECK(shown.back().left == 0);
        CHECK(shown.back().amount > 0);
        CHECK(shown.back().amount < 50);
    }
}

TEST_CASE("the Steam version shows the damage that creatures do to the player, and nobody sees what they do to each "
          "other") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Battle battle(steam);
        battle.character.status_effects.statuses = {{Status::DivineAura, 1000.0F}};
        battle.character.status_effects.aura = 5;
        battle.add(start + Vec3{0.0F, 0.0F, 1200.0F}, first, monster, {.speed = 0});
        if (steam) {
            CHECK(count_reports(shown_hits(battle, 20.0F, me), Kind::Damage) > 0);
        }
        battle.live(10.0F);
        CHECK(battle.character.hit_points < 100000);
        battle.simulation->take_hit_reports();
        battle.send_player_away();
        const auto ally = battle.summon_one(beast, {.body_type = 2, .hit_points = 30000});
        battle.actor(ally).life.set_position(battle.actor(first).creature.position + Vec3{0.0F, 0.0F, 1200.0F});
        battle.live(0.1F);
        battle.simulation->take_hit_reports();
        const auto before = battle.hit_points_of(ally);
        CHECK(battle.happens_within(20.0F, [&] { return battle.hit_points_of(ally) < before; }));
        CHECK(battle.simulation->take_hit_reports().empty());
    }
}

TEST_CASE("a spell shows its damage as an attack does, and what nobody casts, burning and poison show none") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Battle battle(steam);
        battle.add(start + ahead, first, monster, {.hit_points = 30000, .speed = 0, .strike = 0});
        battle.add(start + ahead * 3.0F, second, monster, {.hit_points = 30000, .speed = 0, .strike = 0});
        const auto reports_of = [&](std::optional<std::uint32_t> by, std::uint32_t on) {
            const auto at = on == me ? start : battle.actor(on).creature.position;
            battle.simulation->apply_spell(spell::magic_missile, by, at + Vec3{0.0F, 800.0F, 0.0F}, on);
            return battle.simulation->take_hit_reports();
        };
        const auto max = battle.actor(first).max_hit_points();
        const auto mine = reports_of(me, first);
        const auto left = battle.hit_points_of(first);
        CHECK(left < max);
        CHECK(mine == std::vector<HitReport>{{Kind::Damage, me, first, max - left, left, max, false}});
        CHECK(reports_of(first, me).size() == (steam ? 1 : 0));
        CHECK(reports_of(first, second).empty());
        CHECK(battle.hit_points_of(second) < battle.actor(second).max_hit_points());
        CHECK(reports_of(std::nullopt, first).empty());
        CHECK(battle.hit_points_of(first) < left);

        const auto before = battle.hit_points_of(first);
        battle.on(first).burn.left = 10.0F;
        battle.on(first).burn.strength = 10;
        battle.on(first).poison = 5;
        battle.live(8.0F);
        CHECK(battle.hit_points_of(first) < before);
        CHECK(battle.simulation->take_hit_reports().empty());
    }
}

TEST_CASE("the Steam version shows a healing in full, and not what comes back with time") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Battle battle(steam);
        battle.character.attributes[data::Vitality] = 40;
        const int max = rules::CombatRules(steam).max_hit_points(battle.character);
        battle.character.hit_points = max;
        battle.apply_spell(spell::heal, me, me);
        const auto shown = battle.simulation->take_hit_reports();
        REQUIRE(shown.size() == (steam ? 1 : 0));
        if (steam) {
            CHECK(shown == std::vector<HitReport>{{Kind::Healed, me, me, shown.front().amount, max, max, false}});
            CHECK(shown.front().amount > 0);
        }
        battle.character.hit_points = 1;
        battle.live(20.0F);
        CHECK(battle.character.hit_points > 1);
        CHECK(battle.simulation->take_hit_reports().empty());
    }
}

TEST_CASE("a shield that spits shows the damage that it does to whom it blocks") {
    // The Steam version, where the guard stays up while it is held.
    Battle battle(true);
    battle.character.status_effects.statuses = {{Status::SpittingShield, 1000.0F}};
    battle.character.carried = {{.item = Battle::shield, .worn = true}};
    battle.add(start + Vec3{0.0F, 0.0F, 1200.0F}, first, monster, {.hit_points = 30000});
    battle.simulation->set_steering({.blocks = true});
    battle.live(1.0F);
    battle.simulation->take_hit_reports();
    CHECK(count_reports(shown_hits(battle, 20.0F, first), Kind::Damage) > 0);
    CHECK(battle.character.hit_points == 100000);
}

TEST_CASE("a creature that the player possesses fights for it for half a minute") {
    Battle battle(true);
    battle.character.level = 60;
    battle.add(start + ahead, first, monster, {.speed = 0});
    battle.add(start + ahead + Vec3{0.0F, 0.0F, 1200.0F}, second, monster, {.body_type = 2, .speed = 0});
    for (int i = 0; i < 200 && !battle.on(first).owner; ++i) {
        battle.apply_spell(spell::possession, me, first);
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

TEST_CASE("a player that charges runs at its target until the two touch, and no further than what is in the way") {
    Battle battle(true);
    const auto foe = battle.add(start + Vec3{7000.0F, 0.0F, 7000.0F}, first, monster, {.speed = 0, .strike = 0});
    const auto& player = battle.simulation->player()->movement;
    battle.simulation->apply_spell(spell::charge, me, battle.actor(foe).creature.position, foe);
    battle.live(0.2F);
    CHECK(battle.from_player(foe) == doctest::Approx(9899.0F - 0.2F * 24576.0F).epsilon(0.05));
    CHECK(player.heading() == doctest::Approx(128.0F));
    battle.live(0.5F);
    const float apart = battle.from_player(foe) - player.body().radius - battle.actor(foe).life.record_radius();
    CHECK(apart >= -1.0F);
    CHECK(apart < 256.0F);
    const auto at = player.feet();
    battle.live(0.5F);
    CHECK(player.feet() == at);

    battle.add(start + Vec3{7000.0F, 0.0F, -7000.0F}, second, monster, {.speed = 0, .strike = 0});
    battle.simulation->apply_spell(spell::charge, me, {}, second);
    battle.actor(second).be_hurt(100000, false);
    battle.live(1.0F);
    CHECK(player.feet() == at);
}

TEST_CASE("the Blessed Spirit heals the player, and the pool of a creature fills again") {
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
    battle.actor(first).life.side_with_player(true);
    CHECK(battle.happens_within(5.0F, [&] { return battle.character.hit_points > 1; }));
    const auto left = battle.actor(first).pool;
    CHECK(std::ranges::count(left, 0) == 1);
    battle.character.hit_points = rules::CombatRules(false).max_hit_points(battle.character);
    battle.live(16.0F);
    CHECK(std::ranges::count(battle.actor(first).pool, 0) == 0);
}

TEST_CASE("an NPC casts the spell that its script says at its target") {
    constexpr std::uint8_t casts_spell = 0x2A;
    constexpr std::uint8_t fights_foe = 0x2B;
    Battle battle;
    level::Creature creature;
    creature.body_type = 1;
    creature.position = start + ahead;
    creature.heading = 512.0F;
    creature.number = first;
    formats::MonsterRecord kind;
    kind.hit_points = {0, 0, 100};
    kind.magic.fill(1);
    const auto script = ScriptBuilder().then(fights_foe).then(casts_spell, {spell::magic_missile});
    REQUIRE(battle.simulation->add_creature(creature, kind, simulation::NpcScript(script.code, 0, 0), battle.actions));
    const auto held = [&](float seconds) {
        auto& on = battle.on(first);
        on.conditions[static_cast<std::size_t>(Condition::Paralysed)] = on.held = seconds;
    };
    SUBCASE("at once") {
        CHECK(battle.happens_within(3.0F, [&] { return battle.character.hit_points < 100000; }));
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
    level::GroundItem dropped;
    dropped.item = number;
    dropped.position = start;
    battle.simulation->add_items(std::array{dropped});
    REQUIRE(battle.simulation->items().all().size() == 1);
    CHECK(!battle.simulation->pick_up(battle.simulation->items().all().front().id));
    const auto heard = battle.heard({14});
    REQUIRE(heard.size() == 1);
    CHECK(heard[0].from == start);
    CHECK(battle.character.hit_points < 100000);
    CHECK(battle.hit_points_of(first) < 1000);
    CHECK(battle.hit_points_of(second) == 1000);
}

TEST_CASE("the statuses and the casts of the player show") {
    Battle battle;
    CHECK(battle.simulation->status_visuals().empty());
    CHECK(battle.simulation->hand_emitters().empty());
    battle.apply_spell(spell::rune_shield, me, me);
    REQUIRE(battle.character.status_effects.has(Status::RuneShield));
    const auto effects = battle.simulation->status_visuals();
    REQUIRE(!effects.empty());
    CHECK(effects.front().creature == me);
    battle.live(120.0F);
    CHECK(battle.simulation->status_visuals().empty());
}

TEST_CASE("the lit claws of a creature show on its hands until its attack is over or it dies") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Battle battle(steam);
        battle.items.items[Battle::club - 1U].attack_flags = ItemRecord::Claw;
        const Vec3 beside_player{0.0F, 0.0F, 1000.0F};
        const auto shown = [&] { return battle.simulation->hand_emitters(); };
        const auto lit = [&] { return !shown().empty(); };
        const auto light_up_count = [&] { return battle.heard({17}).size(); };
        const auto dark = [&] { return shown().empty(); };

        battle.add(start + beside_player, first, monster, {.body_type = 12});
        REQUIRE(battle.happens_within(10.0F, lit));
        CHECK(shown() == std::vector<simulation::HandEmitter>{{first, level::RightHand, 50, {95}}});
        CHECK(battle.happens_within(10.0F, dark));
        CHECK(light_up_count() == 1);
        REQUIRE(battle.happens_within(10.0F, lit));
        battle.actor(first).be_hurt(100000, false);
        CHECK(shown().empty());
        CHECK(light_up_count() == 1);

        battle.add(start - beside_player, second, monster, {.body_type = 85}, 0.0F);
        REQUIRE(battle.happens_within(10.0F, lit));
        CHECK(shown() == std::vector<simulation::HandEmitter>{{second, level::RightHand, 74, {9, 10, 11}},
                                                              {second, level::LeftHand, 74, {9, 10, 11}}});
        CHECK(light_up_count() == 2);
    }
}

TEST_CASE("a spell does nothing to the dead, and nothing where nobody casts") {
    Battle battle;
    battle.add(start + ahead, first, monster, {.speed = 0, .strike = 0});
    battle.actor(first).be_hurt(100000, false);
    battle.apply_spell(spell::vines, me, first);
    battle.apply_spell(spell::magic_missile, me, first);
    CHECK(!battle.on(first).has(Condition::InVines));

    Field field;
    field.add(start + ahead, first, monster, {.speed = 0, .spell = spell::magic_missile, .strike = 0});
    field.simulation->apply_spell(spell::magic_missile, me, start + ahead, first);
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
    REQUIRE(battle.happens_within(10.0F, [&] { return leaper.life.leaps(); }));
    leaper.pool.fill(1000);
    int frames_in_air = 0;
    for (; leaper.life.leaps(); ++frames_in_air) {
        CHECK(leaper.pool[0] == 1000);
        battle.live(frame);
    }
    CHECK(frames_in_air > 5);
    CHECK(battle.happens_within(5.0F, [&] { return leaper.pool[0] < 1000; }));
}
