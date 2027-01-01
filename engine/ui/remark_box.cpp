#include "engine/ui/remark_box.h"

#include "engine/ui/marked_text.h"
#include "engine/ui/steam_canvas.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace odl::ui {

namespace {

constexpr float line_step = 18.0F;

struct Lines {
    std::vector<std::string_view> texts;
    float widest = 0;

    Lines(const Font& font, std::string_view text, float width) : texts(wrapped(font, text, width)) {
        constexpr std::size_t most = 5;
        texts.resize(std::min(texts.size(), most));
        for (const auto line : texts) {
            widest = std::max(widest, width_of(font, line));
        }
    }
    float height() const { return line_step * static_cast<float>(texts.size()); }
};

} // namespace

void RemarkBox::add(std::vector<Sprite>& sprites, const ItemFrame& frame, std::string_view name, std::string_view text,
                    float screen_width, float screen_height) const {
    constexpr float least_width = 148.0F;
    const Lines lines(text_font, text, 488.0F);
    if (lines.texts.empty()) {
        return;
    }
    const CollectorsLayout layout(screen_width, screen_height);
    const CollectorsCanvas canvas(sprites, layout);
    const float middle = std::trunc(layout.width / 2.0F);
    const float width = std::max(lines.widest, least_width) + 32.0F;
    frame.add_frame(canvas, {middle - std::trunc(width / 2.0F) - 16.0F, 64.0F, width, lines.height() + 2.0F},
                    with_ascii_capitals(std::string(name)), 1.0F);
    float top = 86.0F;
    for (const auto line : lines.texts) {
        canvas.write_centred(text_font, line, middle, top);
        top += line_step;
    }
}

void SteamRemarkBox::add(std::vector<Sprite>& sprites, const SteamItemFrame& frame, std::string_view text,
                         float screen_width, float screen_height) const {
    const Lines lines(text_font, text, 426.0F);
    if (lines.texts.empty()) {
        return;
    }
    const SteamLayout layout(screen_width, screen_height);
    const SteamCanvas canvas(sprites, layout);
    const Rect box{SteamLayout::width / 2.0F - std::trunc(lines.widest / 2.0F), 120.0F, lines.widest + 30.0F,
                   lines.height() + 36.0F};
    add_steam_frame(sprites, layout, frame.texture, frame.white, box);
    float stands_on = box.y + 25.0F;
    for (const auto line : lines.texts) {
        canvas.write(text_font, line, box.x + 13.0F, stands_on);
        stands_on += line_step;
    }
}

} // namespace odl::ui
