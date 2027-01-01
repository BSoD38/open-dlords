#include "engine/camera/follow.h"
#include "engine/camera/perspective.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <numbers>

using namespace odl;

namespace {

float degrees(float radians) {
    return radians * 180.0F / std::numbers::pi_v<float>;
}

float horizontal_degrees(float zoom, float aspect) {
    return degrees(2.0F * std::atan(std::tan(camera::vertical_field_of_view(zoom, aspect) / 2.0F) * aspect));
}

// The focal length in pixels of a viewport of that size.
float distance_in_pixels(float zoom, float width, float height) {
    return height / 2.0F / std::tan(camera::vertical_field_of_view(zoom, width / height) / 2.0F);
}

} // namespace

TEST_CASE("the focal length in pixels is the viewport's larger dimension divided by the zoom") {
    CHECK(distance_in_pixels(camera::collectors_zoom, 1024.0F, 768.0F) == doctest::Approx(640.0F));
    CHECK(distance_in_pixels(camera::collectors_zoom, 1920.0F, 1080.0F) == doctest::Approx(1200.0F));
    CHECK(distance_in_pixels(camera::steam_zoom, 1920.0F, 1080.0F) == doctest::Approx(1920.0F / 1.3F));
    CHECK(distance_in_pixels(1.0F, 800.0F, 600.0F) == doctest::Approx(800.0F));

    SUBCASE("its height when the viewport is taller than wide") {
        CHECK(distance_in_pixels(camera::collectors_zoom, 768.0F, 1024.0F) == doctest::Approx(640.0F));
        CHECK(distance_in_pixels(camera::steam_zoom, 1080.0F, 1920.0F) == doctest::Approx(1920.0F / 1.3F));
    }
    SUBCASE("a square viewport uses either dimension") {
        CHECK(distance_in_pixels(camera::collectors_zoom, 512.0F, 512.0F) == doctest::Approx(320.0F));
    }
}

TEST_CASE("the horizontal field of view is the same at every landscape aspect ratio, and the vertical one follows") {
    for (const float aspect : {4.0F / 3.0F, 5.0F / 4.0F, 16.0F / 10.0F, 16.0F / 9.0F, 21.0F / 9.0F}) {
        CAPTURE(aspect);
        CHECK(horizontal_degrees(camera::collectors_zoom, aspect) == doctest::Approx(77.32F).epsilon(0.0002));
        CHECK(horizontal_degrees(camera::steam_zoom, aspect) == doctest::Approx(66.04F).epsilon(0.0002));
    }
    CHECK(degrees(camera::vertical_field_of_view(camera::collectors_zoom, 4.0F / 3.0F)) ==
          doctest::Approx(61.93F).epsilon(0.0002));
    CHECK(degrees(camera::vertical_field_of_view(camera::steam_zoom, 4.0F / 3.0F)) ==
          doctest::Approx(51.98F).epsilon(0.0002));
    CHECK(degrees(camera::vertical_field_of_view(camera::collectors_zoom, 16.0F / 9.0F)) ==
          doctest::Approx(48.46F).epsilon(0.0002));
    CHECK(degrees(camera::vertical_field_of_view(camera::steam_zoom, 16.0F / 9.0F)) ==
          doctest::Approx(40.17F).epsilon(0.0002));

    SUBCASE("a portrait viewport has the vertical field of view that a landscape one has horizontally") {
        CHECK(degrees(camera::vertical_field_of_view(camera::collectors_zoom, 3.0F / 4.0F)) ==
              doctest::Approx(77.32F).epsilon(0.0002));
        CHECK(degrees(camera::vertical_field_of_view(camera::collectors_zoom, 9.0F / 16.0F)) ==
              doctest::Approx(77.32F).epsilon(0.0002));
    }
}

namespace {

using formats::Vec3;

// A wall across the world at a z, which stops what comes from in front of it.
camera::Barriers wall_at(float z) {
    camera::Barriers barriers;
    barriers.obstacle = [z](const Vec3& from, const Vec3& to) -> std::optional<Vec3> {
        if (from.z <= z || to.z >= z) {
            return std::nullopt;
        }
        return from + (to - from) * ((from.z - z) / (from.z - to.z));
    };
    return barriers;
}

constexpr float frame = 1.0F / 60.0F;

void run(camera::FollowCamera& follower, const camera::Followed& whom, const camera::Barriers& barriers,
         float seconds, float each = frame) {
    for (float left = seconds; left > each / 2.0F; left -= each) {
        follower.update(each, whom, barriers);
    }
}

} // namespace

