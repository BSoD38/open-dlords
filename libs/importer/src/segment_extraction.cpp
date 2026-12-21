#include "odl/importer/segment_extraction.h"

#include "code_search.h"
#include "odl/formats/byte_reader.h"
#include "odl/importer/x86_decode.h"
#include "odl/importer/x86_machine.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

namespace odl::importer {

using data::Segment;
using data::SegmentLevel;
using data::SegmentTable;
using formats::FormatError;

namespace {

constexpr std::string_view loader_message = "LOAD SEGMENT: %d START";
constexpr std::string_view level_file_pattern = "%s.bsp";
constexpr std::string_view object_file_pattern = "%s.BOL";

constexpr std::uint64_t step_limit = 1'000'000;
constexpr std::uint32_t page_size = 4096;
constexpr std::uint32_t farthest_message_from_entry = 0x200;

// The stack arguments of the level reader, after the name in EDX.
enum LevelArgument : std::size_t {
    X,
    Z,
    Width,
    Depth,
    OriginOffsetX,
    OriginOffsetY,
    OriginOffsetZ,
    MinX,
    MinZ,
    Deferred,
    LevelArgumentCount,
};

struct LevelCall {
    std::string name;
    std::array<std::int32_t, LevelArgumentCount> arguments{};
};

struct ObjectCall {
    std::string name;
    std::uint32_t level = 0;
};

struct LoaderRun {
    std::vector<LevelCall> levels;
    std::vector<ObjectCall> objects;
};

std::uint32_t only_text(const PeImage& image, std::string_view text) {
    const auto found = find_text(image, text);
    if (found.size() != 1) {
        throw FormatError("segment table: the executable does not hold the text \"" + std::string(text) + "\" once");
    }
    return found.front();
}

std::string name_at(const X86Machine& machine, std::uint32_t address) {
    std::string name;
    for (std::uint32_t i = 0; i <= SegmentTable::max_name_length; ++i) {
        const auto c = static_cast<char>(machine.read(address + i, 1).front());
        if (c == '\0') {
            break;
        }
        name.push_back(c);
    }
    if (!SegmentTable::valid_name(name)) {
        throw FormatError("segment table: the loader names a file in a way the importer does not know");
    }
    return name;
}

class SegmentLoader {
public:
    SegmentLoader(const PeImage& image, std::uint32_t entry, std::uint32_t message_push)
        : image_(image),
          entry_(entry),
          message_(only_text(image, loader_message)),
          level_pattern_(only_text(image, level_file_pattern)),
          object_pattern_(only_text(image, object_file_pattern)),
          segment_variable_(find_segment_variable(message_push)) {}

    LoaderRun run(std::uint32_t segment) {
        X86Machine machine(image_);
        // The terrain segments store the party's place through a pointer that nothing has set.
        machine.map(0, page_size);
        machine.write_u32(segment_variable_, segment);

        LoaderRun result;
        bool announced = false;
        machine.replace_calls([&](X86Machine& m, std::uint32_t target) {
            const auto& routine = routine_at(target);
            const auto stack = m.reg(X86Machine::ESP);
            if (m.read_u32(stack) == message_) {
                announced = m.read_u32(stack + 4) == segment;
            }
            if (routine.kind == Routine::LevelReader) {
                LevelCall call;
                call.name = name_at(m, m.reg(X86Machine::EDX));
                for (std::size_t i = 0; i < call.arguments.size(); ++i) {
                    call.arguments[i] = static_cast<std::int32_t>(m.read_u32(stack + 4 * static_cast<std::uint32_t>(i)));
                }
                result.levels.push_back(std::move(call));
            } else if (routine.kind == Routine::ObjectReader) {
                result.objects.push_back({name_at(m, m.reg(X86Machine::ECX)), m.reg(X86Machine::EDX)});
            }
            m.set_reg(X86Machine::ESP, stack + routine.stack_release);
            // To the loader, -1 is a container that was allocated and a segment without
            // saved objects, which is when it goes on to read the object files.
            m.set_reg(X86Machine::EAX, 0xFFFFFFFF);
        });
        machine.call(entry_, step_limit);
        if (!announced) {
            throw FormatError("segment table: the loader did not announce the segment it was given");
        }
        return result;
    }

private:
    struct Routine {
        enum Kind { Other, LevelReader, ObjectReader };
        Kind kind = Other;
        std::uint32_t stack_release = 0;
    };

