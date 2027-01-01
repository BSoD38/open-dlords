#pragma once

#include "engine/ui/options_screen.h"
#include "ui_sprites.h"

// What the tests of both pages of the options of the Collector's Edition share. The words are invented.
inline odl::ui::OptionsScreen made_options_screen() {
    return {.backdrop = {1, 800, 600},
            .white = {2, 1, 1},
            .buttons = {{{10, 93, 23}, {11, 93, 23}, {12, 93, 23}, {13, 93, 23}}},
            .title_font = font_of(3, 9),
            .label_font = font_of(4, 6),
            .value_font = font_of(5, 5),
            .word_font = font_of(6, 7),
            .words = {"TO KEYS", "TO SETTINGS", "AS IT WAS", "AWAY"},
            .more_word = "REST",
            .lines = {{{"SETTINGS", "THIS", "THAT"}, {"KEYS", "HERE", "THERE"}}}};
}
