#include "engine/data/model_table.h"
#include "engine/formats/gr2_scene.h"
#include "engine/model/animation.h"
#include "engine/model/drawable.h"
#include "engine/model/playback.h"

#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace odl;
using formats::Gr2Scene;
using model::AnimationSet;
using model::Drawable;
using model::Playback;
using Layer = Playback::Layer;
using Role = Playback::Role;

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
        auto other_bone = moving({3, 4});
        other_bone.track_groups[0].transform_tracks[0].name = "another bone";
        CHECK(bound(other_bone).still());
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
        auto without_source = drawable;
        entry.animations = {{100, "off.gr2"}};
        model::bind_starting_animation(without_source, entry, nullptr);
        CHECK_FALSE(without_source.animation);
    }
}

TEST_CASE("Playback plays one animation of a set and queues the one that loops after it") {
    const auto model = built(boned()).models.front();
    Files files{{"off", moving({1, 1, 1})}, {"opening", moving({1, 5, 9, 13})}, {"on", moving({13, 13})}};
    data::Model entry;
    entry.animations = {{100, "off"}, {101, "opening"}, {102, "on"}};
    const auto set = AnimationSet::of(entry, model, reading(files));
    const auto updated = [](Playback playback, double now) {
        playback.update(now);
        return playback;
    };

    Playback playback;
    CHECK_FALSE(playback.play(set, 99, 1.0));
    CHECK_FALSE(playback.queue(set, 102, 1.0));
    CHECK_FALSE(playback.play_over(set, 99, 1.0));
    CHECK_FALSE(playback.hold_over(set, 99, 1.0));
    playback.let_go(1.0, 0.5F);
    CHECK(playback == Playback{});
    CHECK(playback.is_pose_constant(set));

    REQUIRE(playback.play(set, 101, 1.0, 1));
    CHECK(playback == Playback{{Layer{Role::Base, 101, 1.0, 4.0, 1}}});
    CHECK(updated(playback, 3.99) == playback);
    CHECK_FALSE(playback.is_pose_constant(set));

    SUBCASE("the queued animation starts when the other has been played as often as asked") {
        REQUIRE(playback.queue(set, 102, 1.5));
        REQUIRE(playback.find(Role::Next));
        CHECK(*playback.find(Role::Next) == Layer{Role::Next, 102, 4.0});
        CHECK(updated(playback, 3.99) == playback);
        CHECK(updated(playback, 4.0) == Playback{{Layer{Role::Base, 102, 4.0}}});
        CHECK(updated(playback, 50.0) == Playback{{Layer{Role::Base, 102, 4.0}}});
        CHECK(updated(playback, 50.0).is_pose_constant(set));

        REQUIRE(playback.play(set, 101, 1.0, 2));
        CHECK_FALSE(playback.find(Role::Next));
        REQUIRE(playback.queue(set, 100, 2.0));
        CHECK(playback.find(Role::Next)->started == 7.0);
        REQUIRE(playback.queue(set, 102, 2.0));
        CHECK(playback.layers.size() == 2);
        CHECK(playback.find(Role::Next)->number == 102);
    }
    SUBCASE("at once after an animation that has ended") {
        REQUIRE(playback.queue(set, 102, 9.0));
        CHECK(*playback.find(Role::Next) == Layer{Role::Next, 102, 9.0});
        CHECK(*updated(playback, 9.0).find(Role::Base) == Layer{Role::Base, 102, 9.0});
    }
    SUBCASE("and never after one that loops without end") {
        REQUIRE(playback.play(set, 100, 2.0));
        CHECK(playback == Playback{{Layer{Role::Base, 100, 2.0}}});
        REQUIRE(playback.queue(set, 102, 3.0, 0.5F));
        CHECK(*playback.find(Role::Next) == Layer{Role::Next, 102, Playback::never});
        CHECK(updated(playback, 1e12) == playback);
        CHECK(playback.find(Role::Next)->weight_at(1e12) == 0.0F);
        CHECK(playback.is_pose_constant(set));
        REQUIRE(playback.queue(set, 101, 3.0));
        CHECK(playback.is_pose_constant(set));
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
        CHECK(playback == Playback{{Layer{Role::Base, 100, 2.0}}});
        REQUIRE(playback.queue(set, 102, 2.0));
        playback.stop();
        CHECK(playback == Playback{});
    }
}

