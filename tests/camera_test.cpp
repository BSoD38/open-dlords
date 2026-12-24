#include "engine/camera/perspective.h"

#include <doctest/doctest.h>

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

// How far a picture of that size lies from the eye, in pixels.
float distance_in_pixels(float zoom, float width, float height) {
    return height / 2.0F / std::tan(camera::vertical_field_of_view(zoom, width / height) / 2.0F);
}

} // namespace

TEST_CASE("the picture lies its larger side, divided by the zoom, from the eye") {
    CHECK(distance_in_pixels(camera::collectors_zoom, 1024.0F, 768.0F) == doctest::Approx(640.0F));
    CHECK(distance_in_pixels(camera::collectors_zoom, 1920.0F, 1080.0F) == doctest::Approx(1200.0F));
    CHECK(distance_in_pixels(camera::steam_zoom, 1920.0F, 1080.0F) == doctest::Approx(1920.0F / 1.3F));
    CHECK(distance_in_pixels(1.0F, 800.0F, 600.0F) == doctest::Approx(800.0F));

    SUBCASE("by its height when it is higher than wide") {
        CHECK(distance_in_pixels(camera::collectors_zoom, 768.0F, 1024.0F) == doctest::Approx(640.0F));
        CHECK(distance_in_pixels(camera::steam_zoom, 1080.0F, 1920.0F) == doctest::Approx(1920.0F / 1.3F));
    }
    SUBCASE("a square picture goes by either side") {
        CHECK(distance_in_pixels(camera::collectors_zoom, 512.0F, 512.0F) == doctest::Approx(320.0F));
    }
}

TEST_CASE("the game's view is as wide whatever the shape of a wide picture, and its height follows") {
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

    SUBCASE("a picture higher than wide is as high as a wide one is wide") {
        CHECK(degrees(camera::vertical_field_of_view(camera::collectors_zoom, 3.0F / 4.0F)) ==
              doctest::Approx(77.32F).epsilon(0.0002));
        CHECK(degrees(camera::vertical_field_of_view(camera::collectors_zoom, 9.0F / 16.0F)) ==
              doctest::Approx(77.32F).epsilon(0.0002));
    }
}
