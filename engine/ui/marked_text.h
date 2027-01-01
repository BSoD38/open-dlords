#pragma once

#include "engine/ui/text.h"

#include <string_view>
#include <vector>

// The texts of TEXTPAK.000 and QUESTTEXT.PAK, whose markers are `@`, `]` and `%` (docs/systems/ui/quests.md).
namespace odl::ui {

struct MarkedLine {
    // Without its markers. Part of the text that was broken.
    std::string_view text;
    // It follows an `@`.
    bool starts_paragraph = false;
    // It is between two `%`.
    bool is_title = false;

    bool operator==(const MarkedLine&) const = default;
};

// Breaks `text`, in UTF-8, into lines no wider than `width` at a scale of 1 (1.5C `004e7d00` and `004e7580`, Steam
// `00502450`). The caller limits how many there are, and adds the empty lines that Steam has after an `@`.
std::vector<MarkedLine> lines_of(const Font& font, std::string_view text, float width);

// The same for a text without markers, in which those characters stand for themselves.
std::vector<std::string_view> wrapped(const Font& font, std::string_view text, float width);

} // namespace odl::ui
