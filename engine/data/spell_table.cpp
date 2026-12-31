#include "engine/data/spell_table.h"

#include "engine/data/imported_file.h"

#include <algorithm>
#include <set>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'G'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 1;

bool is_a_purpose(Spell::Purpose purpose) {
    return purpose == Spell::Attacks || purpose == Spell::Heals || purpose == Spell::Helps || purpose == Spell::Arms ||
           purpose == Spell::Summons;
}

std::vector<SpellRecipe> read_recipes(ByteReader& reader) {
    std::vector<SpellRecipe> recipes(reader.read<std::uint16_t>());
    for (auto& recipe : recipes) {
        recipe.spell = reader.read<std::uint16_t>();
        recipe.item = reader.read<std::uint16_t>();
        recipe.parts.resize(reader.read<std::uint8_t>());
        for (auto& part : recipe.parts) {
            part.kind = reader.read<std::uint8_t>();
            part.amount = reader.read<std::uint16_t>();
        }
    }
    return recipes;
}

void append_recipes(std::vector<std::byte>& file, const std::vector<SpellRecipe>& recipes) {
    append(file, recipes.size(), 2);
    for (const auto& recipe : recipes) {
        append(file, recipe.spell, 2);
        append(file, recipe.item, 2);
        append(file, recipe.parts.size(), 1);
        for (const auto& part : recipe.parts) {
            append(file, part.kind, 1);
            append(file, part.amount, 2);
        }
    }
}

} // namespace

const Spell* SpellTable::find(std::uint16_t number) const {
    const auto found =
        std::find_if(spells.begin(), spells.end(), [&](const Spell& spell) { return spell.number == number; });
    return found == spells.end() ? nullptr : &*found;
}

void SpellTable::require_sense() const {
    if (std::max({spells.size(), reagents.size(), stones.size()}) > max_spells) {
        throw FormatError("spells: a table with too many rows");
    }
    std::set<std::uint16_t> numbers;
    for (const auto& spell : spells) {
        if (spell.number == 0 || spell.school >= SpellSchool::count || !is_a_purpose(spell.purpose) ||
            spell.caster_action < -1) {
            throw FormatError("spells: a spell that makes no sense");
        }
        if (!numbers.insert(spell.number).second) {
            throw FormatError("spells: two spells of one number");
        }
    }
    for (const auto* recipes : {&reagents, &stones}) {
        if (!std::all_of(recipes->begin(), recipes->end(), [&](const SpellRecipe& recipe) {
                return numbers.contains(recipe.spell) && recipe.item != 0 && !recipe.parts.empty() &&
                       recipe.parts.size() <= SpellRecipe::most_parts;
            })) {
            throw FormatError("spells: what a spell is made of makes no sense");
        }
    }
}

SpellTable SpellTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    SpellTable table;
    table.source = read_imported_file_start(reader, magic, format_version, "spells");
    table.spells.resize(reader.read<std::uint16_t>());
    for (auto& spell : table.spells) {
        spell.number = reader.read<std::uint16_t>();
        spell.school = static_cast<SpellSchool>(reader.read<std::uint8_t>());
        spell.level = reader.read<std::uint8_t>();
        spell.place = reader.read<std::uint8_t>();
        spell.purpose = static_cast<Spell::Purpose>(reader.read<std::uint8_t>());
        spell.aims_at_an_enemy = reader.read<std::uint8_t>() != 0;
        spell.needs_a_clear_way = reader.read<std::uint8_t>() != 0;
        spell.cast_time_ms = reader.read<std::uint16_t>();
        spell.learned_at_level = reader.read<std::uint8_t>();
        spell.caster_action = reader.read<std::int16_t>();
    }
    table.reagents = read_recipes(reader);
    table.stones = read_recipes(reader);
    if (!reader.at_end()) {
        throw FormatError("spells: more data than the tables take");
    }
    table.require_sense();
    return table;
}

std::vector<std::byte> SpellTable::serialize() const {
    require_sense();
    auto file = start_imported_file(magic, format_version, source);
    append(file, spells.size(), 2);
    for (const auto& spell : spells) {
        append(file, spell.number, 2);
        append(file, static_cast<std::uint8_t>(spell.school), 1);
        append(file, spell.level, 1);
        append(file, spell.place, 1);
        append(file, spell.purpose, 1);
        append(file, spell.aims_at_an_enemy ? 1 : 0, 1);
        append(file, spell.needs_a_clear_way ? 1 : 0, 1);
        append(file, spell.cast_time_ms, 2);
        append(file, spell.learned_at_level, 1);
        append(file, static_cast<std::uint16_t>(spell.caster_action), 2);
    }
    append_recipes(file, reagents);
    append_recipes(file, stones);
    return file;
}

} // namespace odl::data
