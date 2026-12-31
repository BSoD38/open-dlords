#include "engine/audio/sound.h"

#include <miniaudio.h>

#include <memory>
#include <stdexcept>
#include <string>

namespace odl::audio {

Sound decode(std::span<const std::byte> file) {
    auto config = ma_decoder_config_init(ma_format_s16, 1, 0);
    ma_uint64 count = 0;
    void* decoded = nullptr;
    const auto result = ma_decode_memory(file.data(), file.size(), &config, &count, &decoded);
    const auto release = [](void* memory) { ma_free(memory, nullptr); };
    const std::unique_ptr<void, decltype(release)> owner(decoded, release);
    if (result != MA_SUCCESS) {
        throw std::runtime_error(std::string("a sound that cannot be decoded: ") + ma_result_description(result));
    }
    const auto* samples = static_cast<const std::int16_t*>(decoded);
    return {{samples, samples + count}, config.sampleRate};
}

} // namespace odl::audio
