#pragma once

#include "x86_assembly.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

struct TestReplacement {
    std::int32_t body_type = 0;
    std::int32_t model = 0;
    std::int32_t shown_as = 0;
};

struct TestShoulderPair {
    std::int32_t body_type = 0;
    std::int32_t model = 0;
    std::int32_t right = 0;
    std::int32_t left = 0;
};

// A model that looks different on a player character, and its row in the table of replacement models.
struct TestPlayerItemModel {
    std::int32_t model = 0;
    std::uint32_t row = 0;
};

inline constexpr std::size_t test_peoples = 16;

// The invented model number that a player of a race and sex shows for the helm, or for the right or left shoulder
// piece, of a table row.
inline std::uint32_t test_player_helm(std::uint32_t row, std::size_t people, std::size_t sex) {
    return static_cast<std::uint32_t>(100 + row * 40 + people * 2 + sex);
}
inline std::uint32_t test_player_shoulder(bool left, std::uint32_t row, std::size_t people, std::size_t sex) {
    return static_cast<std::uint32_t>((left ? 600 : 300) + row * 64 + people * 2 + sex);
}

struct TestHair {
    std::uint32_t body_type = 0;
    // The hair item for each helm kind. The first is for a bare head.
    std::array<std::uint32_t, 6> items{};
};

// A body type whose textures of armour are named with a letter of its own and lie in a folder of
// its own.
struct TestArmourBodyType {
    std::uint32_t body_type = 0;
    char letter = 'm';
    std::string_view folder;
};

struct TestVariantSlot {
    std::string_view texture;
    std::vector<std::string_view> substitutes;
};

inline constexpr std::array<std::string_view, 5> test_armour_parts = {"Torso", "Legs", "Hands", "Feet", "Waist"};
inline constexpr std::size_t test_armour_kinds = 18;
// The texture names that the routine for head textures replaces, and the folder of the substitutes.
inline constexpr std::string_view test_face_texture = "Face";
inline constexpr std::string_view test_scalp_texture = "Scalp";
inline constexpr std::string_view test_head_folder = "heads/";
inline constexpr std::size_t test_variant_slots = 8;
inline constexpr std::size_t test_variants_of_a_slot = 8;
inline constexpr std::uint32_t first_body_type_with_variants = 24;

// The texture of a kind of armour on a part of a body, before a body type's letter takes the place
// of its first. Kind 0 is a part that wears nothing.
inline std::string test_armour_substitute(std::size_t kind, std::size_t part) {
    return "?K" + std::to_string(kind / 10) + std::to_string(kind % 10) + std::string(test_armour_parts[part]);
}

