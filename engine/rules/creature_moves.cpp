#include "engine/rules/creature_moves.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace odl::rules {

namespace {

constexpr std::uint8_t no_style = 0xFF;
constexpr std::uint8_t back_swing = 1;

std::size_t action_of(std::uint8_t style) {
    switch (style) {
    case 1: return 26;
    case 2: return 27;
    case 3: return 28;
    case 4: return 40;
    case 5: return 64;
    case 6: return 65;
    case 7: return 66;
    case 8: return 67;
    case 9: return 70;
    case 10: return 71;
    case 0xB: return 72;
    case 0xC: return 73;
    case 0xD: return 74;
    case 0xE: return 75;
    case 0xF: return 41;
    case 0x10: return 79;
    case 0x11: return 82;
    case 0x12: return 84;
    case 0x13: return 96;
    case 0x14: return 95;
    case 0x15: return 101;
    case 0x16: return 102;
    case 0x17: return 103;
    case 0x18: return 104;
    case 0x19: return 105;
    case 0x1A: return 121;
    case 0x1B: return 106;
    case 0x1C: return 107;
    case 0x1D: return 108;
    case 0x1E: return 109;
    case 0x1F: return 110;
    case 0x20: return 122;
    case 0x2B: return 134;
    case 0x2C: return 135;
    case 0x2D: return 136;
    case 0x2E: return 137;
    case 0x3B: return 160;
    case 0x3C: return 123;
    case 0x3D: return 124;
    default: return 10;
    }
}

std::uint8_t combo_state_after(std::uint8_t style, std::size_t body_type) {
    const auto is_one_of = [body_type](std::initializer_list<std::size_t> body_types) {
        for (const auto each : body_types) {
            if (each == body_type) {
                return true;
            }
        }
        return false;
    };
    switch (style) {
    case 5: return 1;
    case 6: return 2;
    case 7: return body_type == 0x30 ? 3 : 0;
    case 10: return 0x15;
    case 0xC: return 0xB;
    case 0xD: return body_type == 0x53 ? 0 : 0xC;
    case 0xE: return body_type == 0x30 ? 0xD : 0;
    case 0x15: return 0x3D;
    case 0x16: return 0x3E;
    case 0x17: return 0x3F;
    case 0x18: return is_one_of({0x2E, 0x93, 0x94, 0x45, 0x49, 0x55, 0x9C, 0x9D}) ? 0 : 0x40;
    case 0x19: return 0x41;
    case 0x1B: return 0x47;
    case 0x1C: return 0x48;
    case 0x1D: return 0x49;
    case 0x1E: return is_one_of({0x2E, 0x93, 0x94}) ? 0 : 0x4A;
    case 0x1F: return 0x4B;
    case 0x2F: return 0x1F;
    case 0x30: return 0x20;
    case 0x31: return 0x21;
    case 0x32: return body_type == 0x4D ? 0 : 0x22;
    case 0x33: return 0x29;
    case 0x34: return 0x2A;
    case 0x35: return 0x2B;
    case 0x36: return 0x2C;
    case 0x37: return 0x33;
    case 0x38: return 0x34;
    case 0x39: return 0x35;
    case 0x3A: return 0x36;
    default: return 0;
    }
}

StyleBonus bonus_of(std::uint8_t style, std::size_t body_type, const Roll& roll) {
    switch (style) {
    case 1:
    case 0x10: return {.strike = 1};
    case 9: return {.strike = 2};
    case 4:
    case 5:
    case 0x15: return {.more_reach = 256};
    case 0xF:
        return body_type == 0x19 || body_type == 0x98
                   ? StyleBonus{.strike = 2, .damage_bonus_percent = 100, .more_reach = 256}
                   : StyleBonus{.more_reach = 256};
    case 0x11:
        return body_type == 0x4F ? StyleBonus{.strike = 4, .damage_bonus_percent = 200, .more_reach = 512}
                                 : StyleBonus{};
    case 0x1A:
    case 0x20: return {.strike = 4, .damage_bonus_percent = 100, .more_reach = 256};
    case 0x2B: return {.strike = 2, .damage_bonus_percent = 400, .more_reach = 256};
    case 0x2C:
    case 0x2D: return {.strike = 2, .damage_bonus_percent = 300, .more_reach = 768};
    case 0x30:
    case 0x32:
    case 0x34:
    case 0x36:
    case 0x38:
    case 0x3A: return {.damage_bonus_percent = 100};
    case 0x3B: return {.strike = 2, .damage_bonus_percent = 50 + static_cast<int>(roll(50)), .more_reach = 256};
    case 0x3C:
    case 0x3D: return {.strike = 2, .damage_bonus_percent = 100, .more_reach = 256};
    default: return {};
    }
}

Move hit(std::uint8_t style, float after, float busy = 0) {
    Move move;
    move.style = style;
    move.action = action_of(style);
    move.hits.push_back({after});
    move.busy = busy;
    return move;
}

Move twice(Move move, float after) {
    move.hits.push_back({after, std::nullopt, true});
    return move;
}

Move swept(Move move, float after, const Hit::Sweep& sweep) {
    const bool second = std::ranges::any_of(move.hits, [](const Hit& hit) { return hit.sweep.has_value(); });
    move.hits.push_back({after, sweep, second});
    return move;
}

Move only_swept(std::uint8_t style, float after, const Hit::Sweep& sweep, float busy) {
    auto move = hit(style, after, busy);
    move.hits.front().sweep = sweep;
    return move;
}

// The times of a combo are in milliseconds here, as the game has them.
Move combo(Move move, float takes, float window, float extra_time = 0) {
    move.takes = takes / 1000.0F;
    move.extra_time = extra_time / 1000.0F;
    move.window = window / 1000.0F;
    return move;
}

Move showing(Move move, std::size_t action) {
    move.action = action;
    return move;
}

Move heard(Move move, std::vector<float> swings) {
    move.swings = std::move(swings);
    return move;
}

Move swung_back() { return heard(hit(back_swing, 0.525F), {0.45F}); }

// The weapon stance that gives a human-shaped body type the swings of a player character
// (docs/formats/tables/body-table.md, "Styles"): 1, 2, 3, 5 or 6. 0 for a body type that does not fight like a player.
int stance_of(std::size_t body_type) {
    switch (body_type) {
    case 0x3E:
    case 0x4E:
    case 0x51:
    case 0x54:
    case 0x62:
    case 0x64:
    case 0x66:
    case 0x6C:
    case 0x6E:
    case 0x70:
    case 0x71:
    case 0x74:
    case 0x75:
    case 0x7B:
    case 0x81:
    case 0x82:
    case 0x84:
    case 0x87:
    case 0x89:
    case 0x8A:
    case 0x8B:
    case 0x8E:
    case 0x8F:
    case 0x9E:
    case 0xA1: return 1;
    case 0x50:
    case 0x5E:
    case 0x6B:
    case 0x6D:
    case 0x76:
    case 0x90: return 2;
    case 0x65:
    case 0x72:
    case 0x86: return 3;
    case 0x47:
    case 0x52:
    case 0x85: return 5;
    case 0x88:
    case 0x8C:
    case 0x8D: return 6;
    default: return 0;
    }
}

// `opener`: the style that starts a combo. Without one it is rolled, as for a creature.
Move fist_move(const Attacker& who, const Roll& roll, std::optional<std::uint8_t> opener = std::nullopt) {
    const auto punch = [](std::uint8_t style) { return combo(twice(hit(style, 0.2F), 0.53F), 600, 350); };
    const auto low_kick = [&roll](std::uint8_t style) {
        switch (roll(3)) {
        case 0: return showing(combo(hit(style, 0.33F, 0.66F), 500, 350), 111);
        case 1: return showing(combo(hit(style, 0.3F, 0.76F), 600, 350), 112);
        default: return showing(combo(twice(hit(style, 0.43F, 1.06F), 0.76F), 900, 350), 113);
        }
    };
    const auto high_kick = [](std::uint8_t style, std::size_t action) {
        return showing(combo(twice(hit(style, 0.2F, 1.46F), 1.03F), 1350, 350), action);
    };
    const auto jump_kick = hit(jump_kick_style, 0.23F);
    if (who.leaps) {
        return jump_kick;
    }
    switch (who.combo_state) {
    case 0x1F: return low_kick(0x30);
    case 0x20: return punch(0x31);
    case 0x21:
    case 0x22: return hit(0x2B, 0.5F, 1.3F);
    case 0x29: return high_kick(0x34, 114);
    case 0x2A: return punch(0x35);
    case 0x2B:
    case 0x2C: return heard(only_swept(0x2C, 1.03F, {256, 1279, 0.36F}, 1.7F), {0.66F});
    case 0x33: return high_kick(0x38, 115);
    case 0x34: return punch(0x39);
    case 0x35:
    case 0x36: return heard(only_swept(0x2D, 1.03F, {1792, 769, 0.36F}, 1.7F), {0.66F});
    default: break;
    }
    if (opener) {
        return *opener == jump_kick_style ? jump_kick
               : *opener == back_swing   ? twice(hit(back_swing, 0.2F), 0.53F)
                                         : punch(*opener);
    }
    const auto rolled = roll(4);
    return punch(rolled < 2 ? 0x2F : rolled == 2 ? 0x33 : 0x37);
}

// `stance`: 0, 1, 2, 3, 5 or 6. A creature has no stance 0.
Move human_move(int stance, const Attacker& who, const Roll& roll, std::optional<std::uint8_t> opener = std::nullopt) {
    if (stance == 6) {
        return fist_move(who, roll, opener);
    }
    const auto style = [&]() -> std::uint8_t {
        switch (who.combo_state) {
        case 0x3D: return 0x16;
        case 0x3E: return 0x17;
        case 0x3F: return stance == 1 || stance == 3 ? 0x1A : 0x18;
        case 0x40: return 0x1A;
        case 0x47: return 0x1C;
        case 0x48: return 0x1D;
        case 0x49: return stance == 2 ? 0x1E : 0x20;
        case 0x4A: return 0x20;
        default: return opener ? *opener : roll(2) == 0 ? 0x15 : 0x1B;
        }
    }();
    if (style == back_swing) {
        return swung_back();
    }
    if (stance == 0) {
        return style == 0x15 || style == 0x1B ? combo(hit(style, 0.65F), 800, 300) : hit(style, 0.5F);
    }
    if (style == 0x1A) {
        switch (stance) {
        case 1: return twice(hit(style, 0.33F, 1.4F), 0.95F);
        case 2: return twice(hit(style, 0.73F, 2.2F), 1.66F);
        case 3:
            return heard(swept(swept(twice(hit(style, 0.73F, 1.8F), 0.76F), 1.1F, {0, 256, 0.16F}), 1.1F,
                               {1024, 768, 0.16F}),
                         {0.63F, 1.0F});
        default: return twice(hit(style, 0.83F, 2.5F), 1.7F);
        }
    }
    if (style == 0x20) {
        switch (stance) {
        case 1: return twice(only_swept(style, 0.33F, {1023, 0, 0.43F}, 1.6F), 0.76F);
        case 2: return heard(twice(only_swept(style, 0.23F, {1023, 256, 0.33F}, 1.5F), 0.96F), {0.23F, 0.86F});
        case 3:
            return heard(swept(only_swept(style, 0.3F, {1023, 0, 0.53F}, 1.5F), 0.16F, {1023, 0, 0.36F}),
                         {0.51F, 0.06F});
        default: return swept(only_swept(style, 0.63F, {768, 1280, 0.23F}, 2.5F), 1.43F, {1280, 768, 0.16F});
        }
    }
    struct Swing {
        float lands;
        float takes;
        float window;
        float second = 0;
    };
    // By stance: 1, 2, 3 and 5.
    using Swings = std::array<Swing, 4>;
    const auto swings = [style]() -> Swings {
        switch (style) {
        case 0x15: return {{{0.43F, 400, 400}, {0.5F, 750, 350}, {0.3F, 800, 300, 0.73F}, {0.66F, 700, 400}}};
        case 0x16: return {{{0.36F, 400, 400}, {0.3F, 500, 400}, {0.2F, 650, 300, 0.5F}, {0.76F, 700, 400}}};
        case 0x17: return {{{0.33F, 500, 400}, {0.36F, 500, 400}, {0.36F, 400, 300, 0.4F}, {0.66F, 800, 400}}};
        case 0x18: return {{{0.36F, 400, 400}, {0.36F, 500, 400}, {0.36F, 400, 400}, {0.53F, 600, 400}}};
        case 0x1B: return {{{0.4F, 550, 400}, {0.46F, 750, 400}, {0.33F, 800, 300, 0.66F}, {0.66F, 700, 400}}};
        case 0x1C: return {{{0.4F, 550, 400}, {0.3F, 500, 400}, {0.23F, 600, 300, 0.36F}, {0.36F, 400, 400}}};
        case 0x1D: return {{{0.4F, 550, 400}, {0.2F, 350, 400}, {0.16F, 450, 300, 0.33F}, {0.63F, 500, 400}}};
        default: return {{{0.33F, 400, 400}, {0.16F, 300, 400}, {0.33F, 400, 400}, {0.33F, 400, 400}}};
        }
    }();
    const auto& swing = swings.at(stance == 5 ? 3 : static_cast<std::size_t>(stance) - 1);
    auto move = combo(hit(style, swing.lands), swing.takes, swing.window);
    return swing.second > 0 ? twice(std::move(move), swing.second) : move;
}

Move move_of(const Attacker& who, const Roll& roll) {
    const auto coin = [&roll] { return roll(2) == 0; };
    const auto combo_state = who.combo_state;
    switch (who.body_type) {
    case 4:
    case 5: {
        auto move = hit(no_style, 0.35F);
        move.action.reset();
        return move;
    }
    case 8: return coin() ? hit(0, 0.35F) : swung_back();
    case 9:
    case 0x91: return heard(hit(2, 0.1F), {0.01F});
    case 10:
    case 0xC:
    case 0xD: return who.claws ? heard(hit(3, 0.45F), {0.25F}) : hit(0, 0.35F);
    case 0xE:
    case 0x36:
    case 0x37:
    case 0x38: {
        if (combo_state == 0xB) {
            return combo(hit(0xD, 0.4F), 400, 400);
        }
        if (combo_state == 0xC) {
            return hit(0xE, 0.33F);
        }
        const auto opener = roll(12);
        return opener < 6    ? combo(hit(0xC, 0.4F), 400, 500)
               : opener < 9  ? hit(0, 0.35F)
               : opener < 11 ? hit(4, 0.4F)
                             : swung_back();
    }
    case 0xF:
    case 0x11:
    case 0x16:
    case 0x17:
    case 0x1C: {
        const auto opener = roll(6);
        return opener < 3 ? hit(0, 0.35F) : opener == 3 ? swung_back() : hit(4, 0.4F);
    }
    case 0x10: return who.claws ? twice(hit(who.leaps ? 9 : 8, 0.3F, 1.2F), 0.6F) : hit(2, 0.35F, 0.9F);
    case 0x13: {
        if (combo_state == 0x15) {
            return hit(0xB, 0.25F);
        }
        if (combo_state == 0xB) {
            return combo(hit(0xD, 0.45F), 500, 200, 100);
        }
        if (combo_state == 0xC) {
            return hit(0xE, 0.45F);
        }
        const auto opener = roll(9);
        return opener < 3   ? combo(hit(10, 0.45F), 600, 200, 100)
               : opener < 5 ? hit(0, 0.5F)
                            : combo(hit(0xC, 0.45F), 550, 200, 100);
    }
    case 0x14: return combo_state == 0x15 ? hit(0xB, 0.25F) : combo(hit(10, 0.45F), 600, 200, 100);
    case 0x15: return hit(2, 0.3F, 0.9F);
    case 0x19:
    case 0x98: {
        if (combo_state != 0x15 && roll(5) == 0) {
            return hit(0xF, 0.95F, 1.6F);
        }
        auto move = combo_state == 0x15 ? hit(0xB, 0.45F) : combo(hit(10, 0.6F), 850, 300);
        const auto rests = who.kind == 416 && roll(8) == 0;
        move.busy = rests ? 3.0F : 1.5F;
        move.min_wait = rests ? 3.0F : 0;
        return move;
    }
    case 0x1A:
        if (who.claws) {
            return twice(hit(8, 0.33F, 1.0F), 0.6F);
        }
        if (who.bites) {
            return hit(2, 0.3F, 0.9F);
        }
        return coin() ? hit(0xF, 0.7F, 1.36F) : hit(0x10, 0.62F, 1.16F);
    case 0x1B:
    case 0x2F:
    case 0x35:
        if (combo_state == 0xB) {
            return combo(hit(0xD, 0.4F), 650, 350, 50);
        }
        if (combo_state == 0xC) {
            return hit(0xE, 0.36F);
        }
        if (roll(3) == 0) {
            return coin() ? hit(0xF, 0.66F, 1.0F) : hit(0x10, 0.63F, 1.0F);
        }
        return combo(hit(0xC, 0.4F), 600, 350, 50);
    case 0x1D:
    case 0x32: return hit(2, 0.96F, 1.8F);
    case 0x22:
    case 0x97:
        switch (combo_state) {
        case 1: return combo(hit(6, 0.42F, 0.6F), 500, 400);
        case 2: return hit(7, 0.52F, 1.3F);
        case 0xB: return combo(hit(0xD, 0.26F, 0.6F), 330, 300, 100);
        case 0xC: return hit(0xE, 0.11F, 0.6F);
        case 0x15: return hit(0xB, 0.26F, 0.56F);
        default: break;
        }
        switch (roll(6)) {
        case 0:
        case 1:
        case 2:
            if (!who.claws) {
                return hit(2, 0.75F, 2.0F);
            }
            return who.leaps ? twice(hit(9, 0.45F, 1.6F), 0.75F) : hit(8, 0.3F, 0.5F);
        case 3: return twice(combo(hit(5, 0.45F, 1.6F), 1300, 600), 0.75F);
        case 4: return combo(hit(10, 0.33F, 0.6F), 500, 300);
        default: return combo(hit(0xC, 0.43F, 0.8F), 600, 400, 100);
        }
    case 0x23:
        if (who.instance == 99) {
            return hit(0x11, 0.45F, 1.0F);
        }
        if (who.instance == 98) {
            return hit(0x12, 0.5F, 1.0F);
        }
        return coin() ? hit(0xF, 1.06F, 1.6F) : hit(0x10, 0.9F, 1.6F);
    case 0x24:
    case 0x92: return who.flies ? hit(0x13, 0.63F, 1.2F) : hit(2, 0.46F, 1.8F);
    case 0x25:
        if (combo_state == 0x15) {
            return twice(hit(0xB, 0.56F), 0.6F);
        }
        switch (roll(4)) {
        case 0:
        case 1: return twice(hit(0x11, 0.5F, 2.0F), 0.76F);
        case 2: return twice(combo(hit(10, 0.56F), 1150, 300), 0.96F);
        default:
            return heard(twice(only_swept(0x10, 2.3F, {1024, 768, 0.36F}, 3.8F), 1.66F), {0.76F, 1.56F, 2.2F});
        }
    case 0x26:
    case 0x39:
        if (combo_state == 0xB) {
            return hit(0xE, 0.23F);
        }
        if (combo_state == 0x15) {
            return hit(0xB, 0.7F, 1.8F);
        }
        if (who.stance == 5) {
            return coin() ? hit(0xF, 1.13F, 2.5F) : hit(0x11, 0.96F, 2.5F);
        }
        return coin() ? combo(hit(0xC, 0.63F), 650, 300, 100) : combo(hit(10, 0.53F, 1.2F), 650, 300);
    case 0x27:
    case 0x99:
        if (!who.claws) {
            return hit(2, 0.66F, 1.3F);
        }
        if (who.leaps) {
            return hit(9, 0.93F, 1.4F);
        }
        return coin() ? hit(0xF, 0.63F, 1.0F) : hit(8, 0.83F, 1.2F);
    case 0x28: return coin() ? hit(0xF, 0.36F, 0.75F) : hit(0x10, 0.43F, 1.0F);
    case 0x29:
        if (who.claws) {
            return twice(hit(who.leaps ? 9 : 8, 0.5F, 1.0F), 0.6F);
        }
        switch (roll(3)) {
        case 0: return hit(2, 0.43F, 1.6F);
        case 1: return hit(0xF, 0.43F, 1.6F);
        default: return hit(0x10, 0.5F, 1.5F);
        }
    case 0x2A:
    case 0x9F:
        switch (combo_state) {
        case 1: return combo(hit(6, 0.2F, 0.5F), 400, 300);
        case 2: return twice(hit(7, 0.83F, 1.73F), 1.5F);
        case 0xB: return combo(hit(0xD, 0.33F, 0.4F), 350, 200);
        case 0xC: return hit(0xE, 0.16F, 0.33F);
        default: break;
        }
        if (who.claws && who.leaps) {
            return twice(hit(9, 0.83F, 1.73F), 1.5F);
        }
        if (who.bites) {
            return hit(2, 0.6F, 1.0F);
        }
        return coin() ? combo(hit(0xC, 0.33F, 0.5F), 400, 300, 50) : combo(hit(5, 0.36F, 0.5F), 450, 350);
    case 0x2B:
        if (who.bites) {
            return coin() ? twice(hit(2, 0.23F, 1.5F), 0.4F) : twice(hit(0xF, 0.4F, 1.5F), 0.53F);
        }
        switch (roll(3)) {
        case 0: return twice(hit(8, 0.13F, 1.5F), 0.5F);
        case 1:
            return heard(
                swept(twice(only_swept(0x10, 0.5F, {0, 1023, 0.58F}, 3.0F), 1.08F), 1.08F, {0, 1023, 0.58F}),
                {0.4F, 0.98F});
        default:
            return heard(swept(twice(swept(hit(0x11, 0.33F, 4.0F), 0.43F, {0, 1023, 0.83F}), 1.26F), 1.26F,
                               {0, 1023, 0.83F}),
                         {0.23F, 1.16F});
        }
    case 0x2C: {
        if (who.weapon == 365) {
            return coin() ? hit(0x10, 0.76F, 1.6F) : hit(0xF, 0.5F, 1.5F);
        }
        if (who.leaps) {
            return twice(hit(9, 0.26F, 1.5F), 0.5F);
        }
        switch (combo_state) {
        case 1: return combo(hit(6, 0.63F, 1.7F), 1200, 300);
        case 2: return twice(hit(7, 0.56F, 1.7F), 0.66F);
        case 0xB: return twice(combo(hit(0xD, 0.26F, 1.7F), 1200, 300), 1.0F);
        case 0xC: return hit(0xE, 0.33F, 1.0F);
        default: break;
        }
        const auto opener = roll(9);
        return opener < 3   ? hit(2, 0.53F, 1.0F)
               : opener < 5 ? combo(hit(5, 0.5F, 1.65F), 1150, 300)
               : opener < 7 ? twice(hit(8, 0.26F, 1.5F), 0.5F)
                            : combo(hit(0xC, 0.56F, 1.35F), 850, 300);
    }
    case 0x2D:
    case 0x9A:
        switch (combo_state) {
        case 0x15: return hit(0xB, 0.53F);
        case 0xB: return combo(hit(0xD, 0.3F), 400, 400);
        case 0xC: return hit(0xE, 0.53F);
        default: return roll(3) == 0 ? combo(hit(10, 0.45F), 500, 400) : combo(hit(0xC, 0.36F), 500, 400);
        }
    case 0x2E:
    case 0x93:
    case 0x94:
        switch (combo_state) {
        case 0x3D: return combo(hit(0x16, 0.3F, 0.93F), 400, 300);
        case 0x3E: return twice(combo(hit(0x17, 0.23F, 1.13F), 600, 300), 0.36F);
        case 0x3F: return hit(0x18, 0.26F, 1.2F);
        case 0x47: return combo(hit(0x1C, 0.2F, 1.36F), 800, 300);
        case 0x48: return combo(hit(0x1D, 0.13F, 0.86F), 300, 300);
        case 0x49: return hit(0x1E, 0.13F, 1.3F);
        default:
            return coin() ? combo(hit(0x15, 0.26F, 1.0F), 450, 300) : combo(hit(0x1B, 0.3F, 1.06F), 500, 300);
        }
    case 0x30:
        switch (combo_state) {
        case 1: return combo(hit(6, 0.4F), 600, 300);
        case 2: return combo(hit(7, 0.93F), 1400, 300);
        case 3: return hit(0x3C, 1.06F, 2.2F);
        case 0xB: return combo(hit(0xD, 0.83F), 1400, 300);
        case 0xC: return combo(hit(0xE, 0.66F), 1100, 300);
        case 0xD: return hit(0x3D, 1.13F, 2.3F);
        case 0x3D: return combo(hit(0x16, 0.23F), 350, 300);
        case 0x3E: return combo(hit(0x17, 0.7F), 900, 300);
        case 0x3F: return hit(0x1A, 1.16F, 2.5F);
        case 0x47: return combo(hit(0x1C, 0.43F), 650, 300);
        case 0x48: return combo(hit(0x1D, 0.33F), 800, 300);
        case 0x49: return hit(0x20, 0.73F, 1.6F);
        default: break;
        }
        if (roll(7) == 0) {
            return hit(0x10, 0.43F, 2.3F);
        }
        if (who.stance == 0) {
            return coin() ? combo(hit(0x1B, 0.5F), 600, 300) : combo(hit(0x15, 0.33F), 600, 300);
        }
        return coin() ? combo(hit(0xC, 0.56F), 700, 300) : combo(hit(5, 0.6F), 1000, 400);
    case 0x33:
        switch (combo_state) {
        case 0xB: return combo(hit(0xD, 0.4F, 1.5F), 1000, 300);
        case 0xC: return hit(0xE, 0.4F, 1.45F);
        case 1: return combo(hit(6, 0.16F, 1.35F), 830, 300);
        case 2: return hit(7, 0.13F, 0.7F);
        default:
            return coin() ? combo(hit(0xC, 0.16F, 1.4F), 900, 300) : combo(hit(5, 0.4F, 1.45F), 950, 300);
        }
    case 0x34:
        switch (combo_state) {
        case 0xB: return combo(hit(0xD, 0.56F), 800, 300);
        case 0xC: return hit(0xE, 0.63F);
        default: return combo(hit(0xC, 0.5F), 600, 300);
        }
    case 0x3A: return hit(2, 0.66F, 1.3F);
    case 0x3B:
        switch (roll(3)) {
        case 0: return hit(2, 0.36F, 1.2F);
        case 1: return hit(0xF, 0.66F, 1.6F);
        default: return hit(0x10, 0.73F, 1.8F);
        }
    case 0x3C: return hit(2, 0.6F, 1.0F);
    case 0x3D: return hit(0x10, 1.73F, 2.8F);
    case 0x3F:
    case 0x95:
    case 0x96: return hit(2, 0.56F, 1.1F);
    case 0x43: return twice(hit(0xF, 0.2F, 1.7F), 1.06F);
    case 0x44: return hit(0, 0.4F);
    case 0x45:
    case 0x48:
    case 0x4A:
        switch (combo_state) {
        case 0x3D: return combo(hit(0x16, 0.2F), 600, 300);
        case 0x3E: return combo(hit(0x17, 0.6F), 800, 300);
        case 0x3F: return hit(0x18, 0.2F);
        case 0xB: return twice(combo(hit(0xD, 0.26F), 700, 300), 0.5F);
        case 0xC: return twice(hit(0xE, 0.53F), 0.76F);
        case 0x15: return hit(0xB, 0.23F, 1.5F);
        default: break;
        }
        if (!who.has_second_weapon) {
            return combo(hit(0x15, 0.6F), 800, 300);
        }
        return roll(3) == 0 ? combo(hit(10, 1.43F, 2.6F), 2000, 300) : combo(hit(0xC, 0.6F), 800, 300);
    case 0x46:
        if (combo_state == 0xB) {
            return combo(hit(0xD, 0.36F), 800, 300);
        }
        if (combo_state == 0xC) {
            return hit(0xE, 0.33F);
        }
        if (!who.flies && roll(who.kind == 797 ? 2 : 4) == 0) {
            return hit(who.distance <= 1720 ? 8 : 2, 0.5F, 1.7F);
        }
        return combo(hit(0xC, 0.53F), 550, 300);
    case 0x49:
        if (who.leaps) {
            return twice(hit(9, 0.56F, 1.8F), 1.1F);
        }
        switch (combo_state) {
        case 0x3D: return combo(hit(0x16, 0.33F, 1.25F), 750, 300);
        case 0x3E: return combo(hit(0x17, 0.33F, 1.0F), 550, 300);
        case 0x3F: return hit(0x18, 0.54F, 2.5F);
        case 0xB: return combo(hit(0xD, 0.46F, 1.25F), 750, 300);
        case 0xC: return twice(hit(0xE, 0.56F, 1.8F), 1.1F);
        default:
            return coin() ? combo(hit(0x15, 0.33F, 1.5F), 1000, 300) : combo(hit(0xC, 0.53F, 1.65F), 1150, 300);
        }
    case 0x4D:
        switch (combo_state) {
        case 0x1F: return showing(combo(hit(0x30, 0.13F, 0.35F), 300, 400), 112);
        case 0x20: return showing(combo(hit(0x31, 0.23F, 0.7F), 650, 400), 113);
        case 0x21: return showing(hit(0x32, 0.46F, 1.6F), 114);
        default: return showing(combo(hit(0x2F, 0.43F, 0.85F), 800, 400), 111);
        }
    case 0x4F: {
        if (combo_state == 1) {
            return twice(combo(hit(6, 0.56F, 1.0F), 700, 300), 0.58F);
        }
        if (combo_state == 2) {
            return hit(7, 0.56F, 1.5F);
        }
        const auto opener = roll(8);
        return opener < 4    ? twice(combo(hit(5, 0.43F, 1.2F), 850, 300), 0.48F)
               : opener < 6  ? twice(hit(0x10, 0.6F, 1.2F), 0.65F)
               : opener == 6 ? hit(0xF, 0.6F, 1.3F)
                             : hit(0x11, 1.43F, 3.0F);
    }
    case 0x53: {
        if (combo_state == 0xB) {
            return twice(hit(0xD, 1.33F, 2.2F), 1.35F);
        }
        if (combo_state == 0x15) {
            return twice(hit(0xB, 0.4F, 1.5F), 0.9F);
        }
        const auto opener = roll(4);
        return opener < 2    ? hit(0xF, 1.1F, 1.6F)
               : opener == 2 ? twice(combo(hit(0xC, 0.8F, 2.0F), 1500, 300), 1.2F)
                             : combo(hit(10, 0.76F, 1.4F), 950, 300);
    }
    case 0x55:
    case 0x9C:
    case 0x9D:
        switch (combo_state) {
        case 0x3D: return combo(hit(0x16, 1.0F, 1.6F), 1100, 300);
        case 0x3E: return combo(hit(0x17, 0.9F, 1.5F), 1000, 300);
        case 0x3F: return hit(0x18, 1.13F, 1.6F);
        case 0xB: return combo(hit(0xD, 0.5F, 1.3F), 800, 300);
        case 0xC: return hit(0xE, 0.46F, 1.6F);
        default:
            return coin() ? combo(hit(0xC, 0.76F, 1.6F), 1100, 300) : combo(hit(0x15, 1.13F, 1.8F), 1250, 300);
        }
    case 0x56: return hit(2, 0.6F, 1.4F);
    case 0x57:
    case 0x58:
    case 0x59:
    case 0x5A: return hit(2, 0.45F, 1.2F);
    default: break;
    }
    const auto stance = stance_of(who.body_type);
    return stance != 0 ? human_move(stance, who, roll) : hit(0, 0.35F);
}

} // namespace

