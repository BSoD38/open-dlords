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

float seconds_of(const std::filesystem::path& file) {
    const auto check = [](ma_result result) {
        if (result != MA_SUCCESS) {
            throw std::runtime_error(std::string("a file that cannot be played: ") + ma_result_description(result));
        }
    };
    ma_decoder decoder;
#ifdef _WIN32
    check(ma_decoder_init_file_w(file.c_str(), nullptr, &decoder));
#else
    check(ma_decoder_init_file(file.c_str(), nullptr, &decoder));
#endif
    const std::unique_ptr<ma_decoder, decltype(&ma_decoder_uninit)> owner(&decoder, ma_decoder_uninit);
    float seconds = 0;
    check(ma_data_source_get_length_in_seconds(&decoder, &seconds));
    return seconds;
}

} // namespace odl::audio
