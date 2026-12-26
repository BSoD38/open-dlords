#pragma once

#include "engine/formats/text.h"

#include <cstddef>
#include <stdexcept>
#include <string>

inline std::size_t number_argument(const std::string& text, const char* what) {
    const auto number = odl::formats::number_from<std::size_t>(text);
    if (!number) {
        throw std::runtime_error(std::string(what) + " must be a whole number, not \"" + text + '"');
    }
    return *number;
}