bool Move::has_reduced_push(const Hit& hit) const {
    const auto is_second_hit = [](const Hit& other) { return other.second && !other.sweep; };
    return !hit.second && !hit.sweep && std::ranges::any_of(hits, is_second_hit);
}

std::optional<float> arc_position(const Hit::Sweep& sweep, float aside) {
    constexpr float turn = 1024.0F;
    const auto wrapped_angle = [](float angle) {
        const float left = std::fmod(angle, turn);
        return left < 0.0F ? left + turn : left;
    };
    const bool backwards = sweep.to < sweep.from;
    const float arc = wrapped_angle(backwards ? sweep.from - sweep.to : sweep.to - sweep.from);
    const float swept = wrapped_angle(backwards ? sweep.from - aside : aside - sweep.from);
    if (swept > arc) {
        return std::nullopt;
    }
    return arc > 0.0F ? swept / arc : 0.0F;
}

Move next_move(const Attacker& who, const Roll& roll) {
    auto move = move_of(who, roll);
    move.combo_state = move.window > 0 ? combo_state_after(move.style, who.body_type) : std::uint8_t{0};
    move.bonus = bonus_of(move.style, who.body_type, roll);
    return move;
}

bool is_shout_certain(std::size_t body_type, std::uint8_t style) {
    switch (body_type) {
    case 0x10:
    case 0x22:
    case 0x24:
    case 0x2C:
    case 0x33:
    case 0x3B:
    case 0x3C:
    case 0x3F:
    case 0x45:
    case 0x48:
    case 0x49:
    case 0x4A:
    case 0x55:
    case 0x92:
    case 0x95:
    case 0x96:
    case 0x97:
    case 0x9C:
    case 0x9D: return true;
    case 0x4F:
    case 0x53: return style != 0xF;
    default: return stance_of(body_type) != 0;
    }
}

