#include "engine/importer/sky_model_extraction.h"

#include "engine/data/model_table.h"
#include "engine/formats/byte_reader.h"
#include "engine/importer/code_search.h"
#include "engine/importer/x86_decode.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <array>
#include <optional>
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

std::optional<std::string> file_named_at(const X86Machine& memory, std::uint32_t entry) {
    try {
        std::string name;
        for (auto address = memory.read_u32(entry);; ++address) {
            const auto c = static_cast<char>(memory.read(address, 1).front());
            if (c == '\0') {
                return ModelTable::valid_file(name) ? std::optional(name) : std::nullopt;
            }
            if (name.size() == ModelTable::max_file_length) {
                return std::nullopt;
            }
            name.push_back(c);
        }
    } catch (const FormatError&) {
        return std::nullopt;
    }
}

std::vector<std::string> files_at(const PeImage& image, std::uint32_t table) {
    const X86Machine memory(image);
    std::vector<std::string> files;
    for (; files.size() <= SkyModelTable::max_skies * SkyModelTable::weathers; table += 4) {
        const auto name = file_named_at(memory, table);
        if (!name) {
            break;
        }
        files.push_back(*name);
    }
    return files;
}

std::vector<std::string> files_chosen_by(const PeImage& image, std::uint32_t entry) {
    X86Flow flow;
    try {
        flow = x86_follow_routine(image, entry);
    } catch (const FormatError&) {
        return {};
    }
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
    for (const auto& section : image.sections()) {
        if (!section.executable) {
            continue;
        }
        for (const auto compare : mentions_of(image, section, changes_of_sky[1])) {
            for (const auto entry : call_targets_up_to(image, section, compare)) {
                if (compare - entry > farthest_compare_from_entry) {
                    break;
                }
                table.files = files_chosen_by(image, entry);
                if (table.files.empty()) {
                    continue;
                }
                if (table.files.size() % SkyModelTable::weathers != 0 || table.skies() > SkyModelTable::max_skies) {
                    throw FormatError("sky models: a table that does not hold a model for each weather");
                }
                return table;
            }
        }
    }
    return table;
}

} // namespace odl::importer
