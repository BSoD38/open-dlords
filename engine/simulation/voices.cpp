#include "engine/simulation/simulation.h"

namespace odl::simulation {

using rules::CreatureVoices;

void Simulation::play_voice(const Actor& actor, std::size_t group) {
    if (voices_) {
        start_sound(voices_->any_of(actor.kind().sound_set, group, random_), actor.life.position(),
                    actor.creature.number);
    }
}

// 1.5C `00497f80`, Steam `004b1470`.
void Simulation::update_voice(Actor& actor, float seconds, const std::optional<Target>& target, bool held) {
    constexpr float near = 16000.0F;
    constexpr std::uint16_t demonic_entity = 744;
    const auto move = actor.life.take_begun_attack();
    const bool was_hurt = actor.take_pain();
    if (!voices_ || actor.life.gone()) {
        return;
    }
    const auto monster = actor.creature.kind;
    const auto sound_set = actor.kind().sound_set;
    const auto is_one_in = [this](std::size_t chances) { return random_below(random_, chances) == 0; };
    voices_->pass_time(monster, seconds);
    if (actor.life.dead()) {
        return;
    }
    if (move && (rules::is_shout_certain(actor.creature.body_type, move->style) || is_one_in(2))) {
        play_voice(actor, CreatureVoices::Attacks);
    }
    if (was_hurt && voices_->is_ready(monster, CreatureVoices::Hurt)) {
        play_voice(actor, CreatureVoices::Hurt);
        voices_->start_cooldown(monster, sound_set, CreatureVoices::Hurt, random_);
    }
    if (held) {
        return;
    }
    const bool has_near_target = target && actor.life.target() == target->number &&
                                 length(target->feet - actor.life.position()) < near;
    if (voices_->is_ready(monster, CreatureVoices::Calls)) {
        // shortcut: the lines over the head of an NPC do not keep it from calling out, and a talk with the player
        // does; have `SpokenLines` tell who speaks once that is heard.
        const auto* script = actor.life.script();
        if (has_near_target && (script == nullptr || !script->talks()) && is_one_in(5)) {
            play_voice(actor, CreatureVoices::Calls);
        }
        voices_->start_cooldown(monster, sound_set, CreatureVoices::Calls, random_);
    }
    if ((actor.life.walks() || monster == demonic_entity) &&
        voices_->is_ready(monster, CreatureVoices::Walks)) {
        if (has_near_target) {
            play_voice(actor, CreatureVoices::Walks);
        }
        voices_->start_cooldown(monster, sound_set, CreatureVoices::Walks, random_);
    }
}

void Simulation::update_player_voice(float seconds) {
    const bool was_hurt = player_->take_pain();
    if (!voices_ || player_->character == nullptr) {
        return;
    }
    const auto& character = *player_->character;
    const auto utter = [this](std::int32_t number) {
        start_sound(number, player_->movement.feet(), level::player_number);
    };
    if (was_hurt) {
        utter(player_->dead() ? rules::cry_of_death(character) : rules::cry_of_pain(character, random_));
    }
    if (player_->dead() || !character.status_effects.has(data::Condition::Ill)) {
        cough_timer_ = 0.0F;
        return;
    }
    cough_timer_ -= seconds;
    if (cough_timer_ <= 0.0F) {
        utter(rules::cough(character, random_));
        cough_timer_ = rules::next_cough_delay(random_);
    }
}

} // namespace odl::simulation
