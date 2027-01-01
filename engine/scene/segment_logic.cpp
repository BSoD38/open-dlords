#include "engine/scene/segment_logic.h"

#include "engine/formats/data_tables.h"

#include <chrono>
#include <exception>
#include <string>
#include <utility>

namespace odl::scene {

SegmentLogic::SegmentLogic(const assets::Install& install, std::optional<std::size_t> segment,
                           simulation::WorldFlags* flags, const data::SegmentState* state)
    : flags_(flags != nullptr ? flags : &own_flags_),
      logic_(segment ? assets::scene_logic(install, *segment) : std::nullopt) {
    if (logic_) {
        events_.emplace(static_cast<std::int32_t>(*segment), std::move(logic_->tables), logic_->scripts, *flags_,
                        state);
    }
}

effects::Obstacle nearest_of(effects::Obstacle obstacle, const simulation::Obstacles& obstacles) {
    return [obstacle = std::move(obstacle), &obstacles](const formats::Vec3& from, const formats::Vec3& to) {
        const auto reached = obstacle(from, to);
        const auto prop = obstacles.meets_a_prop(from, reached.value_or(to));
        return prop ? prop : reached;
    };
}

std::optional<std::size_t> Cast::add(simulation::Simulation& simulation, const level::Creature& creature) {
    const auto kind = formats::MonsterRecord::parse(tables_->monsters->record(creature.kind));
    const auto& items = tables_->items;
    const auto actor = simulation.add_creature(
        creature, kind, assets::npc_script(*install_, *tables_, creature, kind), tables_->actions,
        creature.weapon != 0 && creature.weapon <= items.count() ? &items.item(creature.weapon) : nullptr);
    if (actor) {
        const auto& numbers = simulation.actors()[*actor].animations();
        played_[creature.body_type].insert(numbers.begin(), numbers.end());
    }
    return actor;
}

void Cast::add(const simulation::PlayerCharacter& player, std::uint8_t style) {
    const auto numbers = player.animations(style);
    played_[player.body_type()].insert(numbers.begin(), numbers.end());
    styles_[player.body_type()] = style;
}

model::AnimationSet Cast::animations(std::size_t body_type, const model::Model& model) const {
    const auto numbers = played(body_type);
    return !numbers.empty() ? bound(body_type, model, numbers) : model::AnimationSet{};
}

std::set<std::uint8_t> Cast::played(std::size_t body_type) const {
    const auto numbers = played_.find(body_type);
    return numbers != played_.end() ? numbers->second : std::set<std::uint8_t>{};
}

std::set<std::uint8_t> Cast::missing_from(const model::AnimationSet& set, std::size_t body_type) {
    std::set<std::uint8_t> missing;
    auto& asked_for = completed_[&set];
    for (const auto number : played(body_type)) {
        if (!set.animations.contains(number) && asked_for.insert(number).second) {
            missing.insert(number);
        }
    }
    return missing;
}

std::optional<model::Drawable> Cast::load_dressed_body(std::size_t body_type,
                                                       std::span<const data::TextureSwap> swaps) const {
    if (!styles_.contains(body_type)) {
        return models_->load_dressed_body(body_type, swaps);
    }
    auto body = models_->load_body(body_type);
    if (body) {
        models_->dress_player(*body, swaps);
    }
    return body;
}

SpawnedCreatureModels Cast::bring(SpawnedCreatureModels wanted) const {
    const auto body_type = wanted.body_type;
    const auto or_say_why_not = [&](const auto& load) {
        try {
            load();
        } catch (const std::exception& error) {
            install_->report("a creature of body type " + std::to_string(body_type) + ": " + error.what());
        }
    };
    const auto bring = [&](SpawnedCreatureModels::Animated& part, const auto& load) {
        or_say_why_not([&] {
            if (part.wanted) {
                part.drawable = load();
            }
            const bool loaded = part.drawable && !part.drawable->models.empty();
            const auto* model = loaded ? &part.drawable->models.front() : part.model ? &*part.model : nullptr;
            if (model != nullptr && !part.numbers.empty()) {
                part.animations = bound(body_type, *model, part.numbers);
            }
        });
    };
    bring(wanted.body, [&] { return models_->load_body(body_type); });
    for (auto& [item_model, part] : wanted.worn) {
        bring(part, [&, number = item_model] { return models_->load_worn(number, body_type); });
    }
    for (auto& [item_model, drawable] : wanted.held) {
        or_say_why_not([&, number = item_model, &loaded = drawable] { loaded = models_->load_item_model(number); });
    }
    if (wanted.swaps) {
        or_say_why_not([&] { wanted.dressed = load_dressed_body(body_type, *wanted.swaps); });
    }
    return wanted;
}

model::AnimationSet Cast::bound(std::size_t body_type, const model::Model& model,
                                const std::set<std::uint8_t>& numbers) const {
    try {
        const auto& bodies = tables_->bodies;
        const auto of_a_player = styles_.find(body_type);
        const bool has_styles = bodies.body_type(body_type).style_set < bodies.style_sets.size();
        const auto style = of_a_player != styles_.end() && has_styles ? std::optional(of_a_player->second)
                                                                      : bodies.body_type(body_type).style;
        return models_->body_animations(body_type, style, model, numbers);
    } catch (const std::exception& error) {
        install_->report("the animations of body type " + std::to_string(body_type) + ": " + error.what());
        return {};
    }
}

std::future<SpawnedCreatureModels> bring_on_another_thread(Cast cast, SpawnedCreatureModels wanted) {
    return std::async(std::launch::async, [cast = std::move(cast), wanted = std::move(wanted)]() mutable {
        return cast.bring(std::move(wanted));
    });
}

bool Fitting::is_done(std::uint8_t style, const level::PlayerOutfit& outfit, const Cast& cast,
                      const std::function<SpawnedCreatureModels()>& lacking,
                      const std::function<void(std::uint8_t style, SpawnedCreatureModels)>& take) {
    if (models_.valid()) {
        if (models_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            return false;
        }
        take(style_, models_.get());
        if (style_ == style && outfit_ == outfit) {
            return true;
        }
    }
    auto wanted = lacking();
    if (wanted.empty()) {
        return true;
    }
    style_ = style;
    outfit_ = outfit;
    models_ = bring_on_another_thread(cast, std::move(wanted));
    return false;
}

} // namespace odl::scene
