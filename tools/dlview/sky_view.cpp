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
constexpr std::string_view moon_file = "moon.al4";
constexpr std::array<std::string_view, 2> cloud_textures{"cloud-lg.al8", "cloud-sm.al8"};
constexpr std::array<std::string_view, 2> red_sky_cloud_textures{"firecloud-lg.al8", "firecloud-sm.al8"};

// The game scatters from whatever state its random number generator is in: any odd seeds do.
constexpr std::uint32_t star_seed = 12345;
constexpr std::uint32_t cloud_seed = 54321;

// Image `index` of a file of the sky's folder, a zero-based index that wraps past the last.
formats::Image image_of(const fs::path& game_dir, std::string_view name, std::size_t index = 0) {
    try {
        const auto folder = formats::find_file_ignoring_case(game_dir, sky_folder);
        const auto path = folder ? formats::find_file_ignoring_case(*folder, name) : std::nullopt;
        if (!path) {
            throw std::runtime_error("the install has none");
        }
        const auto images = formats::AlTexture::parse(formats::read_file(*path));
        if (images.frames.empty()) {
            throw std::runtime_error("it holds no image");
        }
        return images.frame_as_image(index % images.frames.size());
    } catch (const std::exception& error) {
        std::cerr << "dlview: no " << sky_folder << '/' << name << " in the sky, " << error.what() << '\n';
        return {};
    }
}

render::SkyRenderer::Textures textures_of(const fs::path& game_dir) {
    render::SkyRenderer::Textures images;
    images.moon = image_of(game_dir, moon_file, sky::moon_phase);
    for (std::size_t kind = 0; kind < cloud_textures.size(); ++kind) {
        images.clouds[kind] = image_of(game_dir, cloud_textures[kind]);
        images.red_sky_clouds[kind] = image_of(game_dir, red_sky_cloud_textures[kind]);
    }
    return images;
}

} // namespace

SkyView::SkyView(const render::Device& device, VkRenderPass render_pass, const fs::path& game_dir,
                 bool steam_release)
    : SkyView(device, render_pass, steam_release, textures_of(game_dir)) {}

SkyView::SkyView(const render::Device& device, VkRenderPass render_pass, bool steam_release,
                 const render::SkyRenderer::Textures& images)
    : renderer_(device, render_pass), rules_(steam_release ? sky::steam_rules : sky::collectors_rules),
      day_rules_(steam_release ? terrain::steam_rules : terrain::collectors_rules),
      clouds_(sky::Random(cloud_seed), {{{images.clouds[0].width, images.clouds[0].height},
                                         {images.clouds[1].width, images.clouds[1].height}}}) {
    renderer_.set_textures(images);
    sky::Random random(star_seed);
    renderer_.set_stars(sky::stars(random));
}

void SkyView::advance(float seconds) {
    seconds_ += std::max(seconds, 0.0F);
    clouds_.advance(seconds);
}

void SkyView::draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& view_projection,
                   const Moment& moment) {
    const bool red_sky = sky::under_red_sky(rules_, moment.segment, moment.x, moment.z);
    const auto clouds = clouds_.quads();

    render::SkyRenderer::View view;
    view.view_projection = view_projection;
    if (!red_sky) {
        view.stars = render::SkyRenderer::Stars{sky::star_intensity(moment.daylight), moment.fog, seconds_};
        const auto moon = sky::moon_direction(moment.hour);
        view.moon = glm::vec3{moon.x, moon.y, moon.z};
    }
    view.clouds = clouds;
    view.cloud_light = terrain::day_colours(day_rules_, moment.daylight, red_sky).ground;
    view.red_sky_clouds = sky::clouds_of_the_red_sky(moment.segment, moment.x, moment.z);
    renderer_.draw(commands, extent, view);
}
