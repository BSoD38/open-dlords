#include "odl/data/texture_rules.h"

#include "imported_file.h"

#include <algorithm>
#include <array>
#include <iterator>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'T'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 1;

struct Tag {
    std::string_view text;
    std::uint8_t flags = 0;
    // Whether a name with the tag is still looked up among the listed names.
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
    {"GLOW", Unlit | Blended},
    {"GSRT", Unlit | Blended | Sorted},
    {"ALPH", Blended},
    {"ALPD", Blended | TwoSided},
    {"SORT", Blended | Sorted},
    {"SORD", Blended | Sorted | TwoSided},
    {"MASK", Masked},
    {"MASD", Masked | TwoSided},
};

constexpr auto tag_texts = [] {
    std::array<std::string_view, std::size(known_tags)> texts{};
    std::transform(std::begin(known_tags), std::end(known_tags), texts.begin(), [](const Tag& tag) { return tag.text; });
    return texts;
}();

// As the C library of the game does it, which knows the letters A to Z only.
constexpr char upper(char c) {
    return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
}

bool same_ignoring_case(std::string_view a, std::string_view b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) { return upper(x) == upper(y); });
}

bool starts_with(std::string_view file, std::string_view tag) {
    return same_ignoring_case(file.substr(0, tag.size()), tag);
}

// The game reads past the end of a short name, into the zeros its name field is padded with.
char at(std::string_view file, std::size_t index) {
    return index < file.size() ? file[index] : '\0';
}

// A sign letter, of which only N counts, and a digit. The game takes any character for a digit.
int scroll_at(std::string_view file, std::size_t sign) {
    const int amount = static_cast<signed char>(at(file, sign + 1)) - '0';
    return upper(at(file, sign)) == 'N' ? -amount : amount;
}

void append_text(std::vector<std::byte>& file, std::string_view text) {
    append(file, text.size(), 1);
    for (const char c : text) {
        file.push_back(static_cast<std::byte>(c));
    }
}

std::string read_text(ByteReader& reader) {
    const auto bytes = reader.read_bytes(reader.read<std::uint8_t>());
    std::string text(bytes.size(), '\0');
    std::transform(bytes.begin(), bytes.end(), text.begin(), [](std::byte b) { return static_cast<char>(b); });
    return text;
}

void require_whole(const TextureRules& rules) {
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

TextureTraits TextureRules::traits_of(std::string_view file) const {
    TextureTraits traits;
    if (starts_with(file, scroll_tag)) {
        const char surface = upper(at(file, scroll_surface));
        if (surface == 'A' || surface == 'G') {
            traits.flags |= Blended;
        }
        if (surface == 'G') {
            traits.flags |= Unlit;
        }
        traits.scroll_u = scroll_at(file, scroll_u_sign);
        traits.scroll_v = scroll_at(file, scroll_v_sign);
    }
    for (const auto& tag : known_tags) {
        if (starts_with(file, tag.text)) {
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
        if (traits.has(Blended)) {
            traits.flags &= static_cast<std::uint8_t>(~Masked);
        }
    }
    return traits;
}

std::span<const std::string_view> TextureRules::tags() {
    return tag_texts;
}

bool TextureRules::valid_name(const Named& named) {
    constexpr std::uint8_t listed_flags = Masked | Blended | TwoSided | Foliage;
    const bool printable =
        std::all_of(named.name.begin(), named.name.end(), [](char c) { return c > ' ' && c <= '~'; });
    const bool one_surface = (named.flags & Masked) == 0 || (named.flags & Blended) == 0;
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
    require_whole(rules);
    return rules;
}

std::vector<std::byte> TextureRules::serialize() const {
    require_whole(*this);
    auto file = start_imported_file(magic, format_version, source);
    append(file, names.size(), 4);
    for (const auto& named : names) {
        append_text(file, named.name);
        append(file, named.flags, 1);
    }
    return file;
}

} // namespace odl::data