std::optional<ClawLight> claw_light_of(const Attacker& who, const Move& move) {
    if (!who.claws) {
        return std::nullopt;
    }
    const auto is = [&move](std::initializer_list<std::uint8_t> styles) {
        return std::ranges::find(styles, move.style) != styles.end();
    };
    const float hits_after = move.hits.empty() ? 0.0F : move.hits.front().after;
    const auto claws_delay = [&](bool soon) { return hits_after + (soon ? 0.25F : 1.0F); };
    constexpr std::uint8_t fire = 58;
    constexpr std::uint8_t blood = 60;
    constexpr std::uint8_t ice = 74;
    constexpr std::uint8_t crystal = 85;
    // A lost try waits 400 ms, or 300, and half the delay of the creature's record. Its attack interval is that delay
    // and 500 ms, so these are 150 ms, or 50, and half that interval.
    switch (who.body_type) {
    case 10:
    case 12:
    case 13: return ClawLight{50, {true, false}, true, 0.0F, 1.0F, 0.7F};
    case 38:
    case 45:
    case 57:
    case 154:
        return ClawLight{who.body_type == 45    ? crystal
                         : who.body_type == 154 ? blood
                                                : fire,
                         {is({0xA, 0xC, 0xE}), is({0xA, 0xC, 0xD})},
                         is({0xA, 0xC}),
                         0.15F,
                         0.5F,
                         claws_delay(is({0xB, 0xE}))};
    case 69:
    case 72:
    case 74:
        return ClawLight{fire,
                         {is({0xA, 0xB, 0xC, 0xD, 0xE, 0x15, 0x16, 0x17, 0x18}), is({0xA, 0xB, 0xC, 0xD, 0xE})},
                         is({0xA, 0xC, 0x15}),
                         0.05F,
                         0.5F,
                         claws_delay(is({0xB, 0xE, 0x18}))};
    case 85:
    case 156:
    case 157:
        return ClawLight{who.body_type == 85 ? ice : crystal, {true, true}, is({0xC, 0x15}), 0.15F, 0.5F,
                         claws_delay(is({0xE, 0x18}))};
    default: return std::nullopt;
    }
}

