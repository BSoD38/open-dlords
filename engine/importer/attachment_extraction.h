#pragma once

#include "engine/data/attachment_table.h"
#include "engine/importer/pe_image.h"

#include <cstddef>
#include <cstdint>

namespace odl::importer {

// Reads the table of the bones that objects are attached to and runs the game's own routines
// for each of `body_type_count` body types and for one past them: the routine that makes a creature's
// object, those that pick a body type's sockets and its hair, and those that give the model shown
// in place of an item's. The source is left unset.
data::AttachmentTable extract_attachments(const PeImage& image, std::size_t body_type_count);

// The entry address of the routine that dresses a creature.
std::uint32_t dress_routine(const PeImage& image);

} // namespace odl::importer
