#include <doctest/doctest.h>

#include "engine/rules/names_ahead.h"

#include <cstddef>
#include <cstdint>
#include <optional>

using namespace odl;

TEST_CASE("a passage has the string of its row, another one or none by the flags of its segment, and any other prop that "
          "of its kind") {
    data::SceneRules rules;
    rules.passages = {{0, {7}, 3507},       {0, {421}, 3508},     {0, {121}, 3509},      {0, {201}, 3510},
                      {6, {100007}, 3511},  {43, {100004}, 3512}, {49, {100001}, 3513}};
    rules.other_strings_of_passages = {3501, 3502, 3503, 3504, 3505, 3506};
    using String = std::optional<std::uint16_t>;
    const auto string_of = [&](std::size_t segment, std::uint32_t prop, std::int32_t set_flag) {
        return rules::string_of_a_prop(rules, segment, {prop},
                                       [&](std::int32_t flag) { return flag == set_flag ? 1 : 0; });
    };
    constexpr std::int32_t none = -1;
    CHECK(string_of(0, 8, none) == String(0));
    CHECK(string_of(0, 7, none) == String(3507));
    CHECK(string_of(1, 7, none) == String(0));
    CHECK(string_of(0, 421, none) == String());
    CHECK(string_of(0, 421, 33) == String(3508));
    CHECK(string_of(0, 121, none) == String(0));
    CHECK(string_of(0, 121, 1) == String(3509));
    CHECK(string_of(0, 201, 1) == String(3501));
    CHECK(string_of(0, 201, 2) == String(3510));
    CHECK(string_of(6, 100007, none) == String(3506));
    CHECK(string_of(6, 100007, 21) == String(3511));
    CHECK(string_of(43, 100004, none) == String(3505));
    CHECK(string_of(49, 100001, none) == String(3513));
    CHECK(string_of(49, 100001, 67) == String(3501));
}

TEST_CASE("a loose book is made out with the skill Scout alone, from nearer outside the overworld") {
    constexpr std::size_t chest = 32;
    constexpr std::size_t loose_book = 302;
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        data::Character character;
        const auto made_out = [&](std::size_t kind, float distance, std::size_t segment) {
            return rules::makes_out_a_prop(character, steam, kind, distance, segment);
        };
        CHECK(made_out(chest, 2048.0F, 1));
        CHECK(!made_out(loose_book, 10.0F, 0));
        character.skills[steam ? 33 : 19] = 1;
        CHECK(made_out(loose_book, 1024.0F, 0));
        CHECK(!made_out(loose_book, 1025.0F, 0));
        CHECK(made_out(loose_book, 682.0F, 1));
        CHECK(!made_out(loose_book, 683.0F, 1));
        character.skills[steam ? 33 : 19] = 10;
        CHECK(made_out(loose_book, 1024.0F, 1));
        CHECK(!made_out(loose_book, 1025.0F, 1));
    }
}

TEST_CASE("the tooltip of Steam names a loose book that is near without the skill Scout, and with it one farther away") {
    data::Character character;
    const auto made_out = [&](float distance) {
        return rules::makes_out_a_prop_in_the_tooltip(character, 302, distance);
    };
    CHECK(rules::makes_out_a_prop_in_the_tooltip(character, 32, 9000.0F));
    CHECK(made_out(1152.0F));
    CHECK(!made_out(1153.0F));
    character.skills[33] = 2;
    CHECK(made_out(1408.0F));
    CHECK(!made_out(1409.0F));
    character.skills[33] = 20;
    CHECK(made_out(2560.0F));
    CHECK(!made_out(2561.0F));
}
