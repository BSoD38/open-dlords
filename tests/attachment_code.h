#pragma once

#include "x86_assembly.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

struct TestReplacement {
    std::int32_t body = 0;
    std::int32_t model = 0;
    std::int32_t shown_as = 0;
};

struct TestShoulderPair {
    std::int32_t body = 0;
    std::int32_t model = 0;
    std::int32_t right = 0;
    std::int32_t left = 0;
};

struct TestAttachments {
    std::vector<std::string_view> sockets = {"HandRBase",  "HandLBase", "ArmGuard",     "ArmGuardHigh", "CrownTop",
                                             "PauldronR",  "PauldronL", "PauldronLowR", "PauldronLowL"};
    // The bodies whose odd creatures the maker leaves as they are.
    std::vector<std::uint32_t> never_mirrored = {2, 5};
    // The socket of a shield, that of the bodies listed, and the bodies that have none.
    std::uint8_t shield = 2;
    std::uint8_t other_shield = 3;
    std::vector<std::uint32_t> with_the_other_shield = {1, 4};
    std::vector<std::uint32_t> without_shield = {6};
    // The socket of a left shoulder and that of the bodies listed. A right shoulder's is the
    // one before.
    std::uint8_t left_shoulder = 6;
    std::uint8_t low_left_shoulder = 8;
    std::vector<std::uint32_t> with_low_shoulders = {3, 4};
    // The last is behind the first, which is of the same body and model.
    std::vector<TestReplacement> replacements = {{1, 40, 41}, {3, 40, 43}, {3, 12, 13}, {1, 40, 99}};
    std::vector<TestShoulderPair> pairs = {{0, 20, 21, 22}, {3, 20, 23, 24}};
};

struct TestAttachmentCode {
    std::string_view message = "DAK: INVALID ATTACHITEM RECORD FOR OBJECT: %d";
    // How many things the dresser attaches besides two shoulder pieces and a shield.
    std::size_t other_attachments = 1;
    bool maker_marks_the_mirrored = true;
    // The attaching routine looks a model up in the table of shoulder pieces for the left
    // side too.
    bool looks_up_left_shoulders = true;
};

inline constexpr std::uint32_t attachment_replacements_at = 0x80;
inline constexpr std::uint32_t attachment_pairs_at = 0x140;
inline constexpr std::uint32_t attachment_message_at = 0x1C0;
inline constexpr std::uint32_t attachment_names_at = 0x200;
// A creature's record and where it keeps its body, in 16 bits.
inline constexpr std::uint32_t creature_size = 8;
inline constexpr std::uint32_t creature_body_at = 2;
// Where the maker marks the object of a creature that is drawn mirrored.
inline constexpr std::uint32_t mirrored_mark_at = 0x64;

// What `build_attachment_code` reads: the table of the bones that things are attached to, the
// two tables of the models shown in place of an item's, the message of the routine that
// attaches, and the names of the bones.
inline std::vector<std::byte> build_attachment_data(std::uint32_t address, const TestAttachments& attachments,
                                                    const TestAttachmentCode& shape = {}) {
    Assembler data(address);
    const auto pad_to = [&](std::uint32_t offset) {
        while (data.here() < address + offset) {
            data.u8(0);
        }
    };
    const auto text = [&data](std::string_view characters) {
        for (const char c : characters) {
            data.u8(static_cast<std::uint8_t>(c));
        }
        data.u8(0);
    };
    for (std::size_t i = 0; i < attachments.sockets.size(); ++i) {
        data.absolute("socket" + std::to_string(i));
    }
    data.u32(0);
    pad_to(attachment_replacements_at);
    for (const auto& replacement : attachments.replacements) {
        data.u32(static_cast<std::uint32_t>(replacement.body)).u32(static_cast<std::uint32_t>(replacement.model));
        data.u32(static_cast<std::uint32_t>(replacement.shown_as));
    }
    pad_to(attachment_pairs_at);
    for (const auto& pair : attachments.pairs) {
        data.u32(static_cast<std::uint32_t>(pair.body)).u32(static_cast<std::uint32_t>(pair.model));
        data.u32(static_cast<std::uint32_t>(pair.right)).u32(static_cast<std::uint32_t>(pair.left));
    }
    pad_to(attachment_message_at);
    text(shape.message);
    pad_to(attachment_names_at);
    for (std::size_t i = 0; i < attachments.sockets.size(); ++i) {
        data.label("socket" + std::to_string(i));
        text(attachments.sockets[i]);
    }
    return data.build();
}

