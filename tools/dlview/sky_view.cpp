#include "sky_view.h"

#include "engine/formats/al_texture.h"
#include "engine/formats/io.h"
#include "engine/terrain/day.h"

#include <algorithm>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace fs = std::filesystem;
using namespace odl;

namespace {

constexpr std::string_view sky_folder = "sky";
constexpr std::string_view moon_pictures = "moon.al4";
constexpr std::array<std::string_view, 2> cloud_pictures{"cloud-lg.al8", "cloud-sm.al8"};
constexpr std::array<std::string_view, 2> red_sky_cloud_pictures{"firecloud-lg.al8", "firecloud-sm.al8"};

// The game scatters by wherever its random numbers stand: any odd numbers do.
constexpr std::uint32_t star_seed = 12345;
constexpr std::uint32_t cloud_seed = 54321;

// Picture `shown` of a file of the sky's folder, counted from 0 and round again past its last.
formats::Picture picture_of(const fs::path& game_dir, std::string_view name, std::size_t shown = 0) {
    try {
        const auto folder = formats::find_file_ignoring_case(game_dir, sky_folder);
        const auto path = folder ? formats::find_file_ignoring_case(*folder, name) : std::nullopt;
        if (!path) {
            throw std::runtime_error("the install has none");
        }
        const auto pictures = formats::AlTexture::parse(formats::read_file(*path));
        if (pictures.frames.empty()) {
            throw std::runtime_error("it holds no picture");
        }
        return pictures.frame_as_picture(shown % pictures.frames.size());
    } catch (const std::exception& error) {
        std::cerr << "dlview: no " << sky_folder << '/' << name << " in the sky, " << error.what() << '\n';
        return {};
    }
}

render::SkyRenderer::Pictures pictures_of(const fs::path& game_dir) {
    render::SkyRenderer::Pictures pictures;
    pictures.moon = picture_of(game_dir, moon_pictures, sky::moon_phase);
    for (std::size_t kind = 0; kind < cloud_pictures.size(); ++kind) {
        pictures.clouds[kind] = picture_of(game_dir, cloud_pictures[kind]);
        pictures.red_sky_clouds[kind] = picture_of(game_dir, red_sky_cloud_pictures[kind]);
    }
    return pictures;
}

} // namespace

SkyView::SkyView(const render::Device& device, VkRenderPass render_pass, const fs::path& game_dir,
                 bool steam_release)
    : SkyView(device, render_pass, steam_release, pictures_of(game_dir)) {}

SkyView::SkyView(const render::Device& device, VkRenderPass render_pass, bool steam_release,
                 const render::SkyRenderer::Pictures& pictures)
    : renderer_(device, render_pass), rules_(steam_release ? sky::steam_rules : sky::collectors_rules),
      day_rules_(steam_release ? terrain::steam_rules : terrain::collectors_rules),
      clouds_(sky::Random(cloud_seed), {{{pictures.clouds[0].width, pictures.clouds[0].height},
                                         {pictures.clouds[1].width, pictures.clouds[1].height}}}) {
    renderer_.set_pictures(pictures);
    sky::Random random(star_seed);
    renderer_.set_stars(sky::stars(random));
}

void SkyView::advance(float seconds) {
    seconds_ += std::max(seconds, 0.0F);
    clouds_.advance(seconds);
}

void SkyView::draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& eye_to_clip, const Moment& moment) {
    const bool red_sky = sky::under_red_sky(rules_, moment.segment, moment.x, moment.z);
    const auto clouds = clouds_.quads();

    render::SkyRenderer::View view;
    view.eye_to_clip = eye_to_clip;
    if (!red_sky) {
        view.stars = render::SkyRenderer::Stars{sky::star_strength(moment.daylight), moment.fog, seconds_};
        const auto moon = sky::moon_direction(moment.hour);
        view.moon = glm::vec3{moon.x, moon.y, moon.z};
    }
    view.clouds = clouds;
    view.cloud_light = terrain::day_colours(day_rules_, moment.daylight, red_sky).ground;
    view.red_sky_clouds = sky::clouds_of_the_red_sky(moment.segment, moment.x, moment.z);
    renderer_.draw(commands, extent, view);
}
