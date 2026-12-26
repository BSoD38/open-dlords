#include "engine/data/model_table.h"
#include "engine/formats/gr2_scene.h"
#include "engine/model/animation.h"
#include "engine/model/drawable.h"
#include "engine/model/playback.h"

#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using namespace odl;
using formats::Gr2Scene;
using model::AnimationSet;
using model::Drawable;
using model::Playback;

namespace {

constexpr std::array<float, 16> no_change{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

// One triangle rigidly bound to the bone of a model called "model", which the bone holds at
// x = 10.
Gr2Scene boned() {
    Gr2Scene::Mesh mesh;
    mesh.name = "mesh";
    mesh.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
    mesh.normals.assign(3, {0, 0, 1});
    mesh.texture_coordinates = {{0.0F, 0.0F}, {1.0F, 0.0F}, {0.0F, 1.0F}};
    mesh.indices = {0, 1, 2};
    mesh.groups.push_back({0, 0, 1});
    mesh.bones.push_back({"bone", {}, {}});
    Gr2Scene scene;
    scene.meshes.push_back(std::move(mesh));
    formats::Gr2Transform held;
    held.position = {10, 0, 0};
    scene.skeletons.push_back({"skeleton", {{"bone", std::nullopt, held, no_change}}});
    Gr2Scene::Model model;
    model.name = "model";
    model.meshes = {0};
    model.skeleton = 0;
    scene.models.push_back(model);
    return scene;
}

// A file with one animation, which takes the bone through `xs` a second apart.
Gr2Scene moving(const std::vector<float>& xs, std::string group = "model") {
    Gr2Scene::Curve position;
    position.degree = 1;
    for (std::size_t i = 0; i < xs.size(); ++i) {
        position.knots.push_back(static_cast<float>(i));
        position.control_points.insert(position.control_points.end(), {xs[i], 0.0F, 0.0F});
    }
    Gr2Scene::TrackGroup track_group;
    track_group.name = std::move(group);
    track_group.transform_tracks.push_back({"bone", std::move(position), {}, {}});
    Gr2Scene scene;
    scene.track_groups.push_back(std::move(track_group));
    scene.animations.push_back({"animation", static_cast<float>(xs.size() - 1), 0.1F, {0}});
    return scene;
}

using Files = std::map<std::string, Gr2Scene, std::less<>>;

AnimationSet::SceneSource reading(const Files& files) {
    return [&files](std::string_view file) -> std::optional<Gr2Scene> {
        const auto found = files.find(file);
        return found != files.end() ? std::optional(found->second) : std::nullopt;
    };
}

Drawable built(const Gr2Scene& scene) {
    return Drawable::build(scene, data::TextureRules{}, nullptr);
}

float x_of(const Drawable& drawable, const model::Pose& pose) {
    return drawable.skinned_vertices(pose, 0).at(0).position.x;
}

std::vector<std::uint8_t> numbers_of(const AnimationSet& set) {
    std::vector<std::uint8_t> numbers;
    for (const auto& animation : set.animations) {
        numbers.push_back(animation.first);
    }
    return numbers;
}

} // namespace

TEST_CASE("Animation::still tells an animation that holds one pose from one that moves") {
    const auto model = built(boned()).models.front();
    const auto bound = [&](const Gr2Scene& scene) {
        const auto animation = model::Animation::bind(scene, 0, model);
        REQUIRE(animation);
        return *animation;
    };

    CHECK(bound(moving({3, 3})).still());
    CHECK(bound(moving({3})).still());
    CHECK_FALSE(bound(moving({3, 3, 4})).still());

    SUBCASE("a turn or a change of scale moves too") {
        auto turning = moving({3, 3});
        turning.track_groups[0].transform_tracks[0].orientation = {0, {0.0F, 1.0F}, {0, 0, 0, 1, 0, 0, 1, 0}};
        CHECK_FALSE(bound(turning).still());

        auto growing = moving({3, 3});
        growing.track_groups[0].transform_tracks[0].scale_shear = {
            0, {0.0F, 1.0F}, {1, 0, 0, 0, 1, 0, 0, 0, 1, 2, 0, 0, 0, 2, 0, 0, 0, 2}};
        CHECK_FALSE(bound(growing).still());

        auto as_large = moving({3, 3});
        as_large.track_groups[0].transform_tracks[0].scale_shear = {
            0, {0.0F, 1.0F}, {2, 0, 0, 0, 2, 0, 0, 0, 2, 2, 0, 0, 0, 2, 0, 0, 0, 2}};
        CHECK(bound(as_large).still());
    }
    SUBCASE("an animation without a track for any bone is still") {
        auto of_another_bone = moving({3, 4});
        of_another_bone.track_groups[0].transform_tracks[0].name = "another bone";
        CHECK(bound(of_another_bone).still());
        CHECK(model::Animation{}.still());
    }
}

TEST_CASE("AnimationSet::of binds the animations that the table lists for a model, by their numbers") {
    const auto model = built(boned()).models.front();
    Files files{{"off.gr2", moving({1, 1})},
                {"opening.gr2", moving({1, 5, 9})},
                {"of another.gr2", moving({7, 7}, "another model")}};
    data::Model entry;
    entry.animations = {{100, "off.gr2"}, {101, "opening.gr2"}, {102, "missing.gr2"}, {103, "of another.gr2"}};

    const auto set = AnimationSet::of(entry, model, reading(files));
    CHECK(numbers_of(set) == std::vector<std::uint8_t>{100, 101});
    CHECK(set.first == std::uint8_t{100});
    REQUIRE(set.find(101) != nullptr);
    CHECK(set.find(101)->duration == 2.0F);
    CHECK(set.find(100)->still());
    CHECK(set.find(102) == nullptr);
    CHECK(set.find(103) == nullptr);

    SUBCASE("the first is the first that the table lists, whatever its number") {
        entry.animations = {{101, "opening.gr2"}, {100, "off.gr2"}};
        CHECK(AnimationSet::of(entry, model, reading(files)).first == std::uint8_t{101});
    }
    SUBCASE("there is no first when the game lacks its file or Granny does not play it on the model") {
        entry.animations = {{102, "missing.gr2"}, {100, "off.gr2"}};
        auto without = AnimationSet::of(entry, model, reading(files));
        CHECK(numbers_of(without) == std::vector<std::uint8_t>{100});
        CHECK_FALSE(without.first);

        entry.animations = {{103, "of another.gr2"}, {100, "off.gr2"}};
        without = AnimationSet::of(entry, model, reading(files));
        CHECK(numbers_of(without) == std::vector<std::uint8_t>{100});
        CHECK_FALSE(without.first);
    }
    SUBCASE("a number that is listed twice is the animation listed last") {
        entry.animations = {{100, "off.gr2"}, {100, "opening.gr2"}};
        const auto twice = AnimationSet::of(entry, model, reading(files));
        CHECK(numbers_of(twice) == std::vector<std::uint8_t>{100});
        CHECK(twice.find(100)->duration == 2.0F);
        CHECK(twice.first == std::uint8_t{100});
    }
    SUBCASE("a model without animations in the table, or without a source of files, has none") {
        CHECK(AnimationSet::of(data::Model{}, model, reading(files)).animations.empty());
        CHECK_FALSE(AnimationSet::of(data::Model{}, model, reading(files)).first);
        CHECK(AnimationSet::of(entry, model, nullptr).animations.empty());
        CHECK_FALSE(AnimationSet::of(entry, model, nullptr).first);
    }
}

TEST_CASE("bind_starting_animation leaves a model in the first animation that the table lists for it") {
    auto scene = boned();
    const auto own = moving({4, 6});
    scene.track_groups = own.track_groups;
    scene.animations = own.animations;
    auto drawable = built(scene);
    REQUIRE(drawable.animation);
    CHECK(x_of(drawable, drawable.initial_pose()) == doctest::Approx(4.0F));

    Files files{{"off.gr2", moving({1, 1})},
                {"opening.gr2", moving({2, 5})},
                {"of another.gr2", moving({7, 7}, "another model")}};
    data::Model entry;

    SUBCASE("in place of the animation of its own file") {
        entry.animations = {{100, "off.gr2"}, {101, "opening.gr2"}};
        model::bind_starting_animation(drawable, entry, reading(files));
        REQUIRE(drawable.animation);
        CHECK(drawable.animation->still());
        CHECK(x_of(drawable, drawable.initial_pose()) == doctest::Approx(1.0F));
    }
    SUBCASE("which a model keeps when the table lists none") {
        model::bind_starting_animation(drawable, entry, reading(files));
        REQUIRE(drawable.animation);
        CHECK(x_of(drawable, drawable.initial_pose()) == doctest::Approx(4.0F));
    }
    SUBCASE("a model whose first the game lacks, or Granny does not play, is left as its skeleton holds it") {
        for (const auto* file : {"missing.gr2", "of another.gr2"}) {
            CAPTURE(file);
            auto without = drawable;
            entry.animations = {{100, file}, {101, "opening.gr2"}};
            model::bind_starting_animation(without, entry, reading(files));
            CHECK_FALSE(without.animation);
            CHECK(x_of(without, without.initial_pose()) == doctest::Approx(10.0F));
        }
        auto without_a_source = drawable;
        entry.animations = {{100, "off.gr2"}};
        model::bind_starting_animation(without_a_source, entry, nullptr);
        CHECK_FALSE(without_a_source.animation);
    }
}

TEST_CASE("Playback plays one animation of a set and queues the one that loops after it") {
    const auto model = built(boned()).models.front();
    Files files{{"off", moving({1, 1, 1})}, {"opening", moving({1, 5, 9, 13})}, {"on", moving({13, 13})}};
    data::Model entry;
    entry.animations = {{100, "off"}, {101, "opening"}, {102, "on"}};
    const auto set = AnimationSet::of(entry, model, reading(files));
    constexpr double never = std::numeric_limits<double>::infinity();

    Playback playback;
    CHECK_FALSE(playback.play(set, 99, 1.0));
    CHECK(playback == Playback{});
    CHECK_FALSE(playback.queue(set, 102, 1.0));
    CHECK(playback == Playback{});

    REQUIRE(playback.play(set, 101, 1.0, 1));
    CHECK(playback.playing == Playback::Playing{101, 1.0, 1});
    CHECK_FALSE(playback.queued);
    CHECK(playback.at(99.0) == playback);

    SUBCASE("the queued animation starts when the other has been played as often as asked") {
        REQUIRE(playback.queue(set, 102, 1.5));
        CHECK(playback.queued == Playback::Queued{102, 4.0});
        CHECK(playback.at(3.99) == playback);
        CHECK(playback.at(4.0) == Playback{Playback::Playing{102, 4.0, 0}, std::nullopt});
        CHECK(playback.at(50.0) == Playback{Playback::Playing{102, 4.0, 0}, std::nullopt});

        REQUIRE(playback.play(set, 101, 1.0, 2));
        CHECK_FALSE(playback.queued);
        REQUIRE(playback.queue(set, 100, 2.0));
        CHECK(playback.queued == Playback::Queued{100, 7.0});
    }
    SUBCASE("at once after an animation that has ended") {
        REQUIRE(playback.queue(set, 102, 9.0));
        CHECK(playback.queued == Playback::Queued{102, 9.0});
        CHECK(playback.at(9.0).playing == Playback::Playing{102, 9.0, 0});
    }
    SUBCASE("and never after one that loops without end") {
        REQUIRE(playback.play(set, 100, 2.0));
        CHECK(playback.playing == Playback::Playing{100, 2.0, 0});
        REQUIRE(playback.queue(set, 102, 3.0));
        CHECK(playback.queued == Playback::Queued{102, never});
        CHECK(playback.at(1e12) == playback);
    }
    SUBCASE("a number that the set lacks changes nothing") {
        REQUIRE(playback.queue(set, 102, 1.5));
        const auto before = playback;
        CHECK_FALSE(playback.queue(set, 99, 2.0));
        CHECK_FALSE(playback.play(set, 99, 2.0));
        CHECK(playback == before);
    }
    SUBCASE("playing another animation drops the queued one, and stopping drops both") {
        REQUIRE(playback.queue(set, 102, 1.5));
        REQUIRE(playback.play(set, 100, 2.0));
        CHECK(playback == Playback{Playback::Playing{100, 2.0, 0}, std::nullopt});
        REQUIRE(playback.queue(set, 102, 2.0));
        playback.stop();
        CHECK(playback == Playback{});
    }
}

TEST_CASE("pose_at poses a model by what it plays at a time") {
    const auto drawable = built(boned());
    Files files{{"opening", moving({0, 8, 16})}, {"on", moving({20, 24, 20})}};
    data::Model entry;
    entry.animations = {{101, "opening"}, {102, "on"}};
    const auto set = AnimationSet::of(entry, drawable.models.front(), reading(files));
    const auto x_at = [&](const Playback& playback, double now) {
        return x_of(drawable, model::pose_at(drawable, set, playback, now));
    };

    Playback playback;
    CHECK(x_at(playback, 5.0) == doctest::Approx(10.0F));

    REQUIRE(playback.play(set, 101, 1.0, 1));
    CHECK(x_at(playback, 1.0) == doctest::Approx(0.0F));
    CHECK(x_at(playback, 1.5) == doctest::Approx(4.0F));
    CHECK(x_at(playback, 3.0) == doctest::Approx(16.0F));
    // Played once with nothing queued, it holds its end.
    CHECK(x_at(playback, 40.0) == doctest::Approx(16.0F));

    REQUIRE(playback.queue(set, 102, 1.0));
    CHECK(x_at(playback, 2.5) == doctest::Approx(12.0F));
    CHECK(x_at(playback, 3.0) == doctest::Approx(20.0F));
    CHECK(x_at(playback, 3.5) == doctest::Approx(22.0F));
    CHECK(x_at(playback, 4.0) == doctest::Approx(24.0F));
    CHECK(x_at(playback, 5.5) == doctest::Approx(22.0F));

    SUBCASE("looping, an animation starts over at its end") {
        REQUIRE(playback.play(set, 101, 0.0));
        CHECK(x_at(playback, 1.0) == doctest::Approx(8.0F));
        CHECK(x_at(playback, 3.0) == doctest::Approx(8.0F));
    }
    SUBCASE("an animation that the set lacks leaves the model as its skeleton holds it") {
        CHECK(x_of(drawable, model::pose_at(drawable, AnimationSet{}, playback, 2.0)) == doctest::Approx(10.0F));
    }
}