TEST_CASE("Playback changes the speed of an animation that loops and leaves it in the same pose") {
    const auto model = built(boned()).models.front();
    Files files{{"walk", moving({1, 5, 9, 13})}};
    data::Model entry;
    entry.animations = {{1, "walk"}};
    const auto set = AnimationSet::of(entry, model, reading(files));
    Playback playback;
    REQUIRE(playback.play(set, 1, 1.0));
    playback.set_speed(Role::Base, 2.0F, 3.0);
    CHECK(playback.find(Role::Base)->speed == 2.0F);
    CHECK(playback.find(Role::Base)->started == 2.0);
    playback.set_speed(Role::Base, 0.0F, 4.0);
    CHECK(playback.find(Role::Base)->speed == 2.0F);
    REQUIRE(playback.play(set, 1, 5.0, 1));
    const auto once = playback;
    playback.set_speed(Role::Base, 2.0F, 6.0);
    CHECK(playback == once);
}

TEST_CASE("Playback eases what it plays in and what that replaces out") {
    const auto model = built(boned()).models.front();
    Files files{{"stand", moving({1, 1})}, {"strike", moving({1, 5, 9, 13, 17})}, {"stagger", moving({2, 2})}};
    data::Model entry;
    entry.animations = {{0, "stand"}, {10, "strike"}, {11, "stagger"}};
    const auto set = AnimationSet::of(entry, model, reading(files));
    Playback playback;
    REQUIRE(playback.play(set, 0, 0.0));
    const auto weight = [&](Role role, double now) {
        const auto* layer = playback.find(role);
        REQUIRE(layer);
        return doctest::Approx(layer->weight_at(now));
    };

    SUBCASE("the base over the time asked for, and out again at its end") {
        REQUIRE(playback.play(set, 10, 1.0, 1, 0.5F));
        CHECK(0.0F == weight(Role::Base, 1.0));
        CHECK(0.15625F == weight(Role::Base, 1.125));
        CHECK(0.5F == weight(Role::Base, 1.25));
        CHECK(1.0F == weight(Role::Base, 1.5));
        CHECK(1.0F == weight(Role::Base, 4.5));
        CHECK(0.84375F == weight(Role::Base, 4.625));
        CHECK(0.0F == weight(Role::Base, 5.0));
        CHECK(1.0F == weight(Role::Leaving, 1.0));
        CHECK(0.12875F == weight(Role::Leaving, 1.25));
        CHECK(0.0F == weight(Role::Leaving, 1.5));

        REQUIRE(playback.queue(set, 0, 1.0, 0.25F));
        CHECK(0.0F == weight(Role::Next, 4.7));
        CHECK(0.5F == weight(Role::Next, 4.875));
        CHECK(1.0F == weight(Role::Next, 5.0));
        // Queued when the time left is shorter than the ease.
        REQUIRE(playback.queue(set, 0, 4.875, 0.25F));
        CHECK(playback.find(Role::Next)->started == 4.875);
        CHECK(0.0F == weight(Role::Next, 4.875));

        playback.update(1.5);
        CHECK_FALSE(playback.find(Role::Leaving));
        CHECK_FALSE(playback.find(Role::Base)->in);
        CHECK(1.0F == weight(Role::Base, 1.5));
    }
    SUBCASE("which keeps a still animation from holding still") {
        playback.stop();
        REQUIRE(playback.play(set, 11, 1.0, 0, 0.5F));
        CHECK_FALSE(playback.is_pose_constant(set));
        playback.update(1.5);
        CHECK(playback.is_pose_constant(set));
    }
    SUBCASE("one that is replaced while it is eased in leaves from where it was") {
        REQUIRE(playback.play(set, 10, 1.0, 0, 0.5F));
        REQUIRE(playback.play(set, 0, 1.25, 0, 0.5F));
        REQUIRE(playback.layers.size() == 3);
        CHECK(playback.layers[1].number == 10);
        CHECK(playback.layers[1].weight_at(1.25) == doctest::Approx(0.5F));
        CHECK(playback.layers[1].weight_at(1.5) == doctest::Approx(0.06625F));
        CHECK_FALSE(playback.is_pose_constant(set));
        playback.update(1.75);
        CHECK(playback == Playback{{Layer{Role::Base, 0, 1.25}}});
    }
    SUBCASE("an animation shorter than its easing is only eased out") {
        REQUIRE(playback.play(set, 11, 1.0, 1, 2.0F));
        CHECK(0.5F == weight(Role::Base, 1.0));
        CHECK(0.0F == weight(Role::Base, 2.0));
    }
    SUBCASE("what plays over the base outweighs it, and is eased out over its last half second") {
        REQUIRE(playback.play_over(set, 10, 1.0, 0.25F));
        CHECK(1.0F == weight(Role::Base, 2.0));
        CHECK(0.0F == weight(Role::Overlay, 1.0));
        CHECK(12.875F == weight(Role::Overlay, 1.125));
        CHECK(100.0F == weight(Role::Overlay, 2.0));
        CHECK(100.0F == weight(Role::Overlay, 4.5));
        CHECK(12.875F == weight(Role::Overlay, 4.75));
        CHECK(0.0F == weight(Role::Overlay, 5.0));

        // The current animation has less time left than the replacement takes to ease in.
        REQUIRE(playback.play_over(set, 11, 4.875, 0.25F));
        CHECK(playback.find(Role::Leaving)->ends == 5.0);
        CHECK(playback.find(Role::Overlay)->number == 11);
        playback.update(6.0);
        CHECK(playback == Playback{{Layer{Role::Base, 0, 0.0}}});
    }
    SUBCASE("what plays over the base at half the speed lasts twice as long") {
        REQUIRE(playback.play_over(set, 10, 1.0, 0.25F, 0.5F));
        CHECK(playback.find(Role::Overlay)->ends == 9.0);
        CHECK(playback.find(Role::Overlay)->speed == 0.5F);
        CHECK(100.0F == weight(Role::Overlay, 8.5));
        CHECK(12.875F == weight(Role::Overlay, 8.75));
        REQUIRE(playback.hold_over(set, 11, 1.0, 0.0F, 0.5F));
        CHECK(playback.find(Role::OverlayLoop)->speed == 0.5F);
    }
    SUBCASE("what is held over the base stays until it is let go") {
        REQUIRE(playback.hold_over(set, 11, 1.0, 0.25F));
        CHECK(6.4375F == weight(Role::OverlayLoop, 1.125));
        CHECK(50.0F == weight(Role::OverlayLoop, 1000.0));
        REQUIRE(playback.play_over(set, 10, 1.5));
        CHECK(playback.find(Role::OverlayLoop));
        playback.let_go(2.0, 0.5F);
        CHECK_FALSE(playback.find(Role::OverlayLoop));
        CHECK(50.0F == weight(Role::Leaving, 2.0));
        CHECK(0.0F == weight(Role::Leaving, 2.5));

        REQUIRE(playback.hold_over(set, 11, 3.0));
        playback.let_go(3.5, 0.0F);
        CHECK_FALSE(playback.find(Role::OverlayLoop));
    }
}