TEST_CASE("the camera is behind the player it follows, and looks over its shoulders at it") {
    camera::FollowCamera follower;
    camera::Followed player{{1000, 500, 2000}, 1648.0F, 256.0F};
    follower.update(frame, player, {});
    CHECK(follower.position().x == doctest::Approx(1000.0F - 2432.0F));
    CHECK(follower.position().y == doctest::Approx(500.0F + 1580.0F));
    CHECK(follower.position().z == doctest::Approx(2000.0F));
    CHECK(follower.ahead().x > 0.99F);
    CHECK(follower.ahead().y < 0.0F);
    CHECK(length(follower.ahead()) == doctest::Approx(1.0F));

    player.pitch = 128.0F;
    run(follower, player, {}, 3.0F);
    CHECK(follower.position().y == doctest::Approx(500.0F + 1580.0F + 2432.0F * std::sqrt(0.5F)).epsilon(0.001));
    player.pitch = -128.0F;
    run(follower, player, {}, 3.0F);
    CHECK(follower.position().y < 500.0F + 1580.0F);
    CHECK(follower.ahead().y > 0.0F);
}

TEST_CASE("the camera comes round the shorter way as the player turns, whatever the frame rate") {
    std::vector<Vec3> places;
    for (const float each : {1.0F / 30.0F, frame, 1.0F / 240.0F}) {
        camera::FollowCamera follower;
        camera::Followed player{{}, 1648.0F, 1000.0F};
        follower.update(each, player, {});
        player.heading = 24.0F;
        run(follower, player, {}, 0.1F, each);
        places.push_back(follower.position());
        // Behind a player who faces along z.
        CHECK(follower.position().z < -2300.0F);
        run(follower, player, {}, 3.0F, each);
        CHECK(follower.position().x == doctest::Approx(-2432.0F * std::sin(24.0F * 6.2831853F / 1024.0F)));
    }
    CHECK(length(places[0] - places[1]) < 60.0F);
    CHECK(length(places[2] - places[1]) < 60.0F);
}

TEST_CASE("the camera stays off the wall behind the player, and goes back when there is room") {
    camera::FollowCamera follower;
    const camera::Followed player{{0, 0, 0}, 1648.0F};
    run(follower, player, wall_at(-1000.0F), 2.0F);
    CHECK(follower.position().z > -900.0F);
    CHECK(follower.position().z < -500.0F);
    // The camera is raised, and looks down on the player.
    CHECK(follower.position().y > 1580.0F + 300.0F);
    run(follower, player, {}, 5.0F);
    CHECK(follower.position().z == doctest::Approx(-2432.0F).epsilon(0.001));
    CHECK(follower.position().y == doctest::Approx(1580.0F).epsilon(0.001));
}

TEST_CASE("the wheel sets how far off the camera is, within limits, and a swing turns it for a while") {
    camera::FollowCamera follower;
    const camera::Followed player{{0, 0, 0}, 1648.0F};
    follower.zoom(100.0F);
    run(follower, player, {}, 4.0F);
    CHECK(follower.position().z == doctest::Approx(-1024.0F).epsilon(0.001));
    follower.zoom(-100.0F);
    run(follower, player, {}, 6.0F);
    CHECK(follower.position().z == doctest::Approx(-8192.0F).epsilon(0.001));

    follower.swing(256.0F);
    for (int i = 0; i < 120; ++i) {
        follower.update(frame, player, {}, true);
    }
    CHECK(follower.position().x < -8192.0F);
    run(follower, player, {}, 5.0F);
    CHECK(std::abs(follower.position().x) < 1.0F);
}

