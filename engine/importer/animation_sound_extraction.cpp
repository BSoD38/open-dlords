#include "engine/importer/animation_sound_extraction.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/code.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <limits>
#include <string_view>
#include <vector>

namespace odl::importer {

using data::AnimationSoundTable;
using formats::FormatError;

namespace {

constexpr std::string_view too_many_message = "MODEL:%d ANIM:%d TOO MANY SOUND CUES!";
constexpr std::uint64_t step_limit = 10'000;
// The routines that set the first cue of a track and one more cue take four arguments on the stack.
constexpr std::uint32_t release_of_a_cue = 16;
// The slot of a creature's model is its body type plus this. The fill does nothing for a slot past the last one.
constexpr std::uint32_t first_creature_slot = 17;
// In place of a sound. The cue never plays.
constexpr std::uint32_t no_sound = 0xFFFF;

struct Routines {
    std::uint32_t fill = 0;
    std::uint32_t one_more_cue = 0;
    // The game's global that is 0 in a segment without terrain.
    std::uint32_t terrain = 0;
};

Routines find_routines(Code& code) {
    Routines routines;
    std::size_t most_calls = 0;
    for (const auto one_more : code.routines_saying(too_many_message)) {
        for (const auto& [caller, calls] : code.callers_of(one_more)) {
            if (calls > most_calls) {
                most_calls = calls;
                routines.fill = caller;
                routines.one_more_cue = one_more;
            }
        }
    }
    if (most_calls == 0) {
        throw FormatError("animation sounds: no routine in the executable fills in the sounds of animations");
    }
    const auto& globals = code.flow(routines.fill).consulted_globals;
    if (globals.empty() || std::ranges::any_of(globals, [&](auto global) { return global != globals.front(); })) {
        throw FormatError("animation sounds: the sounds depend on something other than the terrain");
    }
    routines.terrain = globals.front();
    return routines;
}

std::uint16_t number_of_16_bits(std::uint32_t value) {
    if (value > std::numeric_limits<std::uint16_t>::max()) {
        throw FormatError("animation sounds: a cue with a number that is too large");
    }
    return static_cast<std::uint16_t>(value);
}

class Filler {
public:
    explicit Filler(const PeImage& image) : code_(image), routines_(find_routines(code_)), machine_(image) {
        machine_.replace_calls([this](X86Machine&, std::uint32_t target) { return on_call(target); });
    }

    AnimationSoundTable::Tracks run(std::uint32_t body_type, bool on_terrain) {
        tracks_ = {};
        machine_.write_u32(routines_.terrain, on_terrain ? 1 : 0);
        machine_.set_reg(X86Machine::ECX, body_type + first_creature_slot);
        machine_.set_reg(X86Machine::EDX, body_type);
        machine_.call(routines_.fill, step_limit);
        for (auto& track : tracks_) {
            std::erase_if(track, [](const AnimationSoundTable::Cue& cue) { return cue.sound == no_sound; });
        }
        return tracks_;
    }

private:
    bool on_call(std::uint32_t target) {
        if (code_.stack_release_of(target) != release_of_a_cue) {
            return false;
        }
        const auto stack = machine_.reg(X86Machine::ESP);
        const auto argument = [&](std::uint32_t index) { return machine_.read_u32(stack + 4 * index); };
        const auto number = machine_.reg(X86Machine::EDX);
        if (number >= tracks_.size()) {
            throw FormatError("animation sounds: a model with more tracks than the importer takes");
        }
        auto& track = tracks_[number];
        if (target != routines_.one_more_cue) {
            track.clear();
        } else if (argument(0) != track.size()) {
            throw FormatError("animation sounds: a cue out of order");
        }
        const auto dust = argument(2);
        if (dust > AnimationSoundTable::max_dust) {
            throw FormatError("animation sounds: a kind of dust that the importer does not know");
        }
        track.push_back({static_cast<std::uint16_t>(argument(1) & 0xFFFF), number_of_16_bits(argument(3)),
                         static_cast<std::uint8_t>(dust)});
        machine_.set_reg(X86Machine::ESP, stack + release_of_a_cue);
        return true;
    }

    Code code_;
    Routines routines_;
    X86Machine machine_;
    AnimationSoundTable::Tracks tracks_;
};

} // namespace

AnimationSoundTable extract_animation_sounds(const PeImage& image, std::size_t body_type_count) {
    Filler filler(image);
    AnimationSoundTable table;
    table.body_types.resize(body_type_count);
    for (std::uint32_t number = 0; number < body_type_count; ++number) {
        table.body_types[number] = {filler.run(number, false), filler.run(number, true)};
    }
    return table;
}

} // namespace odl::importer
