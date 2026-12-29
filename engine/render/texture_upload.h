#pragma once

#include "engine/formats/image.h"
#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"

#include <cstdint>
#include <span>
#include <vector>

namespace odl::render {

// The functions below upload images with the next commands submitted, without waiting. A shader
// can sample them from the next frame on.

// Whether the images can be the mip levels of one texture, largest first: each half the width
// and height of the one before, but at least one pixel.
bool can_upload(std::span<const formats::Image> levels);

// A texture with those mip levels, ready to be sampled. Throws a RenderError for images
// that cannot be uploaded.
Image upload_texture(const Device& device, std::span<const formats::Image> levels);

// A texture of two signed channels per texel, in rows from the top. Throws a RenderError when
// `pairs` does not match the extent.
Image upload_rg8_snorm(const Device& device, VkExtent2D extent, std::span<const std::int8_t> pairs);

// A texture array of `count` layers of `size` by `size` pixels in the game's 16-bit colour
// format, each with a full mip chain down to one pixel, and all of them uninitialised.
Image make_rgb565_texture_array(const Device& device, std::uint32_t size, std::uint32_t count);

// Fills layer `number` of such a texture array with its mip levels, largest first, each RGB565
// in rows from the top. Throws a RenderError for levels that do not match the array's or a layer
// the array does not have.
void fill_rgb565(const Device& device, const Image& texture_array, std::uint32_t number,
                 std::span<const std::vector<std::uint16_t>> levels);

// A texture array of images of one size, each with a full mip chain down to one pixel. Throws a
// RenderError for an empty list, for images that differ in size, or for more than the device supports.
Image upload_texture_array(const Device& device, std::span<const formats::Image> images);

} // namespace odl::render
