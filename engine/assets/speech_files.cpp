#include "engine/assets/speech_files.h"

#include "engine/audio/sound.h"

#include <array>
#include <cstdio>
#include <exception>

namespace odl::assets {

namespace {

// shortcut: English, as the texts are; take the letter of the language once the player can choose one.
constexpr char language = 'E';

} // namespace

std::string SpeechFiles::name_of(std::int32_t script, std::int32_t message) {
    std::array<char, 80> name{};
    // The game goes on from part 00 to 01 and so forth while there is such a file, which no version has.
    std::snprintf(name.data(), name.size(), "speech/%03d-1622wav/%cC%04d00_%03d.wav", script, language, message,
                  script);
    return name.data();
}

std::optional<SpeechFiles::Recording> SpeechFiles::find(std::int32_t script, std::int32_t message) {
    const auto [found, is_new] = found_.try_emplace({script, message});
    if (is_new) {
        const auto name = name_of(script, message);
        if (const auto file = install_.find(name)) {
            try {
                found->second = {*file, audio::seconds_of(*file)};
            } catch (const std::exception& error) {
                install_.report(name + ": " + error.what());
            }
        }
    }
    return found->second;
}

} // namespace odl::assets
