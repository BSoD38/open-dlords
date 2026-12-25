#include "engine/importer/level_settings.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/code_search.h"
#include "engine/importer/x86_decode.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <array>
#include <bit>
#include <optional>
#include <string>
#include <unordered_map>

namespace odl::importer {

using data::Segment;
using data::SegmentSettings;
using data::SegmentTable;
using formats::FormatError;

namespace {

constexpr std::uint64_t step_limit = 100'000;
constexpr std::uint32_t page_size = 4096;
// The largest distance assumed from the frame routine's entry to its call of the colour routine.
constexpr std::uint32_t farthest_entry = 0x2000;
constexpr std::size_t fog_numbers = 5;
constexpr std::uint32_t full_opacity = 255;

FormatError unknown_code() {
    return FormatError("segment table: no routine changes the settings by level in a way the importer knows");
}

struct FrameRun {
    bool reached_the_colour_routine = false;
    std::optional<std::uint32_t> colour_rule;
    std::vector<std::array<float, fog_numbers>> fog;
    std::vector<float> view_distances;
};

bool holds(const std::vector<std::uint32_t>& list, std::uint32_t value) {
    return std::find(list.begin(), list.end(), value) != list.end();
}

class FrameRoutine {
public:
    FrameRoutine(const PeImage& image, const FrameCode& code) : image_(image), code_(code) {}

    // The frame routine goes by the segment number and calls the colour routine once, at
    // `site`. Of the call targets from which a run reaches that call site, the first is
    // the routine's entry.
    void find(std::uint32_t segment_with_levels) {
        std::optional<std::pair<std::uint32_t, std::uint32_t>> found;
        for (const auto& section : image_.sections()) {
            if (!section.executable) {
                continue;
            }
            for (const auto site : calls_to(image_, section, code_.colour.routine)) {
                if (site >= code_.loader_start && site <= code_.loader_end) {
                    continue;
                }
                std::optional<std::uint32_t> entry;
                for (const auto candidate : call_targets_up_to(image_, section, site)) {
                    if (site - candidate > farthest_entry) {
                        break;
                    }
                    if (loads_the_segment_number(candidate) && comes_to(candidate, site, segment_with_levels)) {
                        entry = candidate;
                    }
                }
                if (entry && found) {
                    throw unknown_code();
                }
                if (entry) {
                    found = {*entry, site};
                }
            }
        }
        if (!found) {
            throw unknown_code();
        }
        entry_ = found->first;
        site_ = found->second;
    }

    // Every call is replaced by a stub that returns the level, which is what the routine that
    // looks up the level under the party would return. The run ends where the colour routine
    // is called, which is after the settings were changed.
    FrameRun run(std::uint32_t segment, std::uint32_t level) { return run_from(entry_, site_, segment, level); }

private:
    FrameRun run_from(std::uint32_t entry, std::uint32_t site, std::uint32_t segment, std::uint32_t level) {
        X86Machine machine(image_);
        // The routine reads the party's position through a pointer that nothing has set.
        machine.map(0, page_size);
        machine.write_u32(code_.segment_variable, segment);
        FrameRun run;
        machine.watch_stores([&](std::uint32_t address, std::uint32_t value) {
            if (address == code_.colour.rule_variable) {
                run.colour_rule = value;
            }
        });
        machine.replace_calls([&](X86Machine& m, std::uint32_t target) {
            if (target == code_.colour.routine) {
                run.reached_the_colour_routine = m.instruction() == site;
                m.stop();
                return true;
            }
            const auto stack = m.reg(X86Machine::ESP);
            const auto number = [&](std::size_t index) {
                return std::bit_cast<float>(m.read_u32(stack + 4 * static_cast<std::uint32_t>(index)));
            };
            const bool sets_fog = target == code_.fog_routine;
            if (sets_fog || holds(code_.fog_number_routines, target)) {
                if (sets_fog) {
                    if (m.reg(X86Machine::EDX) != full_opacity) {
                        throw FormatError("it sets a fog that is not opaque");
                    }
                    run.colour_rule = m.reg(X86Machine::ECX);
                }
                auto& numbers = run.fog.emplace_back();
                for (std::size_t i = 0; i < numbers.size(); ++i) {
                    numbers[i] = number(i);
                }
            } else if (holds(code_.view_distance_routines, target)) {
                run.view_distances.push_back(number(0));
            }
            m.set_reg(X86Machine::ESP, stack + stack_release_of(target));
            m.set_reg(X86Machine::EAX, level);
            return true;
        });
        machine.call(entry, step_limit);
        return run;
    }

