#pragma once

#include "engine/formats/image.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

struct bink_t;

namespace odl::platform {

// A Bink film, read from its start to its end.
class FilmFile {
public:
    struct Sound {
        int channels = 0;
        // In samples a second.
        int rate = 0;
    };

    // This and `next_frame` throw when the file cannot be read.
    explicit FilmFile(const std::filesystem::path& file);

    double seconds_per_frame() const { return seconds_per_frame_; }
    // Empty for a film without sound.
    const std::optional<Sound>& sound() const { return sound_; }
    // Null after the last frame. The image is valid until the next call.
    const formats::Image* next_frame();
    // The samples that `next_frame` has read since the last call, with those of the channels in turn. They run ahead
    // of the picture by three quarters of a second.
    std::vector<std::int16_t> take_samples();

private:
    struct Close {
        void operator()(bink_t* film) const;
    };

    std::unique_ptr<bink_t, Close> film_;
    bool has_begun_ = false;
    double seconds_per_frame_ = 0;
    std::optional<Sound> sound_;
    formats::Image image_;
    std::vector<std::int16_t> samples_;
};

} // namespace odl::platform
