#pragma once

#include <string>
#include <string_view>

namespace odl::data {

// A random UUID (RFC 9562, version 4), in lower case.
std::string new_character_id();
// Whether `text` has the form of a UUID in lower case, and so is safe as the name of a folder.
bool is_character_id(std::string_view text);

} // namespace odl::data
