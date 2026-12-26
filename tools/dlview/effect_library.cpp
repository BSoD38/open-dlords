#include "effect_library.h"

#include "engine/formats/al_texture.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/io.h"
#include "engine/importer/import.h"

#include <algorithm>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

using namespace odl;
namespace fs = std::filesystem;

EffectLibrary::EffectLibrary(const fs::path& game_dir, const fs::path& import_dir) {
    if (importer::import_needed(game_dir, import_dir)) {
        importer::import_game(game_dir, import_dir);
    }
    table_ = data::EffectTable::parse(formats::read_file(import_dir / data::EffectTable::file_name));
    files_.resize(table_.textures.size());
    frames_.resize(table_.textures.size());
    for (std::size_t number = 0; number < table_.textures.size(); ++number) {
        const auto& path = table_.textures[number];
        if (path.empty()) {
            continue;
        }
        const auto slash = path.find('/');
        const auto folder = formats::find_file_ignoring_case(game_dir, path.substr(0, slash));
        const auto file = folder ? formats::find_file_ignoring_case(*folder, path.substr(slash + 1)) : std::nullopt;
        if (!file) {
            continue;
        }
        try {
            const auto count =
                formats::AlTexture::frame_count(formats::read_file_part(*file, 0, formats::AlTexture::header_size));
            frames_[number] = static_cast<std::uint16_t>(
                std::min<std::uint32_t>(count, std::numeric_limits<std::uint16_t>::max()));
            files_[number] = *file;
        } catch (const std::exception& error) {
            std::cerr << "dlview: effect texture " << number << ": " << error.what() << '\n';
        }
    }
}

std::vector<formats::Image> EffectLibrary::load(std::size_t number) const {
    if (number >= files_.size() || !files_[number]) {
        throw std::runtime_error("the game has no effect texture " + std::to_string(number));
    }
    const auto texture = formats::AlTexture::parse(formats::read_file(*files_[number]));
    std::vector<formats::Image> frames;
    frames.reserve(texture.frames.size());
    for (std::size_t frame = 0; frame < texture.frames.size(); ++frame) {
        frames.push_back(texture.frame_as_image(frame));
    }
    return frames;
}
