#include "engine/data/character_id.h"

#include <cstddef>
#include <random>

namespace odl::data {

namespace {

constexpr std::string_view digits = "0123456789abcdef";
// `x` is any digit and `y` is one of 8 to b.
constexpr std::string_view form = "xxxxxxxx-xxxx-4xxx-yxxx-xxxxxxxxxxxx";

} // namespace

std::string new_character_id() {
    std::random_device random;
    std::string id(form);
    for (char& letter : id) {
        if (letter == 'x') {
            letter = digits[random() % 16];
        } else if (letter == 'y') {
            letter = digits[8 + random() % 4];
        }
    }
    return id;
}

bool is_character_id(std::string_view text) {
    if (text.size() != form.size()) {
        return false;
    }
    for (std::size_t i = 0; i < form.size(); ++i) {
        if (form[i] == '-' ? text[i] != '-' : digits.find(text[i]) == std::string_view::npos) {
            return false;
        }
    }
    return true;
}

} // namespace odl::data