namespace theft {

int chance(int thief_level, int victim_level) { return std::min(5 * (thief_level + 10) - victim_level, 90); }

int gold(int victim_level, const Roll& roll) {
    const int min_gold = std::max(10 * victim_level, 10);
    return min_gold + static_cast<int>(roll(static_cast<std::size_t>(min_gold / 2)));
}

std::uint16_t pile(int gold) {
    constexpr std::array<std::pair<int, std::uint16_t>, 10> piles{
        {{10, 81}, {25, 110}, {50, 227}, {75, 724}, {100, 725}, {150, 727}, {300, 726}, {400, 728}, {500, 729},
         {1000, 720}}};
    const auto found = std::ranges::find_if(piles, [gold](const auto& of) { return gold <= of.first; });
    return found != piles.end() ? found->second : std::uint16_t{731};
}

int flee_chance(int thief_level) { return std::max(75 - 2 * thief_level, 20); }

} // namespace theft

Leap leap_of(std::size_t body_type, bool steam_version) {
    constexpr std::size_t borloth = 73;
    return {body_type == borloth ? 7.0F : 4.0F, 3200.0F, steam_version ? 8192.0F : 32768.0F / 3.0F};
}

Move next_move(const PlayerAttacker& who, const Roll& roll) {
    constexpr int fists = 0;
    constexpr int two_handed = 2;
    constexpr int paired = 3;
    constexpr int kung_fu = 6;
    const auto is_one_of = [](std::uint8_t combo_state, std::initializer_list<std::uint8_t> combo_states) {
        return std::ranges::find(combo_states, combo_state) != combo_states.end();
    };
    // The game has stance 4 strike as stance 3 does, but for the back swing.
    const int stance = who.weapon_stance == 4 ? paired : who.weapon_stance;
    const auto opener = [&]() -> std::uint8_t {
        switch (who.footing) {
        case Footing::Left: return stance == kung_fu ? 0x37 : 0x1B;
        case Footing::Right: return stance == kung_fu ? 0x33 : 0x1B;
        case Footing::Back: return back_swing;
        case Footing::Jump: return stance == kung_fu ? jump_kick_style : back_swing;
        case Footing::Ahead: break;
        }
        return stance == kung_fu ? 0x2F : 0x15;
    }();
    auto move = human_move(stance, {.combo_state = who.combo_state}, roll, opener);
    if (move.style == back_swing && who.weapon_stance == paired) {
        move = heard(twice(hit(back_swing, 0.4F), 0.9F), {0.325F, 0.825F});
    }
    move.combo_state = move.window > 0 ? combo_state_after(move.style, 0) : std::uint8_t{0};
    move.bonus = bonus_of(move.style, 0, roll);
    if (stance == fists && is_one_of(move.combo_state, {0x3E, 0x48})) {
        move.combo_state = 0;
    }
    // The states from which the next move ends the combo.
    const bool ends_combo = (move.combo_state == 0x3F && stance != two_handed && stance != 5) ||
                            move.combo_state == 0x40 || (move.combo_state == 0x49 && stance != two_handed) ||
                            move.combo_state == 0x4A;
    if (!who.steam_version) {
        move.combo_state = ends_combo && !who.skilled ? std::uint8_t{0} : move.combo_state;
        return move;
    }
    const bool was_held = is_one_of(who.combo_state, {0x40, 0x4A, 0x22, 0x2C, 0x36});
    if (ends_combo || was_held || is_one_of(move.combo_state, {0x21, 0x22, 0x2B, 0x2C, 0x35, 0x36})) {
        move.combo_state = 0;
    }
    if (!who.skilled || was_held) {
        return move;
    }
    const auto held = [&](std::uint8_t combo_state, float seconds) {
        move.combo_state_if_held = combo_state;
        move.held_for = seconds;
    };
    if (move.style >= 0x15 && move.style <= 0x19) {
        held(0x40, stance == two_handed ? 0.7F : stance == 5 ? 1.0F : 0.4F);
    } else if (move.style >= 0x1B && move.style <= 0x1F) {
        held(0x4A, stance == paired || stance == 5 ? 0.8F : 0.4F);
    } else if (move.style >= 0x2F && move.style <= 0x32) {
        held(0x22, 0.8F);
    } else if (move.style >= 0x33 && move.style <= 0x36) {
        held(0x2C, 1.2F);
    } else if (move.style >= 0x37 && move.style <= 0x3A) {
        held(0x36, 1.2F);
    }
    return move;
}

