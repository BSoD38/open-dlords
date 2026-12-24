#pragma once

#include "engine/formats/picture.h"
#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"

#include <cstdint>
#include <span>
#include <vector>

namespace odl::render {

VkShaderModule make_shader(const Device& device, std::span<const std::uint32_t> code);

// What follows gives the device pictures with what it is sent next, and waits for nothing: a
// shader reads them from the next frame on.

// Whether the pictures can be the levels of detail of one texture, largest first: each half as
// wide and as high as the one before, or one pixel where that one is.
bool can_upload(std::span<const formats::Picture> levels);

// A texture with those levels of detail, ready for a shader to read. Throws a RenderError for
// pictures that cannot be uploaded.
Image upload_texture(const Device& device, std::span<const formats::Picture> levels);

// A texture of two signed parts for each texel, by rows from the top. Throws a RenderError when
// the parts are not those of a picture of that size.
Image upload_signed_pairs(const Device& device, VkExtent2D extent, std::span<const std::int8_t> pairs);

// A stack of `count` square pictures of `side` pixels a side in the game's 16-bit colours, each
// with its levels of detail down to one pixel, and nothing in any of them yet.
Image make_rgb565_stack(const Device& device, std::uint32_t side, std::uint32_t count);

// Puts a picture into such a stack by its levels of detail, largest first, each RGB565 by rows
// from the top. Throws a RenderError for levels that are not the stack's or a number the stack
// does not have.
void fill_rgb565(const Device& device, const Image& stack, std::uint32_t number,
                 std::span<const std::vector<std::uint16_t>> levels);

// A stack of pictures of one size, each with its levels of detail down to one pixel. Throws a
// RenderError for none, or for pictures that differ in size.
Image upload_stack(const Device& device, std::span<const formats::Picture> pictures);

} // namespace odl::render
