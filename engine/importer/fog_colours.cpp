#include "engine/importer/fog_colours.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/x86_decode.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <optional>
#include <string>

namespace odl::importer {

using data::FogColour;
using formats::FormatError;

namespace {

constexpr std::uint64_t step_limit = 100'000;
constexpr std::uint32_t page_size = 4096;

// IDirect3DDevice9::SetRenderState(D3DRS_FOGCOLOR, colour), with the device on the stack too.
constexpr std::uint32_t fog_colour_state = 34;
constexpr std::uint32_t set_render_state_bytes = 12;

struct Daylight {
    std::uint32_t routine = 0;
    double share = 0.0;
};

struct ColourRun {
    std::optional<std::uint32_t> colour;
    std::vector<std::uint32_t> called;
};

// There is no renderer here. Its pointers read as zero, so a call of one of its methods targets no routine
// in the image. The arguments of that call are what the renderer would have received.
ColourRun run_rule(const PeImage& image, const FogColourCode& code, std::uint32_t rule,
                   const std::optional<Daylight>& daylight) {
    X86Machine machine(image);
    machine.map(0, page_size);
    machine.write_u32(code.rule_variable, rule);
    ColourRun run;
    machine.replace_calls([&](X86Machine& m, std::uint32_t target) {
        if (image.section_at(target) == nullptr) {
            const auto stack = m.reg(X86Machine::ESP);
            if (m.read_u32(stack + 4) != fog_colour_state) {
                throw FormatError("the colour routine sets something else than the colour of the fog");
            }
            run.colour = m.read_u32(stack + 8);
            m.set_reg(X86Machine::ESP, stack + set_render_state_bytes);
            m.set_reg(X86Machine::EAX, 0);
            return true;
        }
        if (daylight && target == daylight->routine) {
            m.float_push(daylight->share);
            return true;
        }
        run.called.push_back(target);
        return false;
    });
    machine.call(code.routine, step_limit);
    return run;
}

template <typename Value>
std::vector<Value> distinct(std::vector<Value> values) {
    std::sort(values.begin(), values.end());
    values.erase(std::unique(values.begin(), values.end()), values.end());
    return values;
}

struct DaylightCode {
    std::uint32_t routine = 0;
    std::uint32_t hour_variable = 0;
};

// Among the routines that the colour routine calls, the daylight routine is the one that loads exactly one
// global, the hour, and indexes a table with it.
DaylightCode find_daylight_code(const PeImage& image, const std::vector<std::uint32_t>& called) {
    std::optional<DaylightCode> found;
    for (const auto target : distinct(called)) {
        X86Routine routine;
        try {
            routine = x86_read_routine(image, target);
        } catch (const FormatError&) {
            continue;
        }
        const auto globals = distinct(routine.loaded_globals);
        const bool uses_global_index = routine.stack_release == 0 && distinct(routine.indexed_tables).size() == 1 &&
                                       routine.jump_tables.empty() && globals.size() == 1;
        if (!uses_global_index) {
            continue;
        }
        if (found) {
            throw FormatError("the colour routine calls two routines that could give the daylight");
        }
        found = DaylightCode{target, globals.front()};
    }
    if (!found) {
        throw FormatError("the colour routine calls no routine that could give the daylight");
    }
    return *found;
}

FogColour::Rgb rgb_of(const ColourRun& run) {
    if (!run.colour) {
        throw FormatError("the colour routine sets no colour for one of the rules");
    }
    return {static_cast<std::uint8_t>(*run.colour >> 16), static_cast<std::uint8_t>(*run.colour >> 8),
            static_cast<std::uint8_t>(*run.colour)};
}

} // namespace

FogColours extract_fog_colours(const PeImage& image, const FogColourCode& code) {
    try {
        std::vector<std::uint32_t> called;
        for (std::uint32_t rule = 0; rule < FogColours::rule_numbers; ++rule) {
            const auto run = run_rule(image, code, rule, std::nullopt);
            called.insert(called.end(), run.called.begin(), run.called.end());
        }
        const auto daylight_code = find_daylight_code(image, called);

        FogColours colours;
        X86Machine machine(image);
        for (std::uint32_t hour = 0; hour < colours.daylight.size(); ++hour) {
            machine.write_u32(daylight_code.hour_variable, hour);
            machine.call(daylight_code.routine, step_limit);
            const auto share = static_cast<float>(machine.float_pop());
            if (!(share >= 0.0F && share <= 1.0F)) {
                throw FormatError("the daylight of an hour is not between 0 and 1");
            }
            colours.daylight[hour] = share;
        }

        for (std::uint32_t rule = 0; rule < FogColours::rule_numbers; ++rule) {
            colours.by_rule.push_back({rgb_of(run_rule(image, code, rule, Daylight{daylight_code.routine, 0.0})),
                                       rgb_of(run_rule(image, code, rule, Daylight{daylight_code.routine, 1.0}))});
        }
        const bool daylight_shows = std::any_of(colours.by_rule.begin(), colours.by_rule.end(),
                                                [](const FogColour& colour) { return colour.night != colour.day; });
        if (!daylight_shows) {
            throw FormatError("the daylight changes no colour");
        }
        return colours;
    } catch (const FormatError& cause) {
        throw FormatError(std::string("segment table: the fog is not coloured in a way the importer knows (") +
                          cause.what() + ")");
    }
}

} // namespace odl::importer
