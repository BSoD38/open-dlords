#include "sky_view.h"

#include "model_library.h"

#include "engine/formats/al_texture.h"
#include "engine/formats/io.h"
#include "engine/terrain/day.h"

#include <algorithm>
#include <exception>
#include <iostream>
#include <map>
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

void SkyView::load_models(const ModelLibrary& library) {
    sky_models_ = library.sky_models();
    light_factors_ = library.prop_lights().usual;
    domes_.clear();
    dome_of_file_.clear();
    models_in_the_sky_.reset();

    std::vector<model::Drawable> files;
    std::map<std::string, std::optional<std::size_t>> read;
    for (const auto& file : sky_models_.files) {
        const auto [place, is_new] = read.try_emplace(file);
        if (is_new) {
            try {
                auto drawable = library.load_sky_model(file);
                if (!drawable) {
                    throw std::runtime_error("the install has none");
                }
                place->second = files.size();
                files.push_back(std::move(*drawable));
            } catch (const std::exception& error) {
                std::cerr << "dlview: no " << file << " in the sky, " << error.what() << '\n';
            }
        }
        dome_of_file_.push_back(place->second);
    }
    std::vector<render::SkyRenderer::DomeModel> models;
    domes_.reserve(files.size());
    for (const auto& file : files) {
        domes_.push_back(sky::dome_of(file));
        models.push_back({&domes_.back(), file.textures});
    }
    renderer_.set_domes(models);
}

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
    seconds_since_drawn_ += std::max(seconds, 0.0F);
    clouds_.advance(seconds);
}

void SkyView::draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& view_projection,
                   const Moment& moment) {
    const bool red_sky = sky::under_red_sky(rules_, moment.segment, moment.x, moment.z);
    const auto clouds = clouds_.quads();
    const auto day = terrain::day_colours(day_rules_, moment.daylight, red_sky).ground;

    std::vector<render::SkyRenderer::Dome> domes;
    if (!domes_.empty()) {
        const std::size_t sky = sky::sky_at(moment.hour, red_sky);
        const std::size_t weather = std::min(moment.weather, sky::weather_count - 1);
        // The view opens under the sky of its hour, where the game fades to it from the fair sky of the day.
        if (!models_in_the_sky_) {
            models_in_the_sky_.emplace(sky::SkyModels::Model{sky, weather});
        }
        models_in_the_sky_->advance(seconds_since_drawn_, sky, weather);
        const auto add = [&](const sky::SkyModels::Model& model, float opacity) {
            const auto dome = model.sky < sky_models_.skies()
                                  ? dome_of_file_[model.sky * sky_models_.weathers + model.weather]
                                  : std::nullopt;
            if (dome) {
                domes.push_back({*dome, opacity, sky::dome_light(domes_[*dome], day, weather, light_factors_)});
            }
        };
        add(models_in_the_sky_->shown(), 1.0F);
        if (const auto& incoming = models_in_the_sky_->incoming()) {
            add(*incoming, models_in_the_sky_->opacity());
        }
    }
    seconds_since_drawn_ = 0.0F;

    render::SkyRenderer::View view;
    view.view_projection = view_projection;
    view.domes = domes;
    if (!red_sky) {
        view.stars = render::SkyRenderer::Stars{sky::star_intensity(moment.daylight), moment.fog, seconds_};
        const auto moon = sky::moon_direction(moment.hour);
        view.moon = glm::vec3{moon.x, moon.y, moon.z};
    }
    view.clouds = clouds;
    view.cloud_light = day;
    view.red_sky_clouds = sky::clouds_of_the_red_sky(moment.segment, moment.x, moment.z);
    renderer_.draw(commands, extent, view);
}