namespace {

template <typename Who>
std::vector<Move> every_move_of(const Who& who) {
    struct Rolled {
        std::size_t result;
        std::size_t below;
    };
    std::vector<Move> moves;
    std::vector<Rolled> rolls;
    do {
        std::size_t next = 0;
        moves.push_back(next_move(who, [&](std::size_t below) {
            if (next == rolls.size()) {
                rolls.push_back({0, below});
            }
            return rolls[next++].result;
        }));
        while (!rolls.empty() && ++rolls.back().result >= rolls.back().below) {
            rolls.pop_back();
        }
    } while (!rolls.empty());
    return moves;
}

} // namespace

std::vector<Move> every_move(const Attacker& who) {
    return every_move_of(who);
}

Shot shot_of(std::size_t body_type, bool thrown) {
    const auto is_one_of = [body_type](std::initializer_list<std::size_t> body_types) {
        return std::ranges::find(body_types, body_type) != body_types.end();
    };
    if (!thrown) {
        Shot shot{.action = 61, .appears = 0.5F, .leaves = 0.933F};
        if (is_one_of({14, 54, 55, 56, 78, 80, 81, 82, 133, 134, 135})) {
            shot.appears = 0.3F;
            shot.leaves = 0.6F;
        } else if (is_one_of({38, 57})) {
            shot.appears = 0.3F;
            shot.leaves = 1.0F;
        }
        return shot;
    }
    Shot shot{.action = 60, .ready = true, .appears = 0.01F, .leaves = 0.6F, .reappear_delay = 1.0F,
              .is_drawn_silently = 0.1F};
    switch (body_type) {
    case 22: shot.leaves = 0.525F; break;
    case 38:
    case 57: shot.leaves = 0.63F; break;
    case 40:
        shot.ready = false;
        shot.appears = 0.5F;
        shot.leaves = 0.8F;
        shot.sounds_like_swing = true;
        shot.reappear_delay.reset();
        break;
    case 61:
        shot.leaves = 1.73F;
        shot.reappear_delay = 2.75F;
        shot.busy = 3.0F;
        shot.is_drawn_silently = 0.06F;
        break;
    case 77:
    case 78:
    case 80:
    case 81:
    case 82:
    case 100:
    case 109:
    case 114:
    case 133:
    case 134:
    case 135:
    case 136:
    case 140:
    case 141:
    case 142:
    case 143:
    case 144:
        shot.leaves = 0.43F;
        shot.is_drawn_silently = 0.05F;
        break;
    case 79:
        shot.ready = false;
        shot.appears = 0.43F;
        shot.leaves = 1.36F;
        shot.is_drawn_silently = 0.06F;
        shot.reappear_delay.reset();
        break;
    default: break;
    }
    return shot;
}

