#pragma once

#include "engine/render/targets.h"

#include <cstdint>
#include <functional>

// Draws `count` frames one after another, each a sixtieth of a second after the one before, and
// says how long the parts of a frame take. `advance` moves what is shown on by that many seconds.
void time_frames(odl::render::PictureTarget& target, std::uint64_t count, const std::function<void(float)>& advance,
                 const odl::render::DrawFrame& draw, const odl::render::Colour& background);
