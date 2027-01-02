#include "engine/simulation/hit_effects.h"
#include "engine/simulation/simulation.h"

#include "engine/level/gear.h"
#include "engine/rules/dice.h"
#include "engine/rules/inventory.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

// How the player and the creatures cast, and what their spells do to whom (docs/systems/spells.md).
namespace odl::simulation {

using data::Condition;
using data::Status;
using formats::Vec3;

namespace {


bool are_foes_of(rules::SpellEffect::Whom whom) {
    using Whom = rules::SpellEffect::Whom;
    return whom == Whom::Foes || whom == Whom::ByMind || whom == Whom::ByMindOfBoth;
}

Vec3 middle_of(const Side& side) { return side.feet + Vec3{0.0F, side.height / 2.0F, 0.0F}; }

// 1.5C `0041e8c0`, Steam `0042f9d0`.
bool has_impact_sound(std::uint16_t stream) {
    constexpr std::array heard{1, 9, 18, 73, 129};
    return std::ranges::find(heard, int{stream}) != heard.end();
}

// `direction` with its heading turned by `units` of angle.
Vec3 turned(const Vec3& direction, float units) {
    const auto flat = direction_of(heading_towards({}, direction) + units) * std::hypot(direction.x, direction.z);
    return {flat.x, direction.y, flat.z};
}

// The textures that these kinds of emitter have on a hand, in place of their own.
decltype(HandEmitter::textures) textures_of(std::uint8_t emitter) {
    switch (emitter) {
    case 50: return {95};
    case 58: return {110, 106};
    case 60: return {30};
    case 74: return {9, 10, 11};
    case 85: return {126};
    default: return {};
    }
}

} // namespace

rules::CasterState Simulation::caster_state() const {
    // Steam `0056dee0`.
    constexpr float touch_reach = 512.0F;
    if (!player_ || player_->character == nullptr) {
        return {.busy = true};
    }
    const auto& on = player_->character->status_effects;
    const auto player = player_->to_target();
    const auto target = std::ranges::find_if(
        actors_, [&](const Actor& actor) { return actor.creature.number == player_->foe(); });
    const bool has_any_target = target != actors_.end();
    return {.held = rules::is_helpless(on),
            .silenced = on.has(Condition::Silenced),
            .ill = on.has(Condition::Ill),
            .busy = !player_->can_use_items(),
            .on_cooldown = player_->casting().is_steady() || player_->casting().is_held(),
            .in_combat = player_->in_combat(),
            .has_any_target = has_any_target,
            .target_in_reach = has_any_target && target->life.hit_score_from(
                                                   player, heading_towards(player.feet, target->creature.position),
                                                   touch_reach, paths_)};
}

rules::Refusal Simulation::cast(std::size_t place) {
    if (!spell_book_ || !player_ || player_->character == nullptr) {
        return rules::Refusal::Busy;
    }
    auto& character = *player_->character;
    const auto* spell =
        place < character.carried.size() ? spell_book_->spell_of(character.carried[place]) : nullptr;
    if (spell == nullptr) {
        return rules::Refusal::NoCharge;
    }
    const auto& item = items_->item(static_cast<std::size_t>(character.carried[place].item));
    const auto now = caster_state();
    if (const auto refusal = spell_book_->cast(character, place, now, random_); refusal != rules::Refusal::None) {
        return refusal;
    }
    // Steam `004b3ab0`. In the Collector's Edition the two are always the same.
    player_->target = player_->foe();
    const auto& on = character.status_effects;
    const bool steam = combat_rules_->is_steam_version();
    const auto& effect = spell_rules_->effect(spell->number);
    const auto power = spell_caster(Combatant{}, effect);
    const rules::Caster caster{.steam_version = steam,
                               .is_player = true,
                               .body_type = player_->body_type(),
                               .is_from_potion = item.category == data::ItemRecord::Potion,
                               .time_ms = static_cast<int>(item.use_time_ms),
                               .levels_above = static_cast<float>(spell_rules_->surplus(effect, power)) *
                                               rules::Spells::multiplier(power),
                               .quick = on.has(steam ? Status::Flash : Status::Quickened)};
    stop_hiding({});
    if (now.has_any_target && spell->number != rules::sneak) {
        player_->enter_combat();
    }
    const bool is_by_skill = steam || item.use_effect == data::ItemRecord::AttackSpell;
    const auto cast =
        is_by_skill ? std::optional(rules::cast_of(*spell, caster, random_)) : rules::invoked_cast_of(*spell, caster);
    if (is_by_skill) {
        add_skill_experience(*spell, *cast);
    }
    if (cast) {
        player_->cast(*cast);
        start_sound_of({}, cast->sound);
    }
    return rules::Refusal::None;
}

// Steam `00433a50`. The Collector's Edition gives no skill experience for a spell.
void Simulation::add_skill_experience(const data::Spell& spell, const rules::Cast& cast) {
    constexpr int max_level_gap = 10;
    using At = rules::Launch::At;
    if (!growth_ || !combat_rules_->is_steam_version()) {
        return;
    }
    auto& character = *player_->character;
    const bool is_at_foe = !cast.launches.empty() &&
                           (cast.launches.front().at == At::Target || cast.launches.front().at == At::Enemy);
    const auto* foe = is_at_foe ? actor_with(player_->to_target().foe.value_or(0)) : nullptr;
    const int level = foe != nullptr ? foe->level() : is_at_foe ? 0 : character.level;
    if (character.level - level < max_level_gap) {
        growth_->add_skill_experience(character, static_cast<std::size_t>(spell_book_->skill_for(spell)),
                                      spell.level / 2 + 2 + rules::below(random_, spell.level + 4),
                                      character.level + 1);
    }
}

rules::SpellCaster Simulation::spell_caster(std::optional<Combatant> who, const rules::SpellEffect& effect) {
    if (!who) {
        return {.nobody = true};
    }
    const auto& on = statuses_of(*who);
    if (who->actor == nullptr) {
        const auto& character = *player_->character;
        const auto* spell = spells_->find(effect.spell);
        auto power = spell_book_->power(character, spell != nullptr ? *spell : data::Spell{});
        if (effect.skill != 0) {
            power.skill = rules::skill_of(character, effect.skill);
        }
        return {.power = power, .insane = on.has(Condition::Insane), .body_type = player_->body_type()};
    }
    const auto& actor = *who->actor;
    const bool ally = actor.life.behaviour().ally;
    const auto* summoner = summoned(actor);
    return {.power = {.level = actor.level(),
                      .skill = actor.level() / 3,
                      .strength = combat_rules_->roll_creature_strength(random_)},
            .possessed = ally || on.has(Condition::Possessed) || (summoner != nullptr && summoner->owner),
            .is_player_servant = ally,
            .insane = on.has(Condition::Insane),
            .kind = actor.creature.kind,
            .body_type = actor.creature.body_type};
}

rules::SpellTarget Simulation::spell_target(Combatant who, const Vec3& from) {
    const auto being = being_of(who);
    const auto& on = statuses_of(who);
    rules::SpellTarget target{.fighter = fighter_of(who, from, rules::Spells::shield_arc),
                              .radius = being.radius,
                              .resistances = being.resistances,
                              .invulnerable = being.untouchable,
                              .divine_aura = on.aura,
                              .recent_holds = on.holds.count};
    rules::Fighter nobody;
    status_rules_->weigh(nobody, {}, target.fighter, on, true, random_);
    for (const auto& given : on.statuses) {
        target.statuses |= 1U << static_cast<unsigned>(given.status);
    }
    for (unsigned i = 0; i < data::condition_count; ++i) {
        target.conditions |= on.has(static_cast<Condition>(i)) ? 1U << i : 0U;
    }
    if (who.actor != nullptr) {
        target.type = who.actor->kind().type;
        target.conditions |=
            who.actor->life.behaviour().ally ? 1U << static_cast<unsigned>(Condition::Possessed) : 0U;
    }
    return target;
}

bool Simulation::has_clear_line(const Actor& actor, const Target& target) const {
    constexpr float width = 512.0F;
    const auto from = side_of(actor).chest();
    const auto to = target.feet + Vec3{0.0F, 0.75F * target.body.height, 0.0F};
    return !paths_.meets(from, to) && !obstacles_.find_creature_hit(from, to, width, [&](std::uint32_t number) {
        return number == actor.creature.number || number == target.number || number == level::player_number;
    });
}

// 1.5C `00495390`, Steam `004aac80`.
std::optional<std::uint32_t> Simulation::wounded_ally(const Actor& healer) const {
    constexpr float max_distance = 8192.0F;
    constexpr float forward_offset = 288.0F;
    const auto& life = healer.life;
    const bool ally = life.behaviour().ally;
    std::optional<std::uint32_t> hurt;
    std::optional<std::uint32_t> earlier_wounded;
    float max_need = 0.0F;
    float earlier_max_need = 0.0F;
    const auto consider = [&](std::uint32_t number, const Vec3& feet, float height, float need) {
        if (need <= earlier_max_need || length(feet - life.position()) > max_distance ||
            !paths_.sees(life.position(), life.body_height(), feet, height)) {
            return;
        }
        const float aside = heading_towards(life.position(), feet) - life.heading();
        if (number == healer.creature.number ||
            std::abs(std::remainder(aside, heading_units_per_turn)) < forward_offset) {
            earlier_max_need = need;
            earlier_wounded = number;
        } else if (need > max_need) {
            max_need = need;
            hurt = number;
        }
    };
    if (ally && player_ && player_->character != nullptr) {
        consider(level::player_number, player_->movement.feet(), player_->movement.body().height,
                 rules::need_of_healing(player_->character->hit_points, max_hit_points_of({})));
    }
    for (const auto& actor : actors_) {
        if (healer.creature.kind != rules::blessed_spirit && actor.is_seen() && !actor.life.dead() &&
            actor.life.behaviour().ally == ally) {
            consider(actor.creature.number, actor.life.position(), actor.life.body_height(),
                     rules::need_of_healing(actor.hit_points(), actor.max_hit_points()));
        }
    }
    return earlier_wounded ? earlier_wounded : hurt;
}

void Simulation::choose_spell(Actor& actor, const std::optional<Target>& target) {
    const auto& kind = actor.kind();
    const bool heals_player = actor.creature.kind == rules::blessed_spirit && actor.life.behaviour().ally;
    if (!spell_rules_ || !(heals_player ? actor.life.is_ready() : target && actor.life.is_ready_for(*target))) {
        return;
    }
    const auto hurt = wounded_ally(actor);
    const auto own = std::ranges::count_if(spawned_, [&](const auto& spawned) {
        return spawned.second.summoned && spawned.second.summoned->owner == actor.creature.number;
    });
    const rules::SpellSituation situation{.steam_version = combat_rules_->is_steam_version(),
                                          .kind = actor.creature.kind,
                                          .distance = target ? actor.life.away_from(*target) : 0.0F,
                                          .clear_line = target && has_clear_line(actor, *target),
                                          .someone_is_hurt = hurt.has_value(),
                                          .summoned = static_cast<int>(own),
                                          .silenced = actor.life.status_effects.has(Condition::Silenced),
                                          .on_shared_cooldown = actor.shared_cooldown_timer > 0.0F};
    if (const auto chosen = rules::next_spell(kind, *spells_, actor.pool, situation, random_)) {
        start_cast(actor, chosen->spell, chosen->targets_wounded ? hurt : std::nullopt);
    }
}

void Simulation::start_cast(Actor& actor, std::uint16_t number, std::optional<std::uint32_t> ally_target) {
    const auto* spell = spells_ != nullptr ? spells_->find(number) : nullptr;
    if (spell == nullptr || !rules::can_pay(actor.pool, *spell) || actor.life.dead() ||
        !rules::can_act(actor.life.status_effects)) {
        return;
    }
    rules::pay(actor.pool, *spell);
    if (rules::has_shared_cooldown(number)) {
        actor.shared_cooldown_timer = rules::shared_cooldown;
    }
    actor.casts_on = ally_target;
    const auto& effect = spell_rules_->effect(number);
    const auto power = spell_caster(Combatant{&actor}, effect);
    stop_hiding({&actor});
    if (player_ && (ally_target ? ally_target : actor.life.target()) == level::player_number) {
        player_->enter_combat();
    }
    const auto cast = rules::cast_of(
        *spell,
        {.steam_version = combat_rules_->is_steam_version(),
         .body_type = actor.creature.body_type,
         .flies = actor.life.hovers(),
         .silenced = actor.life.status_effects.has(Condition::Silenced),
         .time_ms = static_cast<int>(spell->cast_time_ms) + static_cast<int>(1000.0F * actor.cast_delay()),
         .levels_above = static_cast<float>(spell_rules_->surplus(effect, power)) * rules::Spells::multiplier(power)},
        random_);
    actor.life.cast(cast);
    start_sound_of({&actor}, cast.sound);
    if (const auto voice =
            rules::CreatureVoices::cast_group(cast.action, actor.life.status_effects.has(Condition::Silenced))) {
        play_voice(actor, *voice);
    }
}

// 1.5C `0044ae80`, Steam `0045d0a0`.
std::pair<Vec3, Vec3> Simulation::aim(Combatant by, std::optional<Combatant> at, float turn) {
    const bool is_player = by.actor == nullptr;
    const auto how = rules::spell_aim(is_player, combat_rules_->is_steam_version());
    const auto caster = side(by);
    const auto ahead = direction_of(caster.heading);
    const auto from = caster.chest() + ahead * how.start_offset;
    auto to = at ? side(*at).chest() : from + (is_player ? look_direction() : ahead) * how.untargeted_range;
    to = from + turned(to - from, turn);
    if (how.strays) {
        const auto [x, z] = rules::spell_miss_offset(length(to - from), random_);
        to = to + Vec3{x, 0.0F, z};
    }
    const float nearer = std::min(how.nearer, length(to - from) / 2.0F);
    return {from, to - direction_towards(from, to) * nearer};
}

void Simulation::launch_spells(Combatant by) {
    if (!spell_rules_) {
        return;
    }
    auto& casting = by.actor != nullptr ? by.actor->life.casting() : player_->casting();
    for (const auto& launch : casting.take_launches()) {
        launch_spell(by, launch);
    }
}

void Simulation::launch_spell(Combatant by, const rules::Launch& launch) {
    using At = rules::Launch::At;
    const auto caster = side(by);
    start_sound(launch.sound, caster.chest());
    if (launch.spell == 0 && launch.effect == 0) {
        return;
    }
    const auto friendly = by.actor != nullptr ? find_combatant(by.actor->casts_on) : std::nullopt;
    std::optional<Combatant> on = by;
    if (launch.at == At::Friend) {
        on = friendly ? friendly : on;
    } else if (launch.at != At::Caster) {
        on = friendly ? friendly
                      : find_combatant(by.actor != nullptr ? by.actor->life.target() : player_->to_target().foe);
    }
    const auto number = on ? std::optional(side(*on).number) : std::nullopt;
    auto [from, to] = launch.at == At::Caster ? std::pair(caster.chest(), caster.chest()) : aim(by, on, launch.turn);
    const auto socket =
        launch.socket ? std::optional(static_cast<std::uint8_t>(*launch.socket)) : std::optional<std::uint8_t>{};
    if (socket && effect_surroundings_ && effect_surroundings_->socket_of) {
        const auto place = effect_surroundings_->socket_of(caster.number, *socket);
        from = place ? effects::position_of(*place) : from;
    }
    if (launch.effect == 0 ||
        !spell_flights_.launch({static_cast<std::uint8_t>(launch.effect), launch.spell, caster.number, number, socket,
                                from, to})) {
        apply_spell(launch.spell, caster.number, on ? middle_of(side(*on)) : to, number);
    }
}

void Simulation::spring(const SceneEvents::Sprung& sprung) {
    struct Sent {
        std::uint8_t kind = 0;
        std::uint16_t spell = 0;
    };
    // By the effect of the trap.
    constexpr std::array<Sent, formats::SceneTraps::effect_count> missiles{
        {{}, {115, 15}, {115, 15}, {25, 9}, {25, 9}, {25, 9}, {25, 9}, {111, 3}, {115, 2}, {115, 2}, {111, 3},
         {115, 2}, {111, 3}, {115, 15}}};
    constexpr Vec3 above{0.0F, 512.0F, 0.0F};
    const auto* prop = standing_prop(sprung.prop);
    if (prop == nullptr || !player_ || sprung.effect <= 0 || sprung.effect >= formats::SceneTraps::effect_count) {
        return;
    }
    const auto [kind, spell] = missiles[static_cast<std::size_t>(sprung.effect)];
    const auto at = side(Combatant{});
    start_sound(kind == 115 ? 16 : 11, prop->position + above);
    if (!spell_flights_.launch(
            {kind, spell, std::nullopt, at.number, std::nullopt, prop->position + above, at.chest()})) {
        apply_spell(spell, std::nullopt, middle_of(at), at.number);
    }
}

void Simulation::update_spell_flights() {
    if (!spell_rules_) {
        return;
    }
    for (const auto& arrival : spell_flights_.take_arrivals()) {
        apply_spell(arrival.spell, arrival.caster, arrival.at, arrival.on ? arrival.on : arrival.launched_at);
    }
    for (const auto& touch : spell_flights_.take_touches()) {
        using StreamDamageMode = rules::SpellEffect::StreamDamageMode;
        const auto& effect = spell_rules_->effect(touch.spell);
        const auto on = find_combatant(touch.creature);
        if (effect.work != rules::SpellEffect::Work::Stream || !on || !lives(*on)) {
            continue;
        }
        const auto by = find_combatant(touch.caster);
        const auto caster = spell_caster(by, effect);
        if (!spell_rules_->meets(effect, caster, spell_target(*on, touch.at), by == on)) {
            continue;
        }
        const auto damage =
            effect.stream_damage_mode == StreamDamageMode::Total
                ? spell_rules_->stream_damage_in_frame(effect, caster, 0.0F, touch.share, 1.0F)
                : spell_rules_->stream_damage_in_frame(effect, caster, touch.share, touch.distance, 1.0F);
        if (damage) {
            stream_tickers_.try_emplace({touch.caster, touch.creature, touch.spell}, combat_rules_->is_steam_version())
                .first->second.add(*damage);
        }
    }
}

// 1.5C `0041e8c0`, Steam `0042f9d0`.
void Simulation::update_spell_streams(float seconds) {
    rules::StreamFlags flags;
    std::erase_if(stream_tickers_, [&](auto& entry) {
        auto& [who, ticker] = entry;
        const auto& [caster, creature, number] = who;
        const auto due = ticker.advance(static_cast<int>(std::lround(seconds * 1000.0F)));
        const auto on = find_combatant(creature);
        if (!on || !lives(*on)) {
            return true;
        }
        const auto by = find_combatant(caster);
        const auto& effect = spell_rules_->effect(number);
        const auto from = side(by ? *by : *on).feet;
        const ArrivedSpell spell{effect, spell_caster(by, effect), by, from, {}};
        if (due.points) {
            if (!due.over && has_impact_sound(number)) {
                start_sound(spell_hit_sound(), side(*on).feet);
            }
            auto target = spell_target(*on, from);
            const auto done =
                spell_rules_->stream_tick_damage(effect, spell.caster, target, *due.points, flags, random_);
            statuses_of(*on).aura = target.divine_aura;
            const int lost = deal_damage(spell, *on, target, done);
            provoke(*on, by);
            const int given_back = by && lost > 0 ? rules::Spells::given_back(effect, lost, random_) : 0;
            if (given_back > 0) {
                heal(*by, given_back, true);
            }
        }
        if (due.applies_statuses && lives(*on)) {
            auto target = spell_target(*on, from);
            const auto applied = spell_rules_->stream_statuses(effect, spell.caster, target, random_);
            if (applied.seconds_ill > 0.0F) {
                apply_condition(spell, *on, Condition::Ill, applied.seconds_ill);
            }
            if (applied.seconds_paralysed > 0.0F) {
                apply_condition(spell, *on, Condition::Paralysed, applied.seconds_paralysed);
            }
            if (applied.poison > 0) {
                status_rules_->take_poison(statuses_of(*on), applied.poison, random_);
            }
            if (applied.push > 0) {
                push(*on, direction_towards(from, side(*on).feet) *
                              rules::push_of({rules::AttackResult::Outcome::Hit, applied.push, applied.push}, {},
                                             target.fighter));
            }
        }
        return due.over;
    });
}

void Simulation::apply_spell(std::uint16_t spell, std::optional<std::uint32_t> caster, const Vec3& at,
                             std::optional<std::uint32_t> on) {
    if (!spell_rules_) {
        return;
    }
    const auto by = find_combatant(caster);
    const auto target = find_combatant(on);
    const auto& effect = spell_rules_->effect(spell);
    apply_effect(effect, by, at, target);
    if (const auto also = spell_rules_->also(effect)) {
        apply_effect(*also, by, at, target);
    }
}

void Simulation::apply_effect(const rules::SpellEffect& effect, std::optional<Combatant> by, const Vec3& at,
                              std::optional<Combatant> on) {
    using Centre = rules::SpellEffect::Centre;
    using Work = rules::SpellEffect::Work;
    const auto caster = spell_caster(by, effect);
    switch (effect.work) {
    case Work::Summon:
        if (by) {
            summon(side(*by).number, effect.spell, spell_rules_->surplus(effect, caster),
                   rules::Spells::multiplier(caster));
        }
        return;
    case Work::Charge:
        if (by && by->actor == nullptr && on && on->actor != nullptr) {
            charge_ = {on->actor->creature.number, std::numeric_limits<float>::infinity()};
        }
        return;
    // shortcut: these three do nothing here. A stream works by its touches; add the clock once the time of day goes on
    // in play, and Revive once the dead can be brought back.
    case Work::Nothing:
    case Work::Stream:
    case Work::AdvanceClock:
    case Work::Revive: return;
    default: break;
    }
    ArrivedSpell spell{effect, caster, by, at, {}};
    if (on && (effect.centre == Centre::Target || effect.centre == Centre::TargetOrCaster)) {
        spell.centre = middle_of(side(*on));
    } else if (by && (effect.centre == Centre::Caster || effect.centre == Centre::TargetOrCaster)) {
        spell.centre = middle_of(side(*by));
    }
    const auto reach = [&](Combatant who) {
        if (lives(who)) {
            apply_spell_to(spell, who, length(middle_of(side(who)) - spell.centre));
        }
    };
    if (effect.one_target) {
        if (on) {
            reach(*on);
        }
        return;
    }
    if (effect.work == Work::Heal) {
        spell.cure = spell_rules_->cure(effect, caster, 0, random_);
    }
    if (player_ && player_->character != nullptr) {
        reach({});
    }
    for (auto& actor : actors_) {
        reach({&actor});
    }
}

// Steam `00406ba0`. In the game one that is stopped on its way runs on the spot until its next cast.
void Simulation::charge(Steering& steering) {
    constexpr float near_enough = 256.0F;
    if (!charge_) {
        return;
    }
    const auto foe = find_combatant(charge_->at);
    const auto& movement = player_->movement;
    if (foe && lives(*foe) && !player_->dead() && rules::can_walk(player_->character->status_effects) &&
        !movement.is_airborne()) {
        const auto offset = side(*foe).feet - movement.feet();
        const float away = std::hypot(offset.x, offset.z);
        const float left = away - being_of(*foe).radius - movement.body().radius;
        if (left >= near_enough && left < charge_->left) {
            charge_->left = left;
            steering.charge_destination = movement.feet() + offset * (left / away);
            steering.forward = steering.runs = true;
            steering.back = steering.jumps = false;
            return;
        }
    }
    charge_.reset();
}

void Simulation::apply_spell_to(const ArrivedSpell& spell, Combatant on, float apart) {
    using Work = rules::SpellEffect::Work;
    const auto& effect = spell.effect;
    const auto& caster = spell.caster;
    auto target = spell_target(on, effect.shield_faces_caster && spell.by ? side(*spell.by).feet : spell.centre);
    if (!spell_rules_->meets(effect, caster, target, spell.by == on) ||
        !spell_rules_->reaches(effect, caster, target, apart)) {
        return;
    }
    auto& statuses = statuses_of(on);
    const auto keep = [&] {
        statuses.aura = target.divine_aura;
        if (target.recent_holds != statuses.holds.count) {
            constexpr float memory_seconds = 20.0F;
            statuses.holds = {target.recent_holds, memory_seconds};
        }
    };
    switch (effect.work) {
    case Work::Damage: {
        const auto done = spell_rules_->damage(effect, caster, target, apart, random_);
        keep();
        const int lost = deal_damage(spell, on, target, done);
        if (const float pain = spell_rules_->pain_sting_seconds(effect, caster, target, lost, random_); pain > 0.0F) {
            apply_condition(spell, on, Condition::Paralysed, pain);
        }
        provoke(on, spell.by);
        break;
    }
    case Work::Condition: {
        const float seconds = spell_rules_->seconds_of_condition(effect, caster, target, apart, random_);
        keep();
        if (seconds <= 0.0F) {
            return;
        }
        if (effect.condition) {
            apply_condition(spell, on, *effect.condition, seconds);
        } else {
            status_rules_->apply_status(statuses, being_of(on), effect.statuses.front().value(), seconds);
        }
        if (are_foes_of(effect.whom) || effect.one_target) {
            provoke(on, spell.by);
        }
        break;
    }
    case Work::Status: apply_statuses(spell, on, target); break;
    case Work::Heal:
        cure(on, spell.cure ? *spell.cure : spell_rules_->cure(effect, caster, max_hit_points_of(on), random_));
        break;
    case Work::Poison:
        if (const int level = spell_rules_->poison(effect, caster, target, random_); level > 0) {
            status_rules_->take_poison(statuses, level, random_);
            provoke(on, spell.by);
        }
        keep();
        break;
    case Work::Possession:
        if (on.actor == nullptr || !spell.by || spell.by->actor != nullptr || on.actor->life.behaviour().ally) {
            return;
        }
        if (status_rules_->possess(statuses, being_of(on), level::player_number, effect.seconds.base,
                                   being_of(*spell.by), random_)) {
            on.actor->life.side_with_player(true);
        } else {
            provoke(on, spell.by);
            return;
        }
        break;
    case Work::EnchantWeapon: {
        const auto* weapon = on.actor == nullptr ? rules::melee_weapon_of(*player_->character, *items_) : nullptr;
        if (weapon == nullptr || weapon->kind != 0) {
            return;
        }
        statuses.enchantment = {static_cast<std::uint8_t>(effect.spell),
                                spell_rules_->enchantment(effect, caster).seconds};
        break;
    }
    default: return;
    }
    if (effect.shown != 0) {
        const auto body = side(on);
        effect_launches_.push_back({effect.shown, body.chest(), body.chest(), body.number});
    }
}

int Simulation::deal_damage(const ArrivedSpell& spell, Combatant on, const rules::SpellTarget& target,
                            const rules::SpellDamage& done) {
    using Work = rules::SpellEffect::Work;
    const auto& result = done.attack;
    if (on.actor != nullptr) {
        on.actor->wear_shield(result);
    } else {
        wear_player_equipment(result);
    }
    const auto body = side(on);
    if (result.has_sparks() && spell.by) {
        effect_launches_.push_back(sparks_between(side(*spell.by), body, result.has_hit_shield()));
    }
    const int lost = hurt(on, result.damage, spell.by, false, spell.effect.damage_traits.draws_blood);
    const auto type = spell.effect.damage_traits.type;
    const bool is_silent = type == data::DamageType::Poison || type == data::DamageType::Gas;
    const bool is_heard_to_resist = done.resisted && (spell.effect.one_target || spell.effect.work == Work::Stream);
    if (!is_silent && (lost > 0 || is_heard_to_resist)) {
        start_sound_of(on, spell_hit_sound());
    }
    auto& statuses = statuses_of(on);
    const auto being = being_of(on);
    if (done.burning) {
        status_rules_->burn(statuses, being,
                            {.left = done.burning->seconds,
                             .strength = done.burning->strength,
                             .sprite = 1,
                             .place = {0.0F, being.height / 2.0F, 0.0F},
                             .size = 512.0F,
                             .growth = 256.0F},
                            std::nullopt, random_);
    }
    if (done.seconds_frozen > 0.0F) {
        apply_condition(spell, on, Condition::Frozen, done.seconds_frozen);
    }
    if (done.seconds_slowed > 0.0F) {
        status_rules_->apply_status(statuses, being, Status::Slowed, done.seconds_slowed);
    }
    if (done.seconds_paralysed > 0.0F) {
        apply_condition(spell, on, Condition::Paralysed, done.seconds_paralysed);
    }
    if (done.pushes) {
        auto pusher = rules::no_attacker;
        if (spell.by) {
            pusher = fighter_of(*spell.by, body.feet);
        }
        push(on, direction_towards(spell.by ? side(*spell.by).feet : spell.centre, body.feet) *
                     rules::push_of(result, pusher, target.fighter));
    }
    if (spell.by && done.leeched_hit_points > 0) {
        heal(*spell.by, done.leeched_hit_points, true);
    }
    if (spell.by && lost > 0) {
        report(*spell.by, on, HitReport::Kind::Damage, lost);
    }
    return lost;
}

void Simulation::apply_condition(const ArrivedSpell& spell, Combatant on, Condition condition, float seconds) {
    const auto by = spell.by ? std::optional(being_of(*spell.by)) : std::nullopt;
    status_rules_->apply_condition(statuses_of(on), being_of(on), condition, seconds, by ? &*by : nullptr, random_);
}

void Simulation::apply_statuses(const ArrivedSpell& spell, Combatant on, const rules::SpellTarget& target) {
    const auto& effect = spell.effect;
    const auto seconds = spell_rules_->seconds_of_status(effect, spell.caster, target);
    if (!seconds) {
        return;
    }
    auto& statuses = statuses_of(on);
    for (const auto status : effect.statuses) {
        if (status) {
            status_rules_->apply_status(statuses, being_of(on), *status, *seconds);
        }
    }
    if (effect.statuses.front() == Status::DivineAura) {
        statuses.aura = std::max(statuses.aura, spell_rules_->aura(effect, spell.caster));
    }
    if (!effect.strikes) {
        return;
    }
    if (on.actor != nullptr) {
        on.actor->life.counter();
    } else if (attacks_in_melee(*player_->character)) {
        player_->get_ready();
        strike_as_player(0);
    }
}

void Simulation::cure(Combatant who, const rules::SpellCure& what) {
    using rules::Cure;
    auto& on = statuses_of(who);
    const auto being = being_of(who);
    if (what.points > 0) {
        heal(who, status_rules_->healed(on, what.points, random_), true);
    }
    if (who.actor == nullptr && events_ != nullptr && events_->stops_healing()) {
        return;
    }
    if (what.hold_seconds_reduction > 0.0F) {
        status_rules_->loosen(on, being, what.hold_seconds_reduction);
    }
    on.poison = std::max(on.poison - what.poison_level_reduction, 0);
    auto& illness_seconds = on.conditions[static_cast<std::size_t>(Condition::Ill)];
    illness_seconds = std::max(illness_seconds - what.illness_seconds_reduction, 0.0F);
    const auto ends = [&](Condition condition) { return (what.ends >> static_cast<unsigned>(condition) & 1U) != 0; };
    if (ends(Condition::Paralysed)) {
        status_rules_->release(on, being);
    }
    for (const auto& [condition, by] : {std::pair{Condition::Poisoned, Cure::Poison},
                                        {Condition::Ill, Cure::Illness},
                                        {Condition::Blind, Cure::Blindness},
                                        {Condition::Afraid, Cure::Fear},
                                        {Condition::Silenced, Cure::Silence}}) {
        if (ends(condition)) {
            status_rules_->cure(on, being, by);
        }
    }
    if (what.ends_statuses) {
        on.statuses.clear();
    }
}

std::vector<HandEmitter> Simulation::hand_emitters() const {
    std::vector<HandEmitter> emitters;
    if (!status_rules_) {
        return emitters;
    }
    const auto list = [&](std::uint32_t number, const Casting& casting, const data::StatusEffects& on) {
        for (const auto& emitter : casting.emitters()) {
            HandEmitter shown{number, static_cast<std::uint8_t>(emitter.socket), static_cast<std::uint8_t>(emitter.kind)};
            for (std::size_t i = 0; i < emitter.textures.size(); ++i) {
                if (emitter.textures.at(i) >= 0) {
                    shown.textures.at(i) = static_cast<std::uint16_t>(emitter.textures.at(i));
                }
            }
            shown.silent = emitter.silent;
            emitters.push_back(shown);
        }
        for (const auto& given : on.statuses) {
            if (const auto kind = status_rules_->emitter_of(given.status)) {
                emitters.push_back({number, level::RightHand, *kind, textures_of(*kind)});
            }
        }
    };
    if (player_ && player_->character != nullptr && !player_->dead()) {
        list(level::player_number, player_->casting(), player_->character->status_effects);
    }
    for (const auto& actor : actors_) {
        if (actor.is_seen() && !actor.life.dead()) {
            list(actor.creature.number, actor.life.casting(), actor.life.status_effects);
            for (std::uint8_t hand = 0; hand < actor.life.lit_claws().size(); ++hand) {
                if (const auto kind = actor.life.lit_claws().at(hand)) {
                    emitters.push_back({actor.creature.number, hand, *kind, textures_of(*kind)});
                }
            }
        }
    }
    return emitters;
}

std::vector<StatusVisual> Simulation::status_visuals() const {
    std::vector<StatusVisual> effects;
    if (!status_rules_) {
        return effects;
    }
    const auto list = [&](const Side& body, const data::StatusEffects& on) {
        for (const auto& given : on.statuses) {
            for (const auto& shown : status_rules_->effects_of(given.status, body.shield_socket)) {
                effects.push_back({body.number, shown.socket, shown.kind});
            }
        }
        for (std::size_t i = 0; i < data::condition_count; ++i) {
            const auto condition = static_cast<Condition>(i);
            if (const auto shown = on.has(condition) ? status_rules_->effect_of(condition) : std::nullopt) {
                effects.push_back({body.number, shown->socket, shown->kind});
            }
        }
    };
    if (player_ && player_->character != nullptr && !player_->dead()) {
        list(side_of(*player_), player_->character->status_effects);
    }
    for (const auto& actor : actors_) {
        if (actor.is_seen() && !actor.life.dead()) {
            list(side_of(actor), actor.life.status_effects);
        }
    }
    return effects;
}

} // namespace odl::simulation