struct TestAttachments {
    std::vector<std::string_view> sockets = {"HandRBase",  "HandLBase", "ArmGuard",     "ArmGuardHigh", "CrownTop",
                                             "PauldronR",  "PauldronL", "PauldronLowR", "PauldronLowL"};
    // Body types whose odd-numbered creatures the routine that makes the object does not mirror.
    std::vector<std::uint32_t> never_mirrored = {2, 5};
    // The shield socket, the other one that the listed body types use, and the body types without one.
    std::uint8_t shield = 2;
    std::uint8_t other_shield = 3;
    std::vector<std::uint32_t> with_the_other_shield = {1, 4};
    std::vector<std::uint32_t> without_shield = {6};
    // The left shoulder socket, and the low one that the listed body types use. The right shoulder socket is the one
    // before the left.
    std::uint8_t left_shoulder = 6;
    std::uint8_t low_left_shoulder = 8;
    std::vector<std::uint32_t> with_low_shoulders = {3, 4};
    // The last entry is never reached: the first has the same body type and model.
    std::vector<TestReplacement> replacements = {{1, 40, 41}, {3, 40, 43}, {3, 12, 13}, {1, 40, 99}};
    std::vector<TestShoulderPair> pairs = {{0, 20, 21, 22}, {3, 20, 23, 24}};
    // The helms and the pairs of shoulder pieces that depend on a player character's race and sex. The last helm is
    // never reached: the first has the same model.
    std::vector<TestPlayerItemModel> player_helms = {{50, 0}, {52, 1}, {50, 1}};
    std::vector<TestPlayerItemModel> player_shoulders = {{20, 1}, {60, 0}};
    // The hair of each body type that has hair, for a creature that has not picked its looks.
    std::vector<TestHair> hair = {{1, {30, 31, 0, 30, 0, 30}}, {4, {32, 0, 0, 33, 0, 0}}, {5, {4, 0, 9, 0, 0, 0}}};
    // The body type whose hair depends on the looks its creature picked: the skin, twice the hair style and three times
    // the hair colour are added to each item.
    std::uint32_t hair_by_the_looks = 5;
    // The body types that a player character can have, and their head textures by skin and by hair colour.
    std::vector<std::uint32_t> players = {1, 5};
    std::array<std::string_view, 3> faces = {"FaceFair", "FaceTan", "FaceGrey"};
    std::array<std::string_view, 4> scalps = {"ScalpBlack", "ScalpBlond", "ScalpBrown", "ScalpRed"};
    std::string_view bare_torso = "?K00Torso";
    // The armour letter and folder of most body types. `armour_body_types` lists the exceptions.
    char armour_letter = 'm';
    std::string_view armour_folder = "armour/man/";
    std::vector<TestArmourBodyType> armour_body_types = {{3, 'e', "armour/elf/"}, {5, 'w', "armour/woman/"},
                                                 {6, 'e', "armour/elf/"}};
    // The slots that have substitutes, for each body type from `first_body_type_with_variants` on.
    std::vector<std::map<std::size_t, TestVariantSlot>> variants = {
        {{0, {"wolfhead", {"wolfheadgrey"}}}},
        {{0, {"bearhead", {"bearheadscar", "bearheadold"}}}, {3, {"bearfeet", {"", "bearfeetmud"}}}},
    };
};

struct TestAttachmentCode {
    std::string_view message = "DAK: INVALID ATTACHITEM RECORD FOR OBJECT: %d";
    // How many items the dresser attaches besides two shoulder pieces and a shield.
    std::size_t other_attachments = 1;
    bool maker_marks_the_mirrored = true;
    // The attaching routine looks a model up in the table of shoulder pieces for the left
    // side too.
    bool looks_up_left_shoulders = true;
    // The attaching routine looks the model of a helm and of each shoulder piece up for a player character.
    bool players_have_models_of_their_own = true;
    bool looks_up_player_left_shoulders = true;
    bool dresser_picks_hair = true;
    bool dresser_names_armour = true;
    // The dresser calls a second routine that names the textures as the first does.
    bool armour_named_twice = false;
    bool dresser_reads_variants = true;
    std::string_view variant_folder = "grn_texture/monster/";
    // The two routines that dress a player character call the one that names the textures of its head, and a second
    // that names them as the first does.
    bool names_player_heads = true;
    bool heads_named_twice = false;
};