// A routine that makes the object of a creature, one that dresses a creature and one that
// attaches an item to it, each shaped like the game's, with the routines they call: those that
// pick the sockets of a body's shoulders and of its shield, and those that look up the model
// shown in place of an item's. `data` is where `build_attachment_data` lies, `set_up` the
// routine that sets up the model of a body, and `creatures` the memory of the creatures.
inline std::vector<std::byte> build_attachment_code(std::uint32_t address, std::uint32_t data, std::uint32_t set_up,
                                                    std::uint32_t creatures, const TestAttachments& attachments,
                                                    const TestAttachmentCode& shape = {}) {
    Assembler code(address);
    // CMP register, body / JE place, for each of the bodies
    const auto branch_for = [&code](std::string_view compare, const std::vector<std::uint32_t>& bodies,
                                    const std::string& place) {
        for (const auto body : bodies) {
            code.hex(compare).u32(body).hex("0F 84").relative(place);
        }
    };
    // PUSH 0 / PUSH 0 / MOV EDX, EDI / MOV ECX, ESI / CALL set_up
    const auto set_the_body_up = [&code, set_up] {
        code.hex("6A 00  6A 00  8B D7  8B CE  E8");
        code.u32(set_up - (code.here() + 4));
    };
    // MOV EDX, item / MOV ECX, ESI / CALL attach
    const auto attach = [&code](std::uint32_t item) { code.hex("BA").u32(item).hex("8B CE").call("attach"); };
    // A loop over the records of a table, which gives a field of the record of the body in ECX
    // and the model in EDX, and the model where there is none.
    const auto lookup = [&code](const std::string& name, std::uint32_t table, std::uint8_t record_size,
                                std::size_t records, std::uint32_t given_at) {
        code.label(name).hex("33 C0");
        code.label(name + "_next").hex("81 F8").u32(static_cast<std::uint32_t>(records * record_size));
        code.hex("0F 8D").relative(name + "_missed");
        code.hex("39 88").u32(table).hex("0F 85").relative(name + "_skip");
        code.hex("39 90").u32(table + 4).hex("0F 85").relative(name + "_skip");
        code.hex("8B 80").u32(table + given_at).hex("C3");
        code.label(name + "_skip").hex("83 C0").u8(record_size).jump(name + "_next");
        code.label(name + "_missed").hex("8B C2  C3");
    };

    code.call("make").call("dress").hex("C3");

    // ESI = creature, EDI = body. A member of the party is never marked.
    code.label("make").hex("56 57  8B F1  8B FA  83 FE 08  0F 8D").relative("monster");
    set_the_body_up();
    code.jump("made");
    code.label("monster");
    set_the_body_up();
    branch_for("81 FF", attachments.never_mirrored, "made");
    code.hex("F7 C6 01 00 00 00  0F 84").relative("made");
    if (shape.maker_marks_the_mirrored) {
        code.hex("C6 80").u32(mirrored_mark_at).hex("01");
    }
    code.label("made").hex("5F 5E  C3");

    // ESI = creature
    code.label("dress").hex("56  8B F1");
    for (std::size_t i = 0; i < shape.other_attachments; ++i) {
        code.hex("6A 04");
        attach(1);
    }
    code.hex("33 D2  8B CE").call("shoulder").hex("50");
    attach(2);
    code.hex("BA 01 00 00 00  8B CE").call("shoulder").hex("50");
    attach(3);
    code.hex("8B CE").call("shield").hex("50");
    attach(4);
    code.hex("5E  C3");

    // ECX = body, EDX = 0 for the left shoulder and 1 for the right
    code.label("shoulder");
    branch_for("81 F9", attachments.with_low_shoulders, "low_shoulder");
    code.hex("B8").u32(attachments.left_shoulder).hex("2B C2  C3");
    code.label("low_shoulder").hex("B8").u32(attachments.low_left_shoulder).hex("2B C2  C3");

    // ECX = creature. IMUL ECX, ECX, size / MOVSX EAX, word ptr [ECX + creatures + body]
    code.label("shield").hex("6B C9").u8(static_cast<std::uint8_t>(creature_size));
    code.hex("0F BF 81").u32(creatures + creature_body_at);
    branch_for("81 F8", attachments.with_the_other_shield, "other_shield");
    branch_for("81 F8", attachments.without_shield, "no_shield");
    code.hex("B8").u32(attachments.shield).hex("C3");
    code.label("other_shield").hex("B8").u32(attachments.other_shield).hex("C3");
    code.label("no_shield").hex("83 C8 FF  C3");

    // ECX = creature, EDX = item, and the socket on the stack
    code.label("attach").hex("85 D2  0F 85").relative("has_item");
    code.hex("B9").u32(data + attachment_message_at).call("complain").hex("C2 04 00");
    code.label("has_item").hex("56  8B F1").call("shown_as");
    code.hex("8B D0  8B CE").call("right_shoulder");
    if (shape.looks_up_left_shoulders) {
        code.hex("8B D0  8B CE").call("left_shoulder");
    }
    code.hex("5E  C2 04 00");

    lookup("shown_as", data + attachment_replacements_at, 12, attachments.replacements.size(), 8);
    lookup("right_shoulder", data + attachment_pairs_at, 16, attachments.pairs.size(), 8);
    lookup("left_shoulder", data + attachment_pairs_at, 16, attachments.pairs.size(), 12);
    code.label("complain").hex("C3");
    return code.build();
}
