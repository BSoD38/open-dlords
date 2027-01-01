#include "ui.h"

using namespace odl;

void Ui::load_remark_box(const Game& game) {
    remark_box_.reset();
    steam_remark_box_.reset();
    const auto skin = ui_skin_of(Role::OverheadTexts, skins_, steam_version_);
    if (skin == data::UiSkin::Collectors) {
        remark_box_ = ui::RemarkBox{.text_font = bitmap_font(game, ui::RemarkBox::text_font_slot)};
    } else if (skin == data::UiSkin::Steam) {
        steam_remark_box_ =
            ui::SteamRemarkBox{.text_font = atlas_font(game, ui::SteamRemarkBox::text_font_number, false)};
    }
}

void Ui::add_remark_box(const Play& play, float width, float height) {
    const auto* remark = play.spoken_lines().overhead();
    if (remark == nullptr) {
        return;
    }
    if (remark_box_) {
        const auto& speaker = play.simulation().actors()[remark->speaker].creature;
        remark_box_->add(sprites_, *item_frame_, name_of(monsters_, speaker.kind), remark->text, width, height);
    } else if (steam_remark_box_) {
        steam_remark_box_->add(sprites_, *steam_item_frame_, remark->text, width, height);
    }
}