inline constexpr std::uint32_t attachment_replacements_at = 0x80;
inline constexpr std::uint32_t attachment_pairs_at = 0x140;
// The skin and hair colour that the player's head was last textured with, then the face substitutes by skin and the
// scalp substitutes by hair colour.
inline constexpr std::uint32_t head_named_last_at = 0x180;
inline constexpr std::uint32_t head_faces_at = 0x188;
inline constexpr std::uint32_t head_scalps_at = 0x194;
inline constexpr std::uint32_t attachment_message_at = 0x1C0;
inline constexpr std::uint32_t attachment_names_at = 0x200;
inline constexpr std::uint32_t head_path_format_at = 0x270;
inline constexpr std::uint32_t head_folder_at = 0x280;
inline constexpr std::uint32_t head_face_at = 0x290;
inline constexpr std::uint32_t head_scalp_at = 0x2A0;
inline constexpr std::uint32_t head_path_at = 0x2B0;
// A table of the items of each body type that has hair, by the kind of helm.
inline constexpr std::uint32_t attachment_hair_at = 0x300;
inline constexpr std::uint32_t attachment_hair_size = 4 * 6;
inline constexpr std::uint32_t variant_folder_at = 0x360;
// The names of the textures of the parts, the folders and the letters of the sets of armour,
// and the names of the substitutes by kind and part, from kind 0 on.
inline constexpr std::uint32_t armour_textures_at = 0x380;
inline constexpr std::uint32_t armour_folders_at = 0x3A0;
inline constexpr std::uint32_t armour_letters_at = 0x3B4;
inline constexpr std::uint32_t armour_substitutes_at = 0x3BC;
inline constexpr std::uint32_t variant_body_types_room = 4;
inline constexpr std::uint32_t variants_at = 0x540;
inline constexpr std::uint32_t variants_of_a_body_type_size = 4 * (1 + 8) * 8;
inline constexpr std::uint32_t attachment_texts_at = 0x9C0;
// The size of a creature's record and the offset of its 16-bit body type field.
inline constexpr std::uint32_t creature_size = 8;
inline constexpr std::uint32_t creature_body_type_at = 2;
// The offset of the flag the maker sets in the object of a creature that is drawn mirrored.
inline constexpr std::uint32_t mirrored_mark_at = 0x64;

// What `build_attachment_code` reads: the table of the bones that items are attached to, the
// two tables of the models shown in place of an item's, the message of the routine that
// attaches, the names of the bones, the hair of the body types, and the names of the textures that
// a body shows by what its creature wears and by the looks of a player character.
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
    std::vector<std::pair<std::string, std::string>> names;
    const auto name = [&](std::string_view characters) {
        const auto label = "name" + std::to_string(names.size());
        names.emplace_back(label, characters);
        data.absolute(label);
    };
    for (std::size_t i = 0; i < attachments.sockets.size(); ++i) {
        data.absolute("socket" + std::to_string(i));
    }
    data.u32(0);
    pad_to(attachment_replacements_at);
    for (const auto& replacement : attachments.replacements) {
        data.u32(static_cast<std::uint32_t>(replacement.body_type)).u32(static_cast<std::uint32_t>(replacement.model));
        data.u32(static_cast<std::uint32_t>(replacement.shown_as));
    }
    pad_to(attachment_pairs_at);
    for (const auto& pair : attachments.pairs) {
        data.u32(static_cast<std::uint32_t>(pair.body_type)).u32(static_cast<std::uint32_t>(pair.model));
        data.u32(static_cast<std::uint32_t>(pair.right)).u32(static_cast<std::uint32_t>(pair.left));
    }
    pad_to(head_faces_at);
    for (const auto face : attachments.faces) {
        name(face);
    }
    for (const auto scalp : attachments.scalps) {
        name(scalp);
    }
    pad_to(attachment_message_at);
    text(shape.message);
    pad_to(attachment_names_at);
    for (std::size_t i = 0; i < attachments.sockets.size(); ++i) {
        data.label("socket" + std::to_string(i));
        text(attachments.sockets[i]);
    }
    pad_to(head_path_format_at);
    text("%s%s.bmp");
    pad_to(head_folder_at);
    text(test_head_folder);
    pad_to(head_face_at);
    text(test_face_texture);
    pad_to(head_scalp_at);
    text(test_scalp_texture);
    pad_to(attachment_hair_at);
    for (const auto& hair : attachments.hair) {
        for (const auto item : hair.items) {
            data.u32(item);
        }
    }
    pad_to(variant_folder_at);
    text(shape.variant_folder);
    pad_to(armour_textures_at);
    for (const auto part : test_armour_parts) {
        name("?" + std::string(part));
    }
    pad_to(armour_folders_at);
    name(attachments.armour_folder);
    for (const auto& body_type : attachments.armour_body_types) {
        name(body_type.folder);
    }
    pad_to(armour_letters_at);
    data.u8(static_cast<std::uint8_t>(attachments.armour_letter));
    for (const auto& body_type : attachments.armour_body_types) {
        data.u8(static_cast<std::uint8_t>(body_type.letter));
    }
    pad_to(armour_substitutes_at);
    for (std::size_t kind = 0; kind <= test_armour_kinds; ++kind) {
        for (std::size_t part = 0; part < test_armour_parts.size(); ++part) {
            name(kind == 0 && part == 0 ? std::string(attachments.bare_torso) : test_armour_substitute(kind, part));
        }
    }
    pad_to(variants_at);
    for (const auto& body_type : attachments.variants) {
        for (std::size_t slot = 0; slot < test_variant_slots; ++slot) {
            const auto found = body_type.find(slot);
            name(found != body_type.end() ? found->second.texture : std::string_view());
            for (std::size_t variant = 0; variant < test_variants_of_a_slot; ++variant) {
                name(found != body_type.end() && variant < found->second.substitutes.size()
                         ? found->second.substitutes[variant]
                         : std::string_view());
            }
        }
    }
    pad_to(attachment_texts_at);
    for (const auto& [label, characters] : names) {
        data.label(label);
        text(characters);
    }
    return data.build();
}

