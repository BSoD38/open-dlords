#pragma once

#include "engine/render/targets.h"

#include <cstdint>
#include <functional>

// Renders `count` frames one after another, each a sixtieth of a second after the one before, and
// reports how long the parts of a frame take. `advance` advances the scene by that many seconds.
void time_frames(odl::render::OffscreenTarget& target, std::uint64_t count, const std::function<void(float)>& advance,
                 const odl::render::DrawFrame& draw, const odl::render::Colour& background);