TEST_CASE("an orbiting camera stays where it is swung to at the same distance, until it jumps") {
    camera::FollowCamera follower;
    follower.set_handling({.orbits = true});
    const camera::Followed player{{0, 0, 0}, 1648.0F};
    run(follower, player, {}, 1.0F);
    follower.swing(256.0F);
    run(follower, player, {}, 5.0F);
    CHECK(follower.position().x == doctest::Approx(-2432.0F).epsilon(0.001));
    CHECK(std::abs(follower.position().z) < 1.0F);
    CHECK(follower.swung() == 256.0F);
    follower.jump();
    follower.update(frame, player, {});
    CHECK(follower.position().z == doctest::Approx(-2432.0F));
    // Back to the game's camera, which goes behind the player.
    follower.swing(256.0F);
    run(follower, player, {}, 1.0F);
    follower.set_handling({});
    run(follower, player, {}, 5.0F);
    CHECK(follower.position().z == doctest::Approx(-2432.0F).epsilon(0.001));
}

TEST_CASE("a stiff camera turns, tilts and goes with the player in the same frame") {
    camera::Barriers barriers;
    barriers.ground = [](const Vec3&) { return -10000.0F; };
    camera::Followed player{{0, 0, 0}, 1648.0F};
    camera::FollowCamera stiff;
    stiff.set_handling({.stiff = true});
    stiff.update(frame, player, barriers);
    player = {{500, 0, 0}, 1648.0F, 256.0F, 60.0F};
    stiff.update(frame, player, barriers);
    // A camera that starts there is where it is to be at once.
    camera::FollowCamera at_rest;
    at_rest.update(frame, player, barriers);
    CHECK(length(stiff.position() - at_rest.position()) < 0.01F);
    CHECK(length(stiff.ahead() - at_rest.ahead()) < 0.0001F);

    // It is never in a wall, and goes back from one little by little.
    player = {{0, 0, 0}, 1648.0F};
    stiff.update(frame, player, wall_at(-1000.0F));
    CHECK(stiff.position().z > -1000.0F);
    stiff.update(frame, player, {});
    CHECK(stiff.position().z > -1200.0F);
}

TEST_CASE("the camera smoothing sets how fast the camera comes round, goes up and down and tilts") {
    struct Speeds {
        std::uint32_t smoothing;
        // How many times as fast as at a smoothing of 50.
        float angles;
        float tilt;
    };
    for (const auto& [smoothing, angles, tilt] : std::initializer_list<Speeds>{
             {0, 32.0F, 5.0F}, {25, 7.59375F, 3.0F}, {50, 1.0F, 1.0F}, {100, 0.5F, 1.0F}, {4000, 0.5F, 1.0F}}) {
        CAPTURE(smoothing);
        constexpr float seconds = 0.01F;
        const auto closed_in = [](float rate) { return 1.0F - std::exp(-rate * seconds); };
        camera::FollowCamera follower;
        follower.set_handling({.smoothing = smoothing});
        camera::Followed player{{}, 1648.0F};
        follower.update(seconds, player, {});
        const auto from = follower.position();
        const float tilted = std::asin(follower.ahead().y);
        player.heading = 100.0F;
        player.pitch = 100.0F;
        follower.update(seconds, player, {});
        const auto to = follower.position();
        // The place that the camera eases to at 14 a second, from its focus 1580 above the feet.
        const auto wanted = from + (to - from) * (1.0F / closed_in(14.0F));
        constexpr float units_of_a_radian = 512.0F / std::numbers::pi_v<float>;
        CHECK(std::atan2(-wanted.x, -wanted.z) * units_of_a_radian ==
              doctest::Approx(100.0F * closed_in(8.0F * angles)).epsilon(0.001));
        CHECK(std::asin((wanted.y - 1580.0F) / 2432.0F) * units_of_a_radian ==
              doctest::Approx(100.0F * closed_in(12.0F * angles)).epsilon(0.001));
        const float wanted_tilt = std::atan2(1648.0F * 0.825F - to.y, std::hypot(to.x, to.z));
        CHECK((std::asin(follower.ahead().y) - tilted) / (wanted_tilt - tilted) ==
              doctest::Approx(closed_in(24.0F * tilt)).epsilon(0.01));
    }
}

TEST_CASE("the camera stays over the ground, and on the player's side of the water") {
    camera::FollowCamera follower;
    camera::Followed player{{0, 0, 0}, 1648.0F, 0.0F, -192.0F};
    camera::Barriers barriers;
    barriers.ground = [](const Vec3& place) { return place.z < -1000.0F ? 1500.0F : 0.0F; };
    run(follower, player, barriers, 3.0F);
    CHECK(follower.position().y == 1756.0F);

    barriers.ground = {};
    barriers.under_water = [](const Vec3& place) { return place.y < 1500.0F; };
    run(follower, player, barriers, 3.0F);
    CHECK(follower.position().y == doctest::Approx(1700.0F).epsilon(0.01));
    player.feet.y = -1000.0F;
    player.pitch = 224.0F;
    run(follower, player, barriers, 3.0F);
    CHECK(follower.position().y == doctest::Approx(1300.0F).epsilon(0.01));
}