    // The loader logs its segment number first, so that number is the last global it
    // loads into EAX before pushing the message.
    std::uint32_t find_segment_variable(std::uint32_t message_push) const {
        std::optional<std::uint32_t> variable;
        std::uint32_t address = entry_;
        while (address < message_push) {
            if (image_.byte_at(address) == 0xA1) {
                variable = std::uint32_t{image_.byte_at(address + 1)} | std::uint32_t{image_.byte_at(address + 2)} << 8 |
                           std::uint32_t{image_.byte_at(address + 3)} << 16 |
                           std::uint32_t{image_.byte_at(address + 4)} << 24;
            }
            address += static_cast<std::uint32_t>(x86_instruction_length(image_, address));
        }
        if (address != message_push || !variable || image_.section_at(*variable) == nullptr) {
            throw FormatError("segment table: not the entry of the segment loader");
        }
        return *variable;
    }

    const Routine& routine_at(std::uint32_t target) {
        auto found = routines_.find(target);
        if (found == routines_.end()) {
            if (image_.section_at(target) == nullptr) {
                throw FormatError("segment table: the loader calls outside the image");
            }
            const auto code = x86_read_routine(image_, target);
            const auto pushes = [&code](std::uint32_t value) {
                return std::find(code.pushed_constants.begin(), code.pushed_constants.end(), value) !=
                       code.pushed_constants.end();
            };
            // Each reader builds its file name from the level name with its own pattern.
            const auto kind = pushes(level_pattern_)    ? Routine::LevelReader
                              : pushes(object_pattern_) ? Routine::ObjectReader
                                                        : Routine::Other;
            found = routines_.emplace(target, Routine{kind, code.stack_release}).first;
        }
        return found->second;
    }

    const PeImage& image_;
    std::uint32_t entry_;
    std::uint32_t message_;
    std::uint32_t level_pattern_;
    std::uint32_t object_pattern_;
    std::uint32_t segment_variable_;
    std::unordered_map<std::uint32_t, Routine> routines_;
};

Segment segment_from(const LoaderRun& run) {
    if (run.levels.size() > SegmentTable::max_levels) {
        throw FormatError("segment table: too many levels in a segment");
    }
    Segment segment;
    for (const auto& call : run.levels) {
        const auto& a = call.arguments;
        if (a[OriginOffsetX] != 0 || a[OriginOffsetY] != 0 || a[OriginOffsetZ] != 0 || a[Deferred] != 0) {
            throw FormatError("segment table: " + call.name + " is placed in a way the importer does not know");
        }
        if (a[Width] <= 0 || a[Depth] <= 0) {
            throw FormatError("segment table: " + call.name + " has no footprint");
        }
        SegmentLevel level;
        level.name = call.name;
        level.x = a[X];
        level.z = a[Z];
        level.min_x = a[MinX];
        level.min_z = a[MinZ];
        level.width = a[Width];
        level.depth = a[Depth];
        segment.levels.push_back(std::move(level));
    }
    for (const auto& call : run.objects) {
        if (call.level < 1 || call.level > segment.levels.size() || !segment.levels[call.level - 1].objects.empty()) {
            throw FormatError("segment table: " + call.name + " holds the objects of no level or of a level that has some");
        }
        segment.levels[call.level - 1].objects = call.name;
    }
    for (const auto& level : segment.levels) {
        if (level.objects.empty()) {
            throw FormatError("segment table: " + level.name + " has no object file");
        }
    }
    return segment;
}

// A routine that runs to its end and announces the segment it was given is the loader.
// What it does after that either makes a table or is something the importer has to learn.
std::optional<SegmentTable> table_from(const PeImage& image, std::uint32_t entry, std::uint32_t message_push) {
    std::optional<SegmentLoader> loader;
    LoaderRun first;
    try {
        loader.emplace(image, entry, message_push);
        first = loader->run(0);
    } catch (const FormatError&) {
        return std::nullopt;
    }

    SegmentTable table;
    table.segments.push_back(segment_from(first));
    for (std::uint32_t number = 1; number < SegmentTable::segment_count; ++number) {
        table.segments.push_back(segment_from(loader->run(number)));
    }
    const bool any_level = std::any_of(table.segments.begin(), table.segments.end(),
                                       [](const Segment& segment) { return !segment.levels.empty(); });
    if (!any_level) {
        throw FormatError("segment table: the loader reads no level");
    }
    return table;
}

} // namespace

SegmentTable extract_segment_table(const PeImage& image) {
    const auto messages = find_text(image, loader_message);
    for (const auto& section : image.sections()) {
        if (!section.executable) {
            continue;
        }
        for (const auto message : messages) {
            for (const auto message_push : pushes_of(image, section, message)) {
                for (const auto entry : call_targets_up_to(image, section, message_push)) {
                    if (message_push - entry > farthest_message_from_entry) {
                        break;
                    }
                    if (auto table = table_from(image, entry, message_push)) {
                        return std::move(*table);
                    }
                }
            }
        }
    }
    throw FormatError("segment table: no routine in the executable loads the segments");
}

} // namespace odl::importer