    bool comes_to(std::uint32_t entry, std::uint32_t site, std::uint32_t segment) {
        try {
            return run_from(entry, site, segment, 1).reached_the_colour_routine;
        } catch (const FormatError&) {
            return false;
        }
    }

    bool loads_the_segment_number(std::uint32_t entry) const {
        try {
            return holds(x86_read_routine(image_, entry).loaded_globals, code_.segment_variable);
        } catch (const FormatError&) {
            return false;
        }
    }

    std::uint32_t stack_release_of(std::uint32_t target) {
        auto found = stack_releases_.find(target);
        if (found == stack_releases_.end()) {
            if (image_.section_at(target) == nullptr) {
                throw FormatError("it calls outside the image");
            }
            found = stack_releases_.emplace(target, x86_read_routine(image_, target).stack_release).first;
        }
        return found->second;
    }

    const PeImage& image_;
    const FrameCode& code_;
    std::uint32_t entry_ = 0;
    std::uint32_t site_ = 0;
    std::unordered_map<std::uint32_t, std::uint32_t> stack_releases_;
};

// The settings of a level are the segment's own with what the run set in their place.
std::optional<SegmentSettings> settings_from(const FrameRun& run, const SegmentSettings& of_segment) {
    if (!run.reached_the_colour_routine) {
        throw FormatError("it does not come to the colour of the fog");
    }
    SegmentSettings settings = of_segment;
    if (!run.view_distances.empty()) {
        const float first = run.view_distances.front();
        if (std::any_of(run.view_distances.begin(), run.view_distances.end(), [first](float v) { return v != first; })) {
            throw FormatError("it sets two view distances");
        }
        settings.view_distance = first;
    }
    if (run.fog.size() > 1) {
        throw FormatError("it sets the fog more than once");
    }
    if (!run.fog.empty()) {
        const auto& numbers = run.fog.front();
        if (numbers[4] != 1.0F) {
            throw FormatError("it sets a fog whose fifth number is not 1");
        }
        settings.fog_start = numbers[0];
        settings.fog_end = numbers[1];
        settings.device_fog_start = numbers[2];
        settings.device_fog_end = numbers[3];
    }
    if (run.colour_rule) {
        if (*run.colour_rule >= FogColours::rule_numbers - 1) {
            throw FormatError("it sets a colour rule the importer cannot hold");
        }
        settings.fog_colour = static_cast<std::uint8_t>(*run.colour_rule);
    }
    if (!SegmentTable::valid_settings(settings)) {
        throw FormatError("it sets a view distance or a fog that makes no sense");
    }
    if (settings == of_segment) {
        return std::nullopt;
    }
    return settings;
}

} // namespace

void add_level_settings(const PeImage& image, const FrameCode& code, SegmentTable& table) {
    const auto has_levels = [](const Segment& segment) { return !segment.levels.empty(); };
    const auto first_with_levels = std::find_if(table.segments.begin(), table.segments.end(), has_levels);
    if (first_with_levels == table.segments.end()) {
        return;
    }
    FrameRoutine frame(image, code);
    frame.find(static_cast<std::uint32_t>(first_with_levels - table.segments.begin()));

    for (std::size_t number = 0; number < table.segments.size(); ++number) {
        auto& segment = table.segments[number];
        for (std::size_t level = 1; level <= segment.levels.size(); ++level) {
            try {
                const auto run = frame.run(static_cast<std::uint32_t>(number), static_cast<std::uint32_t>(level));
                segment.levels[level - 1].settings = settings_from(run, segment.settings.value());
            } catch (const FormatError& cause) {
                throw FormatError("segment table: segment " + std::to_string(number) + " changes its settings on level " +
                                  std::to_string(level) + " in a way the importer does not know (" + cause.what() + ")");
            }
        }
    }
}

} // namespace odl::importer
