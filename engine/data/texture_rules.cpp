#include "engine/data/texture_rules.h"

#include "engine/data/imported_file.h"
#include "engine/formats/text.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <utility>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;
using formats::same_ignoring_case;
using formats::starts_with_ignoring_case;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'T'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 1;

struct Tag {
    std::string_view text;
    std::uint8_t flags = 0;
    // Whether a name with this tag is also looked up among the listed names.
    bool looked_up = false;
};

constexpr std::string_view scroll_tag = "SCR";
constexpr std::size_t scroll_surface = 3;
constexpr std::size_t scroll_u_sign = 4;
constexpr std::size_t scroll_v_sign = 6;

using enum TextureTraits::Flag;

constexpr Tag known_tags[] = {
    {scroll_tag, 0, true},
    {"LITE", Unlit, true},
    {"GLOW", Unlit | AlphaBlended},
    {"GSRT", Unlit | AlphaBlended | Sorted},
    {"ALPH", AlphaBlended},
    {"ALPD", AlphaBlended | DoubleSided},
    {"SORT", AlphaBlended | Sorted},
    {"SORD", AlphaBlended | Sorted | DoubleSided},
    {"MASK", AlphaTested},
    {"MASD", AlphaTested | DoubleSided},
};

constexpr auto tag_texts = [] {
    std::array<std::string_view, std::size(known_tags)> texts{};
    std::transform(std::begin(known_tags), std::end(known_tags), texts.begin(), [](const Tag& tag) { return tag.text; });
    return texts;
}();

// The game reads past the end of a short name, into the zeros its name field is padded with.
char at(std::string_view file, std::size_t index) {
    return index < file.size() ? file[index] : '\0';
}

// A sign letter, where only N counts, and then a digit. The game accepts any character as a digit.
int scroll_at(std::string_view file, std::size_t sign) {
    const int amount = static_cast<signed char>(at(file, sign + 1)) - '0';
    return formats::lower(at(file, sign)) == 'n' ? -amount : amount;
}

void require_valid(const TextureRules& rules) {
    if (rules.names.size() > TextureRules::max_names) {
        throw FormatError("texture rules: too many names");
    }
    if (!std::all_of(rules.names.begin(), rules.names.end(), TextureRules::valid_name)) {
        throw FormatError("texture rules: a name that makes no sense");
    }
    for (auto named = rules.names.begin(); named != rules.names.end(); ++named) {
        if (std::any_of(rules.names.begin(), named, [&](const TextureRules::Named& earlier) {
                return same_ignoring_case(earlier.name, named->name);
            })) {
            throw FormatError("texture rules: a name listed twice");
        }
    }
}

} // namespace

std::string description_of(const TextureTraits& traits) {
    constexpr std::pair<TextureTraits::Flag, std::string_view> words[] = {
        {AlphaTested, "masked"}, {AlphaBlended, "blended"}, {DoubleSided, "two-sided"},
        {Unlit, "unlit"},        {Sorted, "sorted"},        {Foliage, "foliage"},
    };
    std::string text;
    for (const auto& [flag, word] : words) {
        if (traits.has(flag)) {
            text += (text.empty() ? "" : " ") + std::string(word);
        }
    }
    if (traits.scroll_u != 0 || traits.scroll_v != 0) {
        text += (text.empty() ? "" : " ") + std::string("scroll ") + std::to_string(traits.scroll_u) + ' ' +
                std::to_string(traits.scroll_v);
    }
    return text.empty() ? "plain" : text;
}

TextureTraits TextureRules::traits_of(std::string_view file) const {
    TextureTraits traits;
    if (starts_with_ignoring_case(file, scroll_tag)) {
        const char surface = formats::lower(at(file, scroll_surface));
        if (surface == 'a' || surface == 'g') {
            traits.flags |= AlphaBlended;
        }
        if (surface == 'g') {
            traits.flags |= Unlit;
        }
        traits.scroll_u = scroll_at(file, scroll_u_sign);
        traits.scroll_v = scroll_at(file, scroll_v_sign);
    }
    for (const auto& tag : known_tags) {
        if (starts_with_ignoring_case(file, tag.text)) {
            traits.flags |= tag.flags;
            if (!tag.looked_up) {
                return traits;
            }
        }
    }
    const auto stem = file.substr(0, file.rfind('.'));
    const auto named = std::find_if(names.begin(), names.end(),
                                    [&](const Named& listed) { return same_ignoring_case(listed.name, stem); });
    if (named != names.end()) {
        traits.flags |= named->flags;
        if (traits.has(AlphaBlended)) {
            traits.flags &= static_cast<std::uint8_t>(~AlphaTested);
        }
    }
    return traits;
}

std::span<const std::string_view> TextureRules::tags() {
    return tag_texts;
}

bool TextureRules::valid_name(const Named& named) {
    constexpr std::uint8_t listed_flags = AlphaTested | AlphaBlended | DoubleSided | Foliage;
    const bool printable =
        std::all_of(named.name.begin(), named.name.end(), [](char c) { return c > ' ' && c <= '~'; });
    const bool one_surface = (named.flags & AlphaTested) == 0 || (named.flags & AlphaBlended) == 0;
    return !named.name.empty() && named.name.size() <= max_name_length && printable && named.flags != 0 &&
           (named.flags & ~listed_flags) == 0 && one_surface;
}

TextureRules TextureRules::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    TextureRules rules;
    rules.source = read_imported_file_start(reader, magic, format_version, "texture rules");
    const auto count = reader.read<std::uint32_t>();
    if (count > max_names) {
        throw FormatError("texture rules: too many names");
    }
    rules.names.resize(count);
    for (auto& named : rules.names) {
        named.name = read_text(reader);
        named.flags = reader.read<std::uint8_t>();
    }
    if (!reader.at_end()) {
        throw FormatError("texture rules: more data than the names take");
    }
    require_valid(rules);
    return rules;
}

std::vector<std::byte> TextureRules::serialize() const {
    require_valid(*this);
    auto file = start_imported_file(magic, format_version, source);
    append(file, names.size(), 4);
    for (const auto& named : names) {
        append_text(file, named.name);
        append(file, named.flags, 1);
    }
    return file;
}

} // namespace odl::data
