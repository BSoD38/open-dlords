#include "odl/importer/item_extraction.h"

#include "odl/importer/x86_machine.h"
#include "odl/formats/byte_reader.h"

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <utility>

namespace odl::importer {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr std::size_t minimum_constant_stores = 256;
constexpr std::size_t maximum_candidates = 256;
constexpr std::uint64_t step_limit = 4'000'000;
constexpr std::uint32_t maximum_items = 0xFFFF;

std::uint32_t read_u32(std::span<const std::byte> bytes, std::size_t offset) {
    return ByteReader(bytes.subspan(offset, 4)).read<std::uint32_t>();
}

// Addresses of `MOV word ptr [address], constant` instructions. The builder is made of
// thousands of them, and hardly any other code uses the form.
std::vector<std::uint32_t> constant_stores(const PeImage& image, const PeImage::Section& section) {
    const auto code = image.file_data(section);
    std::vector<std::uint32_t> found;
    for (std::size_t i = 0; i + 9 <= code.size(); ++i) {
        if (code[i] == std::byte{0x66} && code[i + 1] == std::byte{0xC7} && code[i + 2] == std::byte{0x05} &&
            image.section_at(read_u32(code, i + 3)) != nullptr) {
            found.push_back(section.address + static_cast<std::uint32_t>(i));
        }
    }
    return found;
}

// Targets of CALL instructions that lie at or below `limit`, nearest first. A scan of raw
// bytes also yields targets that are not real, so each one still has to prove itself.
std::vector<std::uint32_t> call_targets_up_to(const PeImage& image, const PeImage::Section& section,
                                              std::uint32_t limit) {
    const auto code = image.file_data(section);
    std::vector<std::uint32_t> targets;
    for (std::size_t i = 0; i + 5 <= code.size(); ++i) {
        if (code[i] != std::byte{0xE8}) {
            continue;
        }
        const auto target = section.address + static_cast<std::uint32_t>(i) + 5 + read_u32(code, i + 1);
        if (target >= section.address && target <= limit) {
            targets.push_back(target);
        }
    }
    std::sort(targets.begin(), targets.end(), std::greater<>());
    targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
    targets.resize(std::min(targets.size(), maximum_candidates));
    return targets;
}

// The builder clears each record before filling it and returns the last item number, so
// the fills give the record size and the place of item 1.
std::optional<RawItemTable> build_from(const PeImage& image, std::uint32_t entry) {
    try {
        X86Machine machine(image);
        machine.call(entry, step_limit);
        const auto count = machine.reg(X86Machine::EAX);
        if (count == 0 || count > maximum_items) {
            return std::nullopt;
        }

        std::map<std::uint32_t, std::size_t> clears_by_size;
        std::uint32_t record_size = 0;
        std::size_t most_clears = 0;
        for (const auto& fill : machine.fills()) {
            if (fill.value != 0) {
                continue;
            }
            const auto clears = ++clears_by_size[fill.size];
            if (clears > most_clears) {
                most_clears = clears;
                record_size = fill.size;
            }
        }
        if (record_size == 0) {
            return std::nullopt;
        }

        std::uint32_t first = 0xFFFFFFFF;
        std::uint32_t last = 0;
        for (const auto& fill : machine.fills()) {
            if (fill.value == 0 && fill.size == record_size) {
                first = std::min(first, fill.address);
                last = std::max(last, fill.address);
            }
        }
        const bool spans_every_item = (last - first) % record_size == 0 && (last - first) / record_size + 1 == count;
        if (!spans_every_item) {
            return std::nullopt;
        }

        RawItemTable table;
        table.record_size = record_size;
        table.count = count;
        table.records = machine.read(first, std::size_t{count} * record_size);
        return table;
    } catch (const FormatError&) {
        return std::nullopt;
    }
}

} // namespace

std::span<const std::byte> RawItemTable::record(std::size_t number) const {
    if (number < 1 || number > count) {
        throw FormatError("item table: no such item");
    }
    return std::span(records).subspan((number - 1) * record_size, record_size);
}

RawItemTable extract_item_table(const PeImage& image) {
    for (const auto& section : image.sections()) {
        if (!section.executable) {
            continue;
        }
        const auto stores = constant_stores(image, section);
        if (stores.size() < minimum_constant_stores) {
            continue;
        }
        // Nearly all of the stores are in the builder, so the middle one is inside it and
        // the builder's entry is a call target below that.
        for (const auto entry : call_targets_up_to(image, section, stores[stores.size() / 2])) {
            if (auto table = build_from(image, entry)) {
                return std::move(*table);
            }
        }
    }
    throw FormatError("item table: no routine in the executable builds it");
}

} // namespace odl::importer
