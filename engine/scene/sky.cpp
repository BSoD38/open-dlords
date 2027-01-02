#include "engine/scene/sky.h"

#include "engine/assets/textures.h"
#include "engine/terrain/day.h"

#include <algorithm>
#include <utility>

namespace odl::scene {

namespace {

// The game scatters stars and clouds from whatever state its random number generator is in, so any odd seeds will do.
constexpr std::uint32_t star_seed = 12345;
constexpr std::uint32_t cloud_seed = 54321;

} // namespace

level::Colour as_colour(const data::FogColour::Rgb& rgb) {
    return {static_cast<float>(rgb[0]) / 255.0F, static_cast<float>(rgb[1]) / 255.0F,
            static_cast<float>(rgb[2]) / 255.0F};
}

Sky::Sky(const render::Device& device, VkRenderPass render_pass, const assets::Install& install)
    : Sky(device, render_pass, install.is_steam_version(), assets::sky_textures(install)) {}

void Sky::load_models(const assets::Tables& tables, const assets::ModelLibrary& library) {
    sky_models_ = tables.sky_models;
    light_factors_ = tables.prop_lights.usual;
    domes_.clear();
    loaded_sky_models_.reset();

    auto loaded = library.load_sky_models();
    dome_of_file_ = std::move(loaded.model_by_file);
    std::vector<render::SkyRenderer::DomeModel> models;
    domes_.reserve(loaded.models.size());
    for (const auto& model : loaded.models) {
        domes_.push_back(sky::dome_of(model));
        models.push_back({&domes_.back(), model.textures});
    }
    renderer_.set_domes(models);
}

Sky::Sky(const render::Device& device, VkRenderPass render_pass, bool steam_version, const sky::Textures& images)
    : renderer_(device, render_pass), rules_(steam_version ? sky::steam_rules : sky::collectors_rules),
      day_rules_(steam_version ? terrain::steam_rules : terrain::collectors_rules),
      clouds_(sky::Random(cloud_seed), {{{images.clouds[0].width, images.clouds[0].height},
                                         {images.clouds[1].width, images.clouds[1].height}}}) {
    renderer_.set_textures(images);
    sky::Random random(star_seed);
    renderer_.set_stars(sky::stars(random));
}

void Sky::advance(float seconds) {
    seconds_ += std::max(seconds, 0.0F);
    seconds_since_drawn_ += std::max(seconds, 0.0F);
    clouds_.advance(seconds);
}

void Sky::draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& view_projection, const Moment& moment) {
    const bool red_sky = sky::under_red_sky(rules_, moment.segment, moment.x, moment.z);
    const auto clouds = clouds_.quads();
    const auto day = terrain::day_colours(day_rules_, moment.daylight, red_sky).ground;

    std::vector<render::SkyRenderer::Dome> domes;
    if (!domes_.empty()) {
        const std::size_t sky = sky::sky_at(moment.hour, red_sky);
        const std::size_t weather = std::min(moment.weather, sky::weather_count - 1);
        // The first frame shows the sky of its hour; the game instead fades to it from the fair sky of the day.
        if (!loaded_sky_models_) {
            loaded_sky_models_.emplace(sky::SkyModels::Model{sky, weather});
        }
        loaded_sky_models_->advance(seconds_since_drawn_, sky, weather);
        const auto add = [&](const sky::SkyModels::Model& model, float opacity) {
            const auto dome = model.sky < sky_models_.skies()
                                  ? dome_of_file_[model.sky * sky_models_.weathers + model.weather]
                                  : std::nullopt;
            if (dome) {
                const auto light =
                    moment.under_water ? sky::underwater_dome_light(domes_[*dome], moment.fog, light_factors_)
                                       : sky::dome_light(domes_[*dome], day, weather, light_factors_);
                domes.push_back({*dome, opacity, light});
            }
        };
        add(loaded_sky_models_->shown(), 1.0F);
        if (const auto& incoming = loaded_sky_models_->incoming()) {
            add(*incoming, loaded_sky_models_->opacity());
        }
    }
    seconds_since_drawn_ = 0.0F;

    render::SkyRenderer::View view;
    view.view_projection = view_projection;
    view.domes = domes;
    if (!red_sky && !moment.under_water) {
        view.stars = render::SkyRenderer::Stars{sky::star_intensity(moment.daylight), moment.fog, seconds_};
        const auto moon = sky::moon_direction(moment.hour);
        view.moon = glm::vec3{moon.x, moon.y, moon.z};
    }
    if (!moment.under_water) {
        view.clouds = clouds;
    }
    view.cloud_light = day;
    view.red_sky_clouds = sky::has_red_sky_clouds(moment.segment, moment.x, moment.z);
    renderer_.draw(commands, extent, view);
}

} // namespace odl::scene
