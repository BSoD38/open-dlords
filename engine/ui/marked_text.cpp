#include "engine/ui/marked_text.h"

#include <algorithm>
#include <cstddef>

namespace odl::ui {

namespace {

// How many bytes of `text` go on one line, if no marker ends it (1.5C `004602d0`, Steam `00461750`).
std::size_t size_of_a_line(const Font& font, std::string_view text, float width) {
    auto line = text.substr(0, count_fitting(font, text, width));
    if (line.empty()) {
        return text.size();
    }
    if (line.size() < text.size()) {
        line = line.substr(0, line.rfind(' '));
    }
    return line.find_last_not_of(' ') + 1;
}

} // namespace

std::vector<MarkedLine> lines_of(const Font& font, std::string_view text, float width) {
    std::vector<MarkedLine> lines;
    while (!text.empty()) {
        text.remove_prefix(std::min(text.find_first_not_of(' '), text.size()));
        const bool starts_paragraph = text.starts_with('@');
        std::size_t start = starts_paragraph || text.starts_with(']') ? 1 : 0;
        const bool is_title = text.substr(start).starts_with('%');
        start += is_title ? 1 : 0;
        // The markers are measured with the text.
        const auto end =
            std::max(start, std::min(size_of_a_line(font, text, width), text.find_first_of("%@]", start)));
        lines.push_back({text.substr(start, end - start), starts_paragraph, is_title});
        text.remove_prefix(end);
        if (is_title && text.starts_with('%')) {
            text.remove_prefix(1);
        }
    }
    return lines;
}

std::vector<std::string_view> wrapped(const Font& font, std::string_view text, float width) {
    std::vector<std::string_view> lines;
    for (auto start = text.find_first_not_of(' '); start != std::string_view::npos;
         start = text.find_first_not_of(' ')) {
        text.remove_prefix(start);
        const auto size = size_of_a_line(font, text, width);
        lines.push_back(text.substr(0, size));
        text.remove_prefix(size);
    }
    return lines;
}

} // namespace odl::ui