// A routine that makes the object of a creature, one that dresses a creature and one that
// attaches an item to it, each shaped like the game's, with the routines they call: those that
// pick the sockets of a body type's shoulders and of its shield, those that look up the model shown
// in place of an item's, the one that picks a body type's hair and the one that names the texture
// of a kind of armour. Two more routines dress a player character, and call the one that names the textures of its
// head. `data` is the address of `build_attachment_data`'s bytes, `set_up` that of the routine that sets up the model
// of a body type, and `creatures` that of the creature records.
inline std::vector<std::byte> build_attachment_code(std::uint32_t address, std::uint32_t data, std::uint32_t set_up,
                                                    std::uint32_t creatures, const TestAttachments& attachments,
                                                    const TestAttachmentCode& shape = {}) {
    Assembler code(address);
    // CMP register, body type / JE place, for each of the body types
    const auto branch_for = [&code](std::string_view compare, const std::vector<std::uint32_t>& body_types,
                                    const std::string& place) {
        for (const auto body_type : body_types) {
            code.hex(compare).u32(body_type).hex("0F 84").relative(place);
        }
    };
    // PUSH 0 / PUSH 0 / MOV EDX, EDI / MOV ECX, ESI / CALL set_up
    const auto set_the_body_up = [&code, set_up] {
        code.hex("6A 00  6A 00  8B D7  8B CE  E8");
        code.u32(set_up - (code.here() + 4));
    };
    // MOV EDX, item / MOV ECX, ESI / CALL attach
    const auto attach = [&code](std::uint32_t item) { code.hex("BA").u32(item).hex("8B CE").call("attach"); };
    // A loop over the records of a table. It returns a field of the record that matches the body type in ECX and the
    // model in EDX, or the model when none matches.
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

    code.call("make").call("dress").call("dress_player").call("dress_figure").hex("C3");

    // ESI = creature, EDI = body type. A player character is never marked.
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
    if (shape.dresser_names_armour) {
        // PUSH 0, five times / XOR EDX, EDX / MOV ECX, ESI
        code.hex("6A 00  6A 00  6A 00  6A 00  6A 00  33 D2  8B CE").call("name_armour");
    }
    if (shape.armour_named_twice) {
        code.hex("6A 00  6A 00  6A 00  6A 00  6A 00  33 D2  8B CE").call("name_armour_again");
    }
    if (shape.dresser_picks_hair) {
        code.hex("33 D2  8B CE").call("wear_hair");
    }
    // MOV EDX, folder / XOR EAX, EAX / MOV EAX, [EAX * 4 + variants] / CMP EAX, the table's end
    code.hex("BA").u32(data + variant_folder_at);
    if (shape.dresser_reads_variants) {
        code.hex("33 C0  8B 04 85").u32(data + variants_at);
        // Two more addresses to compare with: one inside the first body type's names, and the end
        // of the room that the variants have, past the table's end.
        code.hex("3D").u32(data + variants_at + 4);
        code.hex("3D").u32(data + variants_at +
                           variants_of_a_body_type_size * static_cast<std::uint32_t>(attachments.variants.size()));
        code.hex("3D").u32(data + variants_at + variants_of_a_body_type_size * variant_body_types_room);
    }
    code.hex("5E  C3");

    // ECX = body type, EDX = the kind of helm, and on the stack what a creature of the player picked:
    // its skin, the way it wears its hair and the colour of its hair
    code.label("wear_hair").hex("6A 00  6A 00  6A 00").call("pick_hair").hex("C3");
    code.label("pick_hair");
    for (std::size_t i = 0; i < attachments.hair.size(); ++i) {
        code.hex("81 F9").u32(attachments.hair[i].body_type).hex("0F 84").relative("hair" + std::to_string(i));
    }
    code.hex("33 C0  C2 0C 00");
    for (std::size_t i = 0; i < attachments.hair.size(); ++i) {
        // MOV EAX, [EDX * 4 + table]
        code.label("hair" + std::to_string(i)).hex("8B 04 95");
        code.u32(data + attachment_hair_at + attachment_hair_size * static_cast<std::uint32_t>(i));
        if (attachments.hair[i].body_type == attachments.hair_by_the_looks) {
            // TEST EAX, EAX / JZ / ADD EAX, [ESP + 4] / ADD EAX, [ESP + 8], twice /
            // ADD EAX, [ESP + 0xC], three times
            code.hex("85 C0  74 18  03 44 24 04  03 44 24 08  03 44 24 08  03 44 24 0C  03 44 24 0C  03 44 24 0C");
        }
        code.hex("C2 0C 00");
    }

    // ECX = player. Each names the textures of the armour and of the head, and picks the hair.
    for (const auto* dresser : {"dress_player", "dress_figure"}) {
        code.label(dresser).hex("56  8B F1");
        code.hex("6A 00  6A 00  6A 00  6A 00  6A 00  33 D2  8B CE").call("name_armour");
        if (shape.names_player_heads) {
            code.hex("6A 00  6A 00  6A 00  33 D2  8B CE").call("name_head");
        }
        if (shape.heads_named_twice) {
            code.hex("6A 00  6A 00  6A 00  33 D2  8B CE").call("name_head_again");
        }
        code.hex("6A 00  6A 00  6A 00  33 D2  8B CE").call("pick_hair");
        code.hex("5E  C3");
    }

    // ECX = player, EDX = its object, and on the stack the body type, the skin and the colour of the hair. It replaces
    // the face when the skin differs from the last call, and the scalp when the hair colour does.
    const auto name_head = [&](const std::string& label) {
        // MOV EAX, [ESP + 4]
        code.label(label).hex("8B 44 24 04");
        for (const auto body_type : attachments.players) {
            code.hex("3D").u32(body_type).hex("0F 84").relative(label + "_of_a_player");
        }
        code.hex("C2 0C 00");
        code.label(label + "_of_a_player").hex("56");
        // MOV ESI, [ESP + pick] / CMP ESI, [last] / JE / MOV [last], ESI /
        // PUSH [ESI * 4 + substitutes] / PUSH folder / PUSH format / PUSH path / CALL format /
        // ADD ESP, 16 / CALL load / PUSH texture / CALL replace / CALL free
        const auto replace = [&](std::uint8_t pick, std::uint32_t last, std::uint32_t substitutes,
                                 std::uint32_t texture, const std::string& after) {
            code.hex("8B 74 24").u8(pick).hex("3B 35").u32(data + last).hex("0F 84").relative(after);
            code.hex("89 35").u32(data + last).hex("FF 34 B5").u32(data + substitutes);
            code.hex("68").u32(data + head_folder_at).hex("68").u32(data + head_path_format_at);
            code.hex("68").u32(data + head_path_at).call("format_path").hex("83 C4 10").call("load_image");
            code.hex("68").u32(data + texture).call("replace_texture").call("free_image");
            code.label(after);
        };
        replace(0x0C, head_named_last_at, head_faces_at, head_face_at, label + "_scalp");
        replace(0x10, head_named_last_at + 4, head_scalps_at, head_scalp_at, label + "_named");
        code.hex("5E  C2 0C 00");
    };
    name_head("name_head");
    if (shape.heads_named_twice) {
        name_head("name_head_again");
    }
    code.label("format_path").hex("C3");
    code.label("load_image").hex("C3");
    code.label("replace_texture").hex("C2 04 00");
    code.label("free_image").hex("C3");

    // ECX = body type, EDX = skin, and on the stack the kind of armour, the part of the body and the output buffers for
    // the names of the texture, of the folder and of the substitute. EAX = the armour set of the body type.
    // Whatever the body type, skin 1 selects the last set and skin 2 the one before it.
    const auto name_armour = [&](const std::string& label) {
        code.label(label).hex("53 56 57  33 C0");
        for (std::size_t i = 0; i < attachments.armour_body_types.size(); ++i) {
            code.hex("81 F9").u32(attachments.armour_body_types[i].body_type);
            code.hex("75 05  B8").u32(static_cast<std::uint32_t>(i + 1));
        }
        // TEST EDX, EDX / JZ / MOV EAX, past the last set / SUB EAX, EDX
        code.hex("85 D2  74 07  B8").u32(static_cast<std::uint32_t>(attachments.armour_body_types.size() + 1));
        code.hex("2B C2");
        // MOV BL, [EAX + letters] / MOV [EDI], BL
        const auto write_the_letter = [&] { code.hex("8A 98").u32(data + armour_letters_at).hex("88 1F"); };
        // MOV EDX, [ESP + 0x14] / MOV ESI, [EDX * 4 + textures] / MOV EDI, [ESP + 0x18]
        code.hex("8B 54 24 14  8B 34 95").u32(data + armour_textures_at).hex("8B 7C 24 18").call("copy_name");
        code.hex("8B 7C 24 18");
        write_the_letter();
        // MOV ESI, [EAX * 4 + folders] / MOV EDI, [ESP + 0x1C]
        code.hex("8B 34 85").u32(data + armour_folders_at).hex("8B 7C 24 1C").call("copy_name");
        // MOV ECX, [ESP + 0x10] / LEA ECX, [ECX + ECX * 4] / ADD ECX, EDX
        code.hex("8B 4C 24 10  8D 0C 89  03 CA");
        // MOV ESI, [ECX * 4 + substitutes] / MOV EDI, [ESP + 0x20]
        code.hex("8B 34 8D").u32(data + armour_substitutes_at).hex("8B 7C 24 20").call("copy_name");
        code.hex("8B 7C 24 20");
        write_the_letter();
        code.hex("5F 5E 5B  C2 14 00");
    };
    name_armour("name_armour");
    if (shape.armour_named_twice) {
        name_armour("name_armour_again");
    }
    // MOV BL, [ESI] / MOV [EDI], BL / INC ESI / INC EDI / TEST BL, BL / JNZ
    code.label("copy_name").hex("8A 1E  88 1F  46  47  84 DB  75 F6  C3");

    // ECX = body type, EDX = 0 for the left shoulder and 1 for the right
    code.label("shoulder");
    branch_for("81 F9", attachments.with_low_shoulders, "low_shoulder");
    code.hex("B8").u32(attachments.left_shoulder).hex("2B C2  C3");
    code.label("low_shoulder").hex("B8").u32(attachments.low_left_shoulder).hex("2B C2  C3");

    // ECX = creature. IMUL ECX, ECX, size / MOVSX EAX, word ptr [ECX + creatures + body type]
    code.label("shield").hex("6B C9").u8(static_cast<std::uint8_t>(creature_size));
    code.hex("0F BF 81").u32(creatures + creature_body_type_at);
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
    if (shape.players_have_models_of_their_own) {
        // PUSH 0 / XOR EDX, EDX / MOV ECX, EAX / CALL
        for (const auto* routine : {"player_helm", "player_right_shoulder", "player_left_shoulder"}) {
            if (shape.looks_up_player_left_shoulders || std::string_view(routine) != "player_left_shoulder") {
                code.hex("6A 00  33 D2  8B C8").call(routine);
            }
        }
    }
    code.hex("5E  C2 04 00");

    // A loop over the models of a table. It returns a field of the row for the model in ECX, the race in EDX and the
    // sex on the stack, or the model when none matches.
    const auto player_model_lookup = [&code](const std::string& name, const std::string& models, std::size_t count,
                                             std::string_view load_the_field, const std::string& rows,
                                             std::uint32_t given_at) {
        code.label(name).hex("33 C0");
        code.label(name + "_next").hex("81 F8").u32(static_cast<std::uint32_t>(count * 8));
        code.hex("0F 8D").relative(name + "_missed");
        code.hex("39 88").absolute(models).hex("0F 85").relative(name + "_skip");
        // MOV EAX, [EAX + models + 4] / SHL EAX, 4 / ADD EAX, EDX / ADD EAX, EAX / ADD EAX, [ESP + 4]
        code.hex("8B 80").absolute(models, 4).hex("C1 E0 04  03 C2  03 C0  03 44 24 04");
        code.hex(load_the_field).absolute(rows, given_at).hex("C2 04 00");
        code.label(name + "_skip").hex("83 C0 08").jump(name + "_next");
        code.label(name + "_missed").hex("8B C1  C2 04 00");
    };
    // MOV EAX, [EAX * 4 + rows], and MOV EAX, [EAX * 8 + rows]
    player_model_lookup("player_helm", "player_helm_models", attachments.player_helms.size(), "8B 04 85",
                        "player_helm_rows", 0);
    player_model_lookup("player_right_shoulder", "player_shoulder_models", attachments.player_shoulders.size(),
                        "8B 04 C5", "player_shoulder_rows", 0);
    player_model_lookup("player_left_shoulder", "player_shoulder_models", attachments.player_shoulders.size(),
                        "8B 04 C5", "player_shoulder_rows", 4);

    lookup("shown_as", data + attachment_replacements_at, 12, attachments.replacements.size(), 8);
    lookup("right_shoulder", data + attachment_pairs_at, 16, attachments.pairs.size(), 8);
    lookup("left_shoulder", data + attachment_pairs_at, 16, attachments.pairs.size(), 12);
    code.label("complain").hex("C3");

    const auto rows_of = [](const std::vector<TestPlayerItemModel>& models) {
        std::uint32_t rows = 0;
        for (const auto& model : models) {
            rows = std::max(rows, model.row + 1);
        }
        return rows;
    };
    const auto models_of = [&code](const std::string& name, const std::vector<TestPlayerItemModel>& models) {
        code.label(name);
        for (const auto& model : models) {
            code.u32(static_cast<std::uint32_t>(model.model)).u32(model.row);
        }
    };
    models_of("player_helm_models", attachments.player_helms);
    code.label("player_helm_rows");
    for (std::uint32_t row = 0; row < rows_of(attachments.player_helms); ++row) {
        for (std::size_t i = 0; i < test_peoples * 2; ++i) {
            code.u32(test_player_helm(row, i / 2, i % 2));
        }
    }
    models_of("player_shoulder_models", attachments.player_shoulders);
    code.label("player_shoulder_rows");
    for (std::uint32_t row = 0; row < rows_of(attachments.player_shoulders); ++row) {
        for (std::size_t i = 0; i < test_peoples * 2; ++i) {
            code.u32(test_player_shoulder(false, row, i / 2, i % 2));
            code.u32(test_player_shoulder(true, row, i / 2, i % 2));
        }
    }
    return code.build();
}
