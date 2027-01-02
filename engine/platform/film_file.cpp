#include "engine/platform/film_file.h"

#include <bink.h>

#include <array>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace odl::platform {

namespace {

bink_t* open(const std::filesystem::path& file) {
#ifdef _WIN32
    auto* stream = _wfopen(file.c_str(), L"rb");
#else
    auto* stream = std::fopen(file.c_str(), "rb");
#endif
    // It closes the stream, also when it fails.
    return bink_open_filepointer(stream, BINK_MODE_DISK);
}

} // namespace

void FilmFile::Close::operator()(bink_t* film) const { bink_close(film); }

FilmFile::FilmFile(const std::filesystem::path& file) : film_(open(file)) {
    if (!film_) {
        throw std::runtime_error("film: not a Bink file that can be read");
    }
    unsigned long width = 0;
    unsigned long height = 0;
    bink_info_video(film_.get(), &width, &height, nullptr);
    double microseconds = 0;
    bink_info_all(film_.get(), nullptr, nullptr, &microseconds);
    seconds_per_frame_ = microseconds * 1e-6;
    if (bink_enable_video(film_.get(), 1) != 0) {
        throw std::runtime_error("film: a picture that cannot be decoded");
    }
    image_ = {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), false,
              std::vector(std::size_t{width} * height * 4, std::byte{255})};

    unsigned char tracks = 0;
    std::array<unsigned char, 7> channels{};
    std::array<unsigned long, 7> rates{};
    bink_info_audio(film_.get(), &tracks, channels.data(), nullptr, rates.data());
    if (tracks != 0) {
        if (bink_enable_audio(film_.get(), 0, 1) != 0) {
            throw std::runtime_error("film: sound that cannot be decoded");
        }
        sound_ = Sound{channels[0], static_cast<int>(rates[0])};
    }
}

const formats::Image* FilmFile::next_frame() {
    const char result = std::exchange(has_begun_, true) ? bink_next(film_.get()) : bink_first(film_.get());
    if (result == BINK_DONE) {
        return nullptr;
    }
    const auto* rgb = result == BINK_MORE || result == BINK_LAST ? bink_get_video(film_.get()) : nullptr;
    if (rgb == nullptr) {
        throw std::runtime_error("film: a broken frame");
    }
    for (std::size_t at = 0; at < image_.rgba.size(); at += 4, rgb += 3) {
        std::memcpy(&image_.rgba[at], rgb, 3);
    }
    if (const auto bytes = bink_get_audio_size(film_.get(), 0); bytes != 0) {
        const auto before = samples_.size();
        samples_.resize(before + bytes / sizeof(std::int16_t));
        std::memcpy(&samples_[before], bink_get_audio(film_.get(), 0), bytes);
    }
    return &image_;
}

std::vector<std::int16_t> FilmFile::take_samples() { return std::exchange(samples_, {}); }

} // namespace odl::platform