Shot player_shot(bool thrown) {
    return thrown ? Shot{.action = 60, .ready = true, .appears = 0.01F, .leaves = 0.43F, .reappear_delay = 1.0F,
                         .is_drawn_silently = 0.05F}
                  : Shot{.action = 61, .appears = 0.3F, .leaves = 0.6F};
}

std::set<std::size_t> attack_actions(Attacker who) {
    std::set<std::size_t> actions;
    std::set<std::uint8_t> combo_states{0};
    std::vector<std::uint8_t> open{0};
    while (!open.empty()) {
        who.combo_state = open.back();
        open.pop_back();
        for (const auto distance : {0.0F, 4096.0F}) {
            who.distance = distance;
            for (const auto& move : every_move(who)) {
                if (move.action) {
                    actions.insert(*move.action);
                }
                if (combo_states.insert(move.combo_state).second) {
                    open.push_back(move.combo_state);
                }
            }
        }
    }
    return actions;
}

std::set<std::size_t> attack_actions(PlayerAttacker who) {
    constexpr std::uint8_t fists = 0;
    constexpr std::uint8_t fists_of_kung_fu = 6;
    who.skilled = who.weapon_stance != fists && who.weapon_stance != fists_of_kung_fu;
    std::set<std::size_t> actions;
    std::set<std::uint8_t> combo_states{0};
    std::vector<std::uint8_t> open{0};
    while (!open.empty()) {
        who.combo_state = open.back();
        open.pop_back();
        for (const auto footing : {Footing::Ahead, Footing::Left, Footing::Right, Footing::Back, Footing::Jump}) {
            who.footing = footing;
            for (const auto& move : every_move_of(who)) {
                if (move.action) {
                    actions.insert(*move.action);
                }
                for (const auto combo_state : {move.combo_state, move.combo_state_if_held}) {
                    if (combo_states.insert(combo_state).second) {
                        open.push_back(combo_state);
                    }
                }
            }
        }
    }
    return actions;
}

} // namespace odl::rules
