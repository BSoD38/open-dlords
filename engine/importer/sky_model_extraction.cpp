#include "engine/importer/sky_model_extraction.h"

#include "engine/data/model_table.h"
#include "engine/formats/byte_reader.h"
#include "engine/importer/code_search.h"
#include "engine/importer/x86_decode.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace odl::importer {

using data::ModelTable;
using data::SkyModelTable;
using formats::FormatError;

namespace {

// The clock, as hours times 100 plus minutes, at which the sky becomes that of the day, of dusk and
// of the night.
constexpr std::array<std::uint32_t, 3> changes_of_sky = {600, 1800, 2000};
constexpr std::uint32_t farthest_compare_from_entry = 0x400;

std::vector<std::string> files_at(const PeImage& image, std::uint32_t table) {
    const X86Machine memory(image);
    std::vector<std::string> files;
    for (; files.size() <= SkyModelTable::max_skies * SkyModelTable::weathers; table += 4) {
        const auto name = memory.pointed_text(table, ModelTable::max_file_length);
        if (!name || !ModelTable::valid_file(*name)) {
            break;
        }
        files.push_back(*name);
    }
    return files;
}

std::vector<std::string> files_chosen_by(const PeImage& image, std::uint32_t entry) {
    const auto flow = x86_follow_routine(image, entry);
    const auto& compared = flow.compared_numbers;
    const bool goes_by_the_clock = std::all_of(changes_of_sky.begin(), changes_of_sky.end(), [&](std::uint32_t time) {
        return std::find(compared.begin(), compared.end(), time) != compared.end();
    });
    if (!goes_by_the_clock) {
        return {};
    }
    for (const auto table : flow.indexed_tables) {
        if (auto files = files_at(image, table); !files.empty()) {
            return files;
        }
    }
    return {};
}

} // namespace

SkyModelTable extract_sky_models(const PeImage& image) {
    SkyModelTable table;
    for (const auto& mention : routines_mentioning(image, {changes_of_sky[1]}, farthest_compare_from_entry)) {
        table.files = files_chosen_by(image, mention.entry);
        if (table.files.empty()) {
            continue;
        }
        if (table.files.size() % SkyModelTable::weathers != 0 || table.skies() > SkyModelTable::max_skies) {
            throw FormatError("sky models: a table that does not hold a model for each weather");
        }
        return table;
    }
    return table;
}

} // namespace odl::importer
