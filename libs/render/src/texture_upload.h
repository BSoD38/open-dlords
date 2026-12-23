#pragma once

#include "odl/formats/picture.h"
#include "odl/render/device.h"
#include "odl/render/gpu_memory.h"

#include <cstdint>
#include <span>

namespace odl::render {

VkShaderModule make_shader(const Device& device, std::span<const std::uint32_t> code);

// Whether the pictures can be the levels of detail of one texture, largest first: each half as
// wide and as high as the one before, or one pixel where that one is.
bool can_upload(std::span<const formats::Picture> levels);

// A texture with those levels of detail, ready for a shader to read. Throws a RenderError for
// pictures that cannot be uploaded.
Image upload_texture(const Device& device, std::span<const formats::Picture> levels);

// A texture of two signed parts for each texel, by rows from the top. Throws a RenderError when
// the parts are not those of a picture of that size.
Image upload_signed_pairs(const Device& device, VkExtent2D extent, std::span<const std::int8_t> pairs);

} // namespace odl::render