TEST_CASE("blended_pose gives each bone the average of the animations that move it") {
    auto scene = boned();
    formats::Gr2Transform other;
    other.position = {0, 7, 0};
    scene.skeletons[0].bones.push_back({"other", 0, other, no_change});
    const auto model = built(scene).models.front();
    const auto bound = [&](const Gr2Scene& file) { return model::Animation::bind(file, 0, model).value(); };
    const auto low = bound(moving({2, 2}));
    const auto high = bound(moving({6, 6}));
    auto elsewhere_file = moving({4, 4});
    elsewhere_file.track_groups[0].transform_tracks[0].name = "other";
    const auto elsewhere = bound(elsewhere_file);
    using Playing = std::vector<model::Weighted>;
    const auto xs = [&](const Playing& playing) {
        const auto pose = model::blended_pose(model, playing);
        return std::array{pose.at(0).position[0], pose.at(1).position[0]};
    };

    CHECK(xs({{&low, 0.0F, 0, 1.0F}, {&high, 0.0F, 0, 3.0F}})[0] == doctest::Approx(5.0F));
    CHECK(xs({{&low, 0.0F, 0, 1.0F}, {&elsewhere, 0.0F, 0, 100.0F}}) == std::array{2.0F, 4.0F});
    CHECK(xs({}) == std::array{10.0F, 0.0F});

    SUBCASE("with the bone's own transform where they weigh too little") {
        CHECK(xs({{&low, 0.0F, 0, 0.05F}})[0] == doctest::Approx(8.0F));
        CHECK(xs({{&low, 0.0F, 0, 0.2F}})[0] == doctest::Approx(2.0F));
        CHECK(xs({{&low, 0.0F, 0, 0.05F}, {&high, 0.0F, 0, 0.05F}})[0] == doctest::Approx(7.0F));
        CHECK(xs({{&low, 0.0F, 0, 0.05F}, {&high, 0.0F, 0, 0.5F}})[1] == 0.0F);
    }
    SUBCASE("a quaternion and its opposite are one rotation, and a blend is a unit quaternion") {
        const auto turned = [&](std::vector<float> quaternion) {
            auto file = moving({0, 0});
            file.track_groups[0].transform_tracks[0].orientation = {0, {0.0F}, std::move(quaternion)};
            return bound(file);
        };
        const auto still = turned({0, 0, 0, -1});
        const auto quarter = turned({0, 0, 1, 1});
        const auto pose = model::blended_pose(model, Playing{{&still, 0.0F, 0, 1.0F}, {&quarter, 0.0F, 0, 1.0F}});
        CHECK(pose[0].orientation[2] == doctest::Approx(0.382683F));
        CHECK(pose[0].orientation[3] == doctest::Approx(0.923880F));
    }
    SUBCASE("scale and shear are averaged too") {
        auto file = moving({0, 0});
        file.track_groups[0].transform_tracks[0].scale_shear = {0, {0.0F}, {3, 0, 0, 0, 3, 0, 0, 0, 3}};
        const auto large = bound(file);
        const auto pose = model::blended_pose(model, Playing{{&low, 0.0F, 0, 1.0F}, {&large, 0.0F, 0, 1.0F}});
        CHECK(pose[0].scale_shear == std::array<float, 9>{2, 0, 0, 0, 2, 0, 0, 0, 2});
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
    CHECK(x_at(playback, 2.99) == doctest::Approx(15.92F));
    // An animation played once, with nothing queued, leaves the skeleton in its own pose when it ends.
    CHECK(x_at(playback, 3.0) == doctest::Approx(10.0F));
    CHECK(x_at(playback, 40.0) == doctest::Approx(10.0F));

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
    SUBCASE("at a speed, an animation goes by so much faster and ends so much sooner") {
        REQUIRE(playback.play(set, 101, 10.0, 1, 0.0F, 2.0F));
        CHECK(x_at(playback, 10.25) == doctest::Approx(4.0F));
        CHECK(x_at(playback, 10.99) == doctest::Approx(15.84F));
        CHECK(x_at(playback, 11.0) == doctest::Approx(10.0F));
        REQUIRE(playback.play(set, 101, 20.0, 0, 0.0F, 0.5F));
        CHECK(x_at(playback, 22.0) == doctest::Approx(8.0F));
    }
    SUBCASE("from one animation to the next over the time asked for") {
        REQUIRE(playback.play(set, 102, 3.5, 0, 0.5F));
        // The old animation, at 22 and 24, has the weights 1 and 0.12875 against 0 and 0.5.
        CHECK(x_at(playback, 3.5) == doctest::Approx(22.0F));
        CHECK(x_at(playback, 3.75) == doctest::Approx((0.12875F * 23.0F + 0.5F * 21.0F) / 0.62875F));
        CHECK(x_at(playback, 4.0) == doctest::Approx(22.0F));
    }
    SUBCASE("an animation that the set lacks leaves the model as its skeleton holds it") {
        CHECK(x_of(drawable, model::pose_at(drawable, AnimationSet{}, playback, 2.0)) == doctest::Approx(10.0F));
    }
}
