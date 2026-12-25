#include "engine/importer/texture_extraction.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/code_search.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace odl::importer {

using data::TextureRules;
using data::TextureTraits;
using formats::FormatError;

namespace {

// A tag that only the routine compares a name with.
constexpr std::string_view sought_tag = "GSRT";
constexpr std::uint32_t farthest_tag_from_entry = 0x200;
constexpr std::uint64_t step_limit = 100'000;
constexpr std::size_t longest_text = 0x100;

// The routine takes a name and output pointers for a word of flags, the number of a pixel
// format and two scroll amounts.
constexpr std::uint32_t scratch = 0x60000000;
constexpr std::uint32_t scratch_size = 0x1000;
constexpr std::uint32_t name_at = scratch;
constexpr std::uint32_t flags_at = scratch + 0x800;
constexpr std::uint32_t format_at = scratch + 0x804;
constexpr std::uint32_t scroll_u_at = scratch + 0x808;
constexpr std::uint32_t scroll_v_at = scratch + 0x80C;
constexpr std::uint32_t stack_arguments = 12;
constexpr std::uint32_t unwritten = 0xA5A5A5A5;

struct GameFlag {
    std::uint32_t bit = 0;
    TextureTraits::Flag flag{};
};

constexpr GameFlag game_flags[] = {
    {0x01, TextureTraits::AlphaTested},  {0x02, TextureTraits::DoubleSided}, {0x08, TextureTraits::AlphaBlended},
    {0x10, TextureTraits::Foliage}, {0x20, TextureTraits::Sorted},   {0x40, TextureTraits::Unlit},
};
// Of the three pixel formats the game makes textures in.
constexpr std::uint32_t format_with_alpha = 0;
constexpr std::uint32_t format_without_alpha = 2;

constexpr char upper(char c) {
    return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
}

bool same_ignoring_case(std::string_view a, std::string_view b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) { return upper(x) == upper(y); });
}