TEST_CASE("the camera comes to rest against what is in its way") {
    const auto comes_to_rest = [](const camera::Followed& player, const camera::Barriers& barriers) {
        camera::FollowCamera follower;
        run(follower, player, barriers, 6.0F);
        const auto rest = follower.position();
        float farthest = 0.0F;
        for (int i = 0; i < 120; ++i) {
            follower.update(frame, player, barriers);
            farthest = std::max(farthest, length(follower.position() - rest));
        }
        CHECK(farthest < 2.0F);
    };
    camera::Followed player{{0, 0, 0}, 1648.0F};

    SUBCASE("a wall behind the player") {
        for (float z = -300.0F; z > -2800.0F; z -= 100.0F) {
            CAPTURE(z);
            comes_to_rest(player, wall_at(z));
        }
    }
    SUBCASE("a wall that it sees over once it is raised") {
        for (const float z : {-300.0F, -1000.0F, -1600.0F, -2200.0F}) {
            for (float height = 1000.0F; height < 3000.0F; height += 100.0F) {
                CAPTURE(z);
                CAPTURE(height);
                auto low = wall_at(z);
                low.obstacle = [behind = low.obstacle, height](const Vec3& from, const Vec3& to) {
                    const auto hit = behind(from, to);
                    return hit && hit->y < height ? hit : std::nullopt;
                };
                comes_to_rest(player, low);
                auto looks_down = player;
                looks_down.pitch = 60.0F;
                comes_to_rest(looks_down, low);
            }
        }
    }
    SUBCASE("a ceiling") {
        for (float height = 1000.0F; height < 2600.0F; height += 100.0F) {
            CAPTURE(height);
            camera::Barriers barriers;
            barriers.obstacle = [height](const Vec3& from, const Vec3& to) -> std::optional<Vec3> {
                if (from.y >= height || to.y <= height) {
                    return std::nullopt;
                }
                return from + (to - from) * ((height - from.y) / (to.y - from.y));
            };
            player.pitch = 128.0F;
            comes_to_rest(player, barriers);
        }
    }
    SUBCASE("the surface of the water, from above and from below") {
        for (float surface = 200.0F; surface < 5000.0F; surface += 100.0F) {
            for (const float pitch : {-192.0F, -60.0F, 0.0F, 60.0F, 224.0F}) {
                CAPTURE(surface);
                CAPTURE(pitch);
                auto barriers = wall_at(-1000.0F);
                barriers.under_water = [surface](const Vec3& place) { return place.y < surface; };
                player.pitch = pitch;
                comes_to_rest(player, barriers);
                barriers.obstacle = {};
                comes_to_rest(player, barriers);
            }
        }
    }
}

TEST_CASE("the camera stays under a ceiling, never goes through a wall, and is at once where the player goes far") {
    camera::FollowCamera follower;
    camera::Followed player{{0, 0, 0}, 1648.0F};
    camera::Barriers barriers;
    barriers.obstacle = [](const Vec3& from, const Vec3& to) -> std::optional<Vec3> {
        if (from.y >= 1200.0F || to.y <= 1200.0F) {
            return std::nullopt;
        }
        return from + (to - from) * ((1200.0F - from.y) / (to.y - from.y));
    };
    run(follower, player, barriers, 3.0F);
    CHECK(follower.position().y == doctest::Approx(1000.0F));

    // A wall appears between the camera and the player from one frame to the next.
    camera::FollowCamera cut_off;
    run(cut_off, player, {}, 1.0F);
    CHECK(cut_off.position().z < -2000.0F);
    cut_off.update(frame, player, wall_at(-1000.0F));
    CHECK(cut_off.position().z > -1000.0F);

    player.feet = {40000, 0, 0};
    follower.update(frame, player, {});
    CHECK(follower.position().x == doctest::Approx(40000.0F));
    CHECK(follower.position().z == doctest::Approx(-2432.0F).epsilon(0.01));
}
