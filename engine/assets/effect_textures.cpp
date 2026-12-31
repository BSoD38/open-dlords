#include "engine/assets/effect_textures.h"

#include "engine/formats/al_texture.h"
#include "engine/formats/io.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <limits>
#include <stdexcept>
#include <string>

namespace odl::assets {

using formats::AlTexture;

EffectTextures::EffectTextures(const Install& install, const data::EffectTable& table)
    : files_(table.textures.size()), frame_counts_(table.textures.size()) {
    for (std::size_t number = 0; number < table.textures.size(); ++number) {
        const auto& path = table.textures[number];
        const auto file = path.empty() ? std::nullopt : install.find(path);
        if (!file) {
            continue;
        }
        try {
            const auto count = AlTexture::frame_count(formats::read_file_part(*file, 0, AlTexture::header_size));
            frame_counts_[number] =
                static_cast<std::uint16_t>(std::min<std::uint32_t>(count, std::numeric_limits<std::uint16_t>::max()));
            files_[number] = *file;
        } catch (const std::exception& error) {
            install.report("effect texture " + std::to_string(number) + ": " + error.what());
        }
    }
}

void EffectTextures::load_resident() {
    const auto read_all = [textures = *this] {
        Frames frames;
        for (std::size_t number = 0; number < textures.files_.size(); ++number) {
            try {
                frames.emplace(number, textures.load(number));
            } catch (const std::exception&) {
                // Reported when something asks for the texture.
            }
        }
        return frames;
    };
    resident_ = std::async(std::launch::async, read_all).share();
}

bool EffectTextures::is_resident(std::size_t number) const {
    return resident_.valid() && resident_.wait_for(std::chrono::seconds(0)) == std::future_status::ready &&
           resident_.get().contains(number);
}

std::vector<formats::Image> EffectTextures::load(std::size_t number) const {
    if (is_resident(number)) {
        return resident_.get().at(number);
    }
    if (number >= files_.size() || !files_[number]) {
        throw std::runtime_error("the game has no effect texture " + std::to_string(number));
    }
    return AlTexture::parse(formats::read_file(*files_[number])).frames_as_images();
}

} // namespace odl::assets