std::string lower(std::string_view text) {
    std::string result(text);
    std::transform(result.begin(), result.end(), result.begin(),
                   [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return result;
}

std::optional<std::string> text_at(const X86Machine& machine, std::uint32_t address) {
    std::string text;
    try {
        for (; text.size() <= longest_text; ++address) {
            const auto c = static_cast<char>(machine.read(address, 1).front());
            if (c == '\0') {
                return text;
            }
            text.push_back(c);
        }
    } catch (const FormatError&) {
    }
    return std::nullopt;
}

void write_text(X86Machine& machine, std::uint32_t address, std::string_view text) {
    for (std::size_t start = 0; start < text.size(); start += 4) {
        std::uint32_t word = 0;
        for (std::size_t i = 0; i < 4 && start + i < text.size(); ++i) {
            word |= std::uint32_t{static_cast<std::uint8_t>(text[start + i])} << (8 * i);
        }
        machine.write_u32(address + static_cast<std::uint32_t>(start), word);
    }
}

void add_once(std::vector<std::string>& texts, const std::string& text) {
    if (std::find(texts.begin(), texts.end(), text) == texts.end()) {
        texts.push_back(text);
    }
}

// Runs a routine as the game's reader of texture names. The routine leaves the work on the
// name to four routines of the C library, which this emulates: the search for the last dot,
// the upper-casing of a letter, and two case-insensitive comparisons, one of them over a
// given number of characters.
class NameRoutine {
public:
    NameRoutine(const PeImage& image, std::uint32_t entry) : image_(image), entry_(entry) {}

    // Runs the routine on a name that equals nothing, to see every text it compares a name
    // with. False when the routine does not behave like the one sought.
    bool learn() {
        const auto run = run_on("~", true);
        const bool plain = run && run->flags == 0 && run->format == format_without_alpha && run->scroll_u == 0 &&
                           run->scroll_v == 0;
        if (!plain) {
            return false;
        }
        std::vector<std::uint32_t> comparers;
        for (const auto& comparison : run->comparisons) {
            if (std::find(comparers.begin(), comparers.end(), comparison.routine) == comparers.end()) {
                comparers.push_back(comparison.routine);
            }
        }
        // The one that counts characters is passed the length of every tag.
        const auto counts = [&](std::uint32_t comparer) {
            return std::all_of(run->comparisons.begin(), run->comparisons.end(), [&](const Comparison& comparison) {
                return comparison.routine != comparer || comparison.count == comparison.text.size();
            });
        };
        if (comparers.size() != 2 || counts(comparers[0]) == counts(comparers[1])) {
            return false;
        }
        counting_ = counts(comparers[0]) ? comparers[0] : comparers[1];
        for (const auto& comparison : run->comparisons) {
            add_once(comparison.routine == counting_ ? tags_ : names_, comparison.text);
        }
        return std::find(tags_.begin(), tags_.end(), sought_tag) != tags_.end();
    }

    const std::vector<std::string>& tags() const { return tags_; }
    const std::vector<std::string>& names() const { return names_; }

    TextureTraits read(std::string_view name) const {
        const auto run = run_on(name, false);
        if (!run) {
            throw FormatError("textures: the game reads a texture's name in a way the importer cannot follow");
        }
        TextureTraits traits;
        auto unknown = run->flags;
        for (const auto& known : game_flags) {
            if ((run->flags & known.bit) != 0) {
                traits.flags |= known.flag;
            }
            unknown &= ~known.bit;
        }
        if (unknown != 0) {
            throw FormatError("textures: the game gives a texture a trait the importer does not know");
        }
        if (run->format != (traits.keeps_alpha() ? format_with_alpha : format_without_alpha)) {
            throw FormatError("textures: the game picks a texture's pixel format in a way the importer does not know");
        }
        traits.scroll_u = run->scroll_u;
        traits.scroll_v = run->scroll_v;
        return traits;
    }

private:
    struct Comparison {
        std::uint32_t routine = 0;
        std::string text;
        // The argument in the slot where the length-limited comparison takes its count.
        std::uint32_t count = 0;
    };

    struct Run {
        std::uint32_t flags = 0;
        std::uint32_t format = 0;
        std::int32_t scroll_u = 0;
        std::int32_t scroll_v = 0;
        std::vector<Comparison> comparisons;
    };

    std::optional<Run> run_on(std::string_view name, bool nothing_equals) const {
        if (name.size() > longest_text) {
            return std::nullopt;
        }
        Run run;
        bool followed = true;
        try {
            X86Machine machine(image_);
            machine.map(scratch, scratch_size);
            write_text(machine, name_at, name);
            for (const auto result : {flags_at, format_at, scroll_u_at, scroll_v_at}) {
                machine.write_u32(result, unwritten);
            }
            machine.replace_calls([&](X86Machine& m, std::uint32_t target) {
                const auto stack = m.reg(X86Machine::ESP);
                const auto first = m.read_u32(stack);
                const auto lost = [&] {
                    followed = false;
                    m.stop();
                    return true;
                };
                if (first != name_at) {
                    // A sign-extended character that the routine wants upper-cased.
                    const auto character = static_cast<std::int32_t>(first);
                    if (character < -128 || character > 255) {
                        return lost();
                    }
                    m.set_reg(X86Machine::EAX, character >= 'a' && character <= 'z' ? first - ('a' - 'A') : first);
                    return true;
                }
                const auto current = text_at(m, name_at);
                const auto second = m.read_u32(stack + 4);
                if (!current) {
                    return lost();
                }
                if (second == '.') {
                    const auto dot = current->rfind('.');
                    m.set_reg(X86Machine::EAX,
                              dot == std::string::npos ? 0 : name_at + static_cast<std::uint32_t>(dot));
                    return true;
                }
                const auto text = text_at(m, second);
                if (!text || text->empty()) {
                    return lost();
                }
                const auto count = m.read_u32(stack + 8);
                run.comparisons.push_back({target, *text, count});
                const bool equal =
                    !nothing_equals && (target == counting_
                                            ? same_ignoring_case(current->substr(0, count), text->substr(0, count))
                                            : same_ignoring_case(*current, *text));
                m.set_reg(X86Machine::EAX, equal ? 0 : 1);
                return true;
            });
            const auto stack = machine.reg(X86Machine::ESP);
            machine.set_reg(X86Machine::ECX, name_at);
            machine.set_reg(X86Machine::EDX, flags_at);
            machine.set_reg(X86Machine::ESP, stack - stack_arguments);
            machine.write_u32(stack - 12, format_at);
            machine.write_u32(stack - 8, scroll_u_at);
            machine.write_u32(stack - 4, scroll_v_at);
            machine.call(entry_, step_limit);
            const auto flags = machine.read_u32(flags_at) & 0xFFFF;
            run.flags = flags;
            run.format = machine.read_u32(format_at);
            run.scroll_u = static_cast<std::int32_t>(machine.read_u32(scroll_u_at));
            run.scroll_v = static_cast<std::int32_t>(machine.read_u32(scroll_v_at));
            const bool all_written = flags != (unwritten & 0xFFFF) && run.format != unwritten &&
                                     machine.read_u32(scroll_u_at) != unwritten &&
                                     machine.read_u32(scroll_v_at) != unwritten;
            if (!followed || !all_written || machine.reg(X86Machine::ESP) != stack) {
                return std::nullopt;
            }
        } catch (const FormatError&) {
            return std::nullopt;
        }
        return run;
    }

    const PeImage& image_;
    std::uint32_t entry_;
    std::uint32_t counting_ = 0;
    std::vector<std::string> tags_;
    std::vector<std::string> names_;
};

// Names that show whether the routine reads tags, letter case, extensions and the scroll
// amounts as TextureRules does.
std::vector<std::string> names_to_try(const TextureRules& rules) {
    constexpr std::string_view rest = "_wall.tga";
    std::vector<std::string> names{"", "~", "wall.tga", "SCRA", "SCRGN", "scrxp4"};
    for (const auto tag : TextureRules::tags()) {
        names.emplace_back(tag);
        names.push_back(std::string(tag) + std::string(rest));
        names.push_back(lower(tag) + std::string(rest));
        names.push_back(std::string(tag.substr(0, tag.size() - 1)) + std::string(rest));
    }
    for (const char surface : {'A', 'g', 'X'}) {
        for (const char u_sign : {'P', 'N', 'n'}) {
            for (const char u : {'0', '7'}) {
                for (const char v_sign : {'P', 'N', 'n'}) {
                    for (const char v : {'0', '4'}) {
                        names.push_back(std::string("scr") + surface + u_sign + u + v_sign + v + std::string(rest));
                    }
                }
            }
        }
    }
    for (const auto& named : rules.names) {
        names.push_back(named.name);
        names.push_back(lower(named.name) + ".tga");
        names.push_back(named.name + "~");
        names.push_back("~" + named.name);
    }
    return names;
}

TextureRules rules_read_by(const NameRoutine& routine) {
    const auto known = TextureRules::tags();
    if (!std::is_permutation(routine.tags().begin(), routine.tags().end(), known.begin(), known.end())) {
        throw FormatError("textures: the game looks for tags at the start of a name that are not the ones the importer knows");
    }
    TextureRules rules;
    for (const auto& name : routine.names()) {
        const auto traits = routine.read(name);
        if (traits == TextureTraits{}) {
            continue;
        }
        const TextureRules::Named named{name, traits.flags};
        if (traits.scroll_u != 0 || traits.scroll_v != 0 || !TextureRules::valid_name(named) ||
            rules.names.size() == TextureRules::max_names) {
            throw FormatError("textures: a listed name the importer cannot make sense of");
        }
        rules.names.push_back(named);
    }
    for (const auto& name : names_to_try(rules)) {
        if (routine.read(name) != rules.traits_of(name)) {
            throw FormatError("textures: the game reads the name '" + name + "' in a way the importer does not know");
        }
    }
    return rules;
}

} // namespace

TextureRules extract_texture_rules(const PeImage& image) {
    for (const auto tag : find_text(image, sought_tag)) {
        for (const auto& section : image.sections()) {
            if (!section.executable) {
                continue;
            }
            for (const auto push : pushes_of(image, section, tag)) {
                for (const auto entry : call_targets_up_to(image, section, push)) {
                    if (push - entry > farthest_tag_from_entry) {
                        break;
                    }
                    NameRoutine routine(image, entry);
                    if (routine.learn()) {
                        return rules_read_by(routine);
                    }
                }
            }
        }
    }
    throw FormatError("textures: no routine in the executable reads a texture's traits from its name");
}

} // namespace odl::importer
