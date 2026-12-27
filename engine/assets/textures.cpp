#include "engine/assets/textures.h"

#include "engine/formats/al_texture.h"

#include <array>
#include <cstddef>
#include <exception>
#include <stdexcept>
#include <string_view>

namespace odl::assets {

namespace {

constexpr std::string_view moon = "sky/moon.al4";
constexpr std::array<std::string_view, 2> clouds{"sky/cloud-lg.al8", "sky/cloud-sm.al8"};
constexpr std::array<std::string_view, 2> red_sky_clouds{"sky/firecloud-lg.al8", "sky/firecloud-sm.al8"};

// The frame of that index, which wraps past the last.
formats::Image sky_texture(const Install& install, std::string_view file, std::size_t index = 0) {
    try {
        const auto texture = formats::AlTexture::parse(install.read(file));
        if (texture.frames.empty()) {
            throw std::runtime_error("it holds no image");
        }
        return texture.frame_as_image(index % texture.frames.size());
    } catch (const std::exception& error) {
        install.report("no " + std::string(file) + " in the sky, " + error.what());
        return {};
    }
}

} // namespace

std::optional<level::WaterTextures> water_textures(const Install& install, const std::string& reflection) {
    const auto environment_map = "waterart/" + (reflection.empty() ? "skywrapE.bmp" : reflection);
    try {
        return level::WaterTextures{
            formats::read_bmp_with_alpha(install.read(environment_map)),
            level::WaveBumpMap::from_heights(formats::read_indexed_bmp(install.read("waterart/WaterbumpB01.bmp")))};
    } catch (const std::exception& error) {
        install.report(std::string("no water, ") + error.what());
        return std::nullopt;
    }
}

sky::Textures sky_textures(const Install& install) {
    sky::Textures textures;
    textures.moon = sky_texture(install, moon, sky::moon_phase);
    for (std::size_t kind = 0; kind < clouds.size(); ++kind) {
        textures.clouds[kind] = sky_texture(install, clouds[kind]);
        textures.red_sky_clouds[kind] = sky_texture(install, red_sky_clouds[kind]);
    }
    return textures;
}

formats::IndexedImage ground_noise(const Install& install) {
    return formats::read_indexed_bmp(install.read("terrmap/RGBBUMPMAP.BMP"));
}

std::vector<formats::Image> road_textures(const Install& install) {
    return formats::AlTexture::parse(install.read("roadway/roadway.al8")).frames_as_images();
}

} // namespace odl::assets
