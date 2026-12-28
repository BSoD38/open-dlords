#include "engine/importer/spell_extraction.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/table_search.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

namespace odl::importer {

using data::Spell;
using data::SpellRecipe;
using data::SpellSchool;
using data::SpellTable;
using formats::ByteReader;
using formats::FormatError;

namespace {

const std::string file = "spells";

constexpr std::size_t name_size = 32;
constexpr std::size_t fewest_spells = 32;
constexpr std::size_t fewest_recipes = 8;
constexpr std::int16_t most_level = 20;
constexpr std::int16_t most_learned_level = 100;
constexpr std::int16_t longest_cast_ms = 20'000;
constexpr std::int32_t end_of_recipes = -1;
constexpr std::int32_t most_number = 4096;
constexpr std::int32_t most_kinds = 64;
constexpr std::int32_t always_used_up = 100;

enum class Release { Collectors, Steam };

struct Spells {
    Release release = Release::Collectors;
    std::vector<Spell> spells;
};

// Each of these reads a table, or answers nothing where there is none.

std::optional<Spell> read_spell(ByteReader& reader, Release release) {
    const auto in = [](std::int16_t value, std::int16_t least, std::int16_t most) {
        return value >= least && value <= most;
    };
    const auto number = reader.read<std::int16_t>();
    const auto school = reader.read<std::int16_t>();
    if (!in(number, 1, SpellTable::max_spells - 1) || !in(school, 0, static_cast<int>(SpellSchool::count) - 1)) {
        return std::nullopt;
    }
    // The game fills in the name when it starts.
    const auto name = reader.read_bytes(name_size);
    const bool steam = release == Release::Steam;
    const auto padding = steam ? reader.read<std::int16_t>() : std::int16_t{0};
    const auto level = reader.read<std::int16_t>();
    const auto place = reader.read<std::int16_t>();
    const auto cast_time = reader.read<std::int16_t>();
    const auto learned_at = steam ? reader.read<std::int16_t>() : std::int16_t{0};
    const auto aims = reader.read<std::int16_t>();
    const auto way = reader.read<std::int16_t>();
    const auto purpose = reader.read<std::int16_t>();
    const auto action = reader.read<std::int16_t>();
    const auto end = reader.read<std::int16_t>();
    if (!std::all_of(name.begin(), name.end(), [](std::byte b) { return b == std::byte{0}; }) || padding != 0 ||
        !in(level, steam ? 0 : 1, most_level) || !in(place, 0, most_level) || !in(cast_time, 0, longest_cast_ms) ||
        !in(aims, 0, 1) || !in(way, 0, 3) || !in(purpose, 0, Spell::Summons) || !in(action, -1, 0xFF) || end != 0) {
        return std::nullopt;
    }
    Spell spell;
    spell.number = static_cast<std::uint16_t>(number);
    spell.school = static_cast<SpellSchool>(school);
    spell.level = static_cast<std::uint8_t>(level);
    spell.place = static_cast<std::uint8_t>(place);
    spell.purpose = static_cast<Spell::Purpose>(purpose);
    spell.aims_at_an_enemy = aims != 0;
    spell.needs_a_clear_way = (way & 1) != 0;
    spell.cast_time_ms = static_cast<std::uint16_t>(cast_time);
    // One spell that is out of use has no level here.
    spell.learned_at_level = in(learned_at, 0, most_learned_level) ? static_cast<std::uint8_t>(learned_at) : 0;
    spell.caster_action = action;
    return spell;
}

std::optional<Spells> read_spells(ByteReader& reader) {
    for (const auto release : {Release::Collectors, Release::Steam}) {
        reader.seek(0);
        std::vector<Spell> spells;
        while (spells.size() < SpellTable::max_spells) {
            const auto spell = read_spell(reader, release);
            if (!spell) {
                break;
            }
            spells.push_back(*spell);
        }
        if (spells.size() >= fewest_spells) {
            return Spells{release, std::move(spells)};
        }
    }
    return std::nullopt;
}

// `read_part` answers a kind, or -1 for none, and an amount. Parts that are not there come last.
template <typename ReadPart>
std::optional<std::vector<SpellRecipe>> read_recipes(ByteReader& reader, ReadPart read_part) {
    std::vector<SpellRecipe> recipes;
    while (recipes.size() < SpellTable::max_spells) {
        const auto spell = reader.read<std::int32_t>();
        if (spell == end_of_recipes) {
            return recipes.size() < fewest_recipes ? std::nullopt : std::optional(recipes);
        }
        const auto item = reader.read<std::int32_t>();
        if (spell <= 0 || spell >= static_cast<std::int32_t>(SpellTable::max_spells) || item <= 0 ||
            item >= most_number) {
            return std::nullopt;
        }
        SpellRecipe recipe{static_cast<std::uint16_t>(spell), static_cast<std::uint16_t>(item), {}};
        bool ended = false;
        for (std::size_t part = 0; part < SpellRecipe::most_parts; ++part) {
            const auto [kind, amount] = read_part(reader);
            if (kind == -1) {
                ended = true;
                continue;
            }
            if (ended || kind < 0 || kind >= most_kinds || amount <= 0 || amount >= most_number) {
                return std::nullopt;
            }
            recipe.parts.push_back({static_cast<std::uint8_t>(kind), static_cast<std::uint16_t>(amount)});
        }
        if (recipe.parts.empty()) {
            return std::nullopt;
        }
        recipes.push_back(std::move(recipe));
    }
    return std::nullopt;
}

using Part = std::pair<std::int32_t, std::int32_t>;

std::optional<std::vector<SpellRecipe>> read_mixtures(ByteReader& reader) {
    return read_recipes(reader, [](ByteReader& row) { return Part{row.read<std::int8_t>(), always_used_up}; });
}

std::optional<std::vector<SpellRecipe>> read_stones(ByteReader& reader) {
    return read_recipes(reader, [](ByteReader& row) {
        const auto kind = row.read<std::int16_t>();
        return Part{kind, row.read<std::int16_t>()};
    });
}

std::optional<std::vector<SpellRecipe>> read_asked_reagents(ByteReader& reader) {
    return read_recipes(reader, [](ByteReader& row) {
        const auto kind = row.read<std::int8_t>();
        return Part{kind, row.read<std::int8_t>()};
    });
}

} // namespace

SpellTable extract_spells(const PeImage& image) {
    SpellTable table;
    auto found = find_table(image, file, "the spells", read_spells);
    table.spells = std::move(found.spells);
    if (found.release == Release::Collectors) {
        table.reagents = find_table(image, file, "the reagents that a spell is mixed from", read_mixtures);
        table.stones = find_table(image, file, "the stones of the rune spells", read_stones);
    } else {
        table.reagents = find_table(image, file, "the reagent that a spell asks for", read_asked_reagents);
    }
    table.require_sense();
    return table;
}

} // namespace odl::importer
