#pragma once

#include "engine/assets/install.h"
#include "engine/audio/sound.h"

#include <cstdint>
#include <vector>

namespace odl::assets {

// Every sound effect of a game, decoded.
class SoundLibrary {
public:
    // Reads the files on all cores. A sound whose file cannot be read is reported and stays silent.
    explicit SoundLibrary(const Install& install);

    // The sound with `number` in MONSOUND.DAT. Null when there is none.
    const audio::Sound* find(std::int32_t number) const;

private:
    std::vector<audio::Sound> sounds_;
};

} // namespace odl::assets
