#include "engine/formats/gr2.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/gr2_compression.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>

namespace odl::formats {

namespace {

using Location = Gr2File::Location;

// Little-endian files with 32-bit pointers; Granny has others for other machines.
constexpr std::array<std::uint8_t, 16> magics[] = {
    {0xB8, 0x67, 0xB0, 0xCA, 0xF8, 0x6D, 0xB1, 0x0F, 0x84, 0x72, 0x8C, 0x7E, 0x5E, 0x19, 0x00, 0x1E},
    {0x29, 0xDE, 0x6C, 0xC0, 0xBA, 0xA4, 0x53, 0x2B, 0x25, 0xF5, 0xB7, 0xA5, 0xF6, 0x66, 0xE2, 0xEE},
};
constexpr std::size_t magic_block_size = 32;
constexpr std::uint32_t known_revision = 6;
constexpr std::size_t section_record_size = 44;
constexpr std::size_t pointer_record_size = 12;
constexpr std::size_t member_record_size = 32;
constexpr std::size_t pointer_size = 4;
constexpr int max_inline_depth = 8;

struct FileInfo {
    std::uint32_t revision = 0;
    std::uint32_t file_size = 0;
    std::uint32_t checksum = 0;
    std::uint32_t section_table = 0; // offset from the end of the magic block
    std::uint32_t section_count = 0;
    Location root_type;
    Location root;
    std::uint32_t tag = 0;
};

FileInfo read_file_info(std::span<const std::byte> file) {
    ByteReader reader(file);
    const auto magic = reader.read_bytes(16);
    const bool known = std::any_of(std::begin(magics), std::end(magics), [&](const auto& candidate) {
        return std::equal(magic.begin(), magic.end(), candidate.begin(),
                          [](std::byte a, std::uint8_t b) { return std::to_integer<std::uint8_t>(a) == b; });
    });
    if (!known) {
        throw FormatError("gr2: not a Granny file of a kind the reader knows");
    }
    reader.seek(20);
    if (reader.read<std::uint32_t>() != 0) {
        throw FormatError("gr2: a header that is compressed");
    }

    reader.seek(magic_block_size);
    FileInfo info;
    info.revision = reader.read<std::uint32_t>();
    info.file_size = reader.read<std::uint32_t>();
    info.checksum = reader.read<std::uint32_t>();
    info.section_table = reader.read<std::uint32_t>();
    info.section_count = reader.read<std::uint32_t>();
    info.root_type.section = reader.read<std::uint32_t>();
    info.root_type.offset = reader.read<std::uint32_t>();
    info.root.section = reader.read<std::uint32_t>();
    info.root.offset = reader.read<std::uint32_t>();
    info.tag = reader.read<std::uint32_t>();
    return info;
}

constexpr std::array<std::uint32_t, 256> crc32_table = [] {
    std::array<std::uint32_t, 256> table{};
    for (std::uint32_t i = 0; i < 256; ++i) {
        std::uint32_t value = i;
        for (int bit = 0; bit < 8; ++bit) {
            value = (value >> 1) ^ ((value & 1) != 0 ? 0xEDB88320u : 0);
        }
        table[i] = value;
    }
    return table;
}();

std::uint32_t size_of(Gr2Kind kind) {
    switch (kind) {
    case Gr2Kind::Int8:
    case Gr2Kind::UInt8:
    case Gr2Kind::BinormalInt8:
    case Gr2Kind::NormalUInt8:
        return 1;
    case Gr2Kind::Int16:
    case Gr2Kind::UInt16:
    case Gr2Kind::BinormalInt16:
    case Gr2Kind::NormalUInt16:
    case Gr2Kind::Real16:
        return 2;
    case Gr2Kind::Real32:
    case Gr2Kind::Int32:
    case Gr2Kind::UInt32:
    case Gr2Kind::String:
    case Gr2Kind::Reference:
    case Gr2Kind::EmptyReference:
        return 4;
    case Gr2Kind::ReferenceToArray:
    case Gr2Kind::ArrayOfReferences:
    case Gr2Kind::VariantReference:
        return 8;
    case Gr2Kind::ReferenceToVariantArray:
        return 12;
    case Gr2Kind::Transform:
        return Gr2Transform::serialized_size;
    case Gr2Kind::Inline:
        break;
    }
    throw FormatError("gr2: a member of a kind the reader does not know");
}

Gr2Type read_type(const Gr2File& file, Location location, int depth) {
    if (depth > max_inline_depth) {
        throw FormatError("gr2: structures held in one another too deep");
    }
    Gr2Type type;
    std::uint64_t size = 0;
    for (;; location = location + member_record_size) {
        ByteReader reader(file.bytes(location, member_record_size));
        const auto kind = reader.read<std::uint32_t>();
        if (kind == 0) {
            break;
        }
        if (type.members.size() == Gr2Type::max_members) {
            throw FormatError("gr2: a structure with more members than the reader takes");
        }

        Gr2Member member;
        member.kind = static_cast<Gr2Kind>(kind);
        if (const auto name = file.pointer(location + 4)) {
            member.name = file.text(*name);
        }
        member.type = file.pointer(location + 8);
        reader.seek(12);
        member.count = std::max(reader.read<std::uint32_t>(), std::uint32_t{1});
        if (member.kind == Gr2Kind::Inline) {
            if (!member.type) {
                throw FormatError("gr2: a structure held in another without a description");
            }
            member.size = read_type(file, *member.type, depth + 1).size;
        } else {
            member.size = size_of(member.kind);
        }
        member.offset = static_cast<std::uint32_t>(size);
        size += std::uint64_t{member.size} * member.count;
        if (size > Gr2File::max_decompressed_size) {
            throw FormatError("gr2: a structure larger than the reader takes");
        }
        type.members.push_back(std::move(member));
    }
    type.size = static_cast<std::uint32_t>(size);
    return type;
}

template <typename T>
T read_at(const Gr2File& file, Location location) {
    return ByteReader(file.bytes(location, sizeof(T))).read<T>();
}

float half_to_float(std::uint16_t half) {
    const int exponent = (half >> 10) & 0x1F;
    const int mantissa = half & 0x3FF;
    float magnitude;
    if (exponent == 0) {
        magnitude = std::ldexp(static_cast<float>(mantissa), -24);
    } else if (exponent == 31) {
        magnitude = mantissa == 0 ? std::numeric_limits<float>::infinity() : std::numeric_limits<float>::quiet_NaN();
    } else {
        magnitude = std::ldexp(static_cast<float>(mantissa + 1024), exponent - 25);
    }
    return (half & 0x8000) != 0 ? -magnitude : magnitude;
}

Location element(const Gr2Object& object, const Gr2Member& member, std::size_t index) {
    if (index >= member.count) {
        throw FormatError("gr2: no such element in member " + member.name);
    }
    return object.location() + member.offset + index * member.size;
}

[[noreturn]] void wrong_kind(const Gr2Member& member, std::string_view wanted) {
    throw FormatError("gr2: member " + member.name + " is no " + std::string(wanted));
}

} // namespace

std::uint32_t Gr2File::stored_checksum(std::span<const std::byte> file) {
    return read_file_info(file).checksum;
}

std::uint32_t Gr2File::checksum(std::span<const std::byte> file) {
    const std::size_t start = magic_block_size + read_file_info(file).section_table;
    if (start > file.size()) {
        throw FormatError("gr2: no sections in the file");
    }
    std::uint32_t crc = 0xFFFFFFFF;
    for (const std::byte byte : file.subspan(start)) {
        crc = (crc >> 8) ^ crc32_table[(crc ^ std::to_integer<std::uint32_t>(byte)) & 0xFF];
    }
    return ~crc;
}

Gr2File Gr2File::parse(std::span<const std::byte> file) {
    const auto info = read_file_info(file);
    if (info.revision != known_revision) {
        throw FormatError("gr2: a revision of the format the reader does not know");
    }
    if (info.file_size != file.size()) {
        throw FormatError("gr2: the file is not as long as it says");
    }
    if (info.section_count > max_sections) {
        throw FormatError("gr2: more sections than the reader takes");
    }

    Gr2File gr2;
    gr2.tag = info.tag;
    gr2.root_type = info.root_type;
    gr2.root = info.root;
    gr2.sections.resize(info.section_count);
    gr2.pointers_.resize(info.section_count);

    ByteReader reader(file);
    std::size_t decompressed_size = 0;
    for (std::uint32_t index = 0; index < info.section_count; ++index) {
        reader.seek(magic_block_size + info.section_table + index * section_record_size);
        const auto compression = reader.read<std::uint32_t>();
        const auto offset = reader.read<std::uint32_t>();
        const auto compressed_size = reader.read<std::uint32_t>();
        gr2::SectionRuns runs;
        runs.size = reader.read<std::uint32_t>();
        auto& section = gr2.sections[index];
        section.alignment = reader.read<std::uint32_t>();
        runs.first_16bit = reader.read<std::uint32_t>();
        runs.first_8bit = reader.read<std::uint32_t>();
        const auto pointers_offset = reader.read<std::uint32_t>();
        const auto pointer_count = reader.read<std::uint32_t>();

        decompressed_size += runs.size;
        if (decompressed_size > max_decompressed_size) {
            throw FormatError("gr2: more data than the reader takes");
        }
        const auto compressed = reader.slice(offset, compressed_size);
        if (runs.size != 0) {
            switch (compression) {
            case 0: {
                const auto plain = reader.slice(offset, runs.size);
                section.data.assign(plain.begin(), plain.end());
                break;
            }
            case 1:
                section.data = gr2::decompress_oodle0(compressed, runs);
                break;
            case 2:
                section.data = gr2::decompress_oodle1(compressed, runs);
                break;
            default:
                throw FormatError("gr2: a section compressed in a way the reader does not know");
            }
        }
        section.compression = static_cast<Compression>(compression);

        ByteReader records(reader.slice(pointers_offset, std::size_t{pointer_count} * pointer_record_size));
        auto& pointers = gr2.pointers_[index];
        pointers.reserve(pointer_count);
        for (std::uint32_t i = 0; i < pointer_count; ++i) {
            Pointer pointer;
            pointer.from = records.read<std::uint32_t>();
            pointer.to.section = records.read<std::uint32_t>();
            pointer.to.offset = records.read<std::uint32_t>();
            pointers.push_back(pointer);
        }
        std::sort(pointers.begin(), pointers.end(), [](const Pointer& a, const Pointer& b) { return a.from < b.from; });
    }

    const auto inside = [&](Location location, std::size_t size) {
        return location.section < gr2.sections.size() &&
            location.offset <= gr2.sections[location.section].data.size() &&
               size <= gr2.sections[location.section].data.size() - location.offset;
    };
    for (std::uint32_t index = 0; index < info.section_count; ++index) {
        for (const auto& pointer : gr2.pointers_[index]) {
            if (!inside({index, pointer.from}, pointer_size) || !inside(pointer.to, 0)) {
                throw FormatError("gr2: a pointer outside the file's data");
            }
        }
    }
    if (!inside(gr2.root_type, 0) || !inside(gr2.root, 0)) {
        throw FormatError("gr2: no location for the file's own structure");
    }
    return gr2;
}

std::span<const std::byte> Gr2File::bytes(Location location, std::size_t size) const {
    if (location.section >= sections.size()) {
        throw FormatError("gr2: data in a section the file does not have");
    }
    const auto& data = sections[location.section].data;
    if (location.offset > data.size() || size > data.size() - location.offset) {
        throw FormatError("gr2: data outside its section");
    }
    return std::span(data).subspan(location.offset, size);
}

std::optional<Gr2File::Location> Gr2File::pointer(Location location) const {
    if (location.section >= pointers_.size()) {
        throw FormatError("gr2: data in a section the file does not have");
    }
    const auto& pointers = pointers_[location.section];
    const auto found = std::lower_bound(pointers.begin(), pointers.end(), location.offset,
                                        [](const Pointer& pointer, std::uint32_t from) { return pointer.from < from; });
    if (found == pointers.end() || found->from != location.offset) {
        return std::nullopt;
    }
    return found->to;
}

std::string Gr2File::text(Location location) const {
    const auto rest = bytes(location, 0).data();
    const auto& data = sections[location.section].data;
    const auto length = static_cast<std::size_t>(std::find(rest, data.data() + data.size(), std::byte{0}) - rest);
    if (length == data.size() - location.offset) {
        throw FormatError("gr2: text that does not end");
    }
    return {reinterpret_cast<const char*>(rest), length};
}

std::string_view name_of(Gr2Kind kind) {
    switch (kind) {
    case Gr2Kind::Inline:
        return "inline";
    case Gr2Kind::Reference:
        return "reference";
    case Gr2Kind::ReferenceToArray:
        return "reference to array";
    case Gr2Kind::ArrayOfReferences:
        return "array of references";
    case Gr2Kind::VariantReference:
        return "variant reference";
    case Gr2Kind::ReferenceToVariantArray:
        return "reference to variant array";
    case Gr2Kind::String:
        return "string";
    case Gr2Kind::Transform:
        return "transform";
    case Gr2Kind::Real32:
        return "real32";
    case Gr2Kind::Int8:
        return "int8";
    case Gr2Kind::UInt8:
        return "uint8";
    case Gr2Kind::BinormalInt8:
        return "binormal int8";
    case Gr2Kind::NormalUInt8:
        return "normal uint8";
    case Gr2Kind::Int16:
        return "int16";
    case Gr2Kind::UInt16:
        return "uint16";
    case Gr2Kind::BinormalInt16:
        return "binormal int16";
    case Gr2Kind::NormalUInt16:
        return "normal uint16";
    case Gr2Kind::Int32:
        return "int32";
    case Gr2Kind::UInt32:
        return "uint32";
    case Gr2Kind::Real16:
        return "real16";
    case Gr2Kind::EmptyReference:
        return "empty reference";
    }
    return "unknown";
}

bool is_number(Gr2Kind kind) {
    switch (kind) {
    case Gr2Kind::Real32:
    case Gr2Kind::Int8:
    case Gr2Kind::UInt8:
    case Gr2Kind::BinormalInt8:
    case Gr2Kind::NormalUInt8:
    case Gr2Kind::Int16:
    case Gr2Kind::UInt16:
    case Gr2Kind::BinormalInt16:
    case Gr2Kind::NormalUInt16:
    case Gr2Kind::Int32:
    case Gr2Kind::UInt32:
    case Gr2Kind::Real16:
        return true;
    default:
        return false;
    }
}

Gr2Type Gr2Type::read(const Gr2File& file, Gr2File::Location location) {
    return read_type(file, location, 0);
}

const Gr2Member* Gr2Type::find(std::string_view name) const {
    const auto found = std::find_if(members.begin(), members.end(), [&](const Gr2Member& m) { return m.name == name; });
    return found == members.end() ? nullptr : &*found;
}

Gr2Object::Gr2Object(const Gr2File& file, Gr2File::Location type, Gr2File::Location location)
    : Gr2Object(file, std::make_shared<const Gr2Type>(Gr2Type::read(file, type)), location) {}

Gr2Object::Gr2Object(const Gr2File& file, std::shared_ptr<const Gr2Type> type, Gr2File::Location location)
    : file_(&file), type_(std::move(type)), location_(location) {
    file.bytes(location, type_->size);
}

Gr2Object Gr2Object::root(const Gr2File& file) {
    return {file, file.root_type, file.root};
}

const Gr2Member& Gr2Object::member(std::string_view name) const {
    if (const auto* found = type_->find(name)) {
        return *found;
    }
    throw FormatError("gr2: no member " + std::string(name));
}

std::int64_t Gr2Object::integer(std::string_view name, std::size_t index) const {
    const auto& m = member(name);
    const auto at = element(*this, m, index);
    switch (m.kind) {
    case Gr2Kind::Int8:
    case Gr2Kind::BinormalInt8:
        return read_at<std::int8_t>(*file_, at);
    case Gr2Kind::UInt8:
    case Gr2Kind::NormalUInt8:
        return read_at<std::uint8_t>(*file_, at);
    case Gr2Kind::Int16:
    case Gr2Kind::BinormalInt16:
        return read_at<std::int16_t>(*file_, at);
    case Gr2Kind::UInt16:
    case Gr2Kind::NormalUInt16:
        return read_at<std::uint16_t>(*file_, at);
    case Gr2Kind::Int32:
        return read_at<std::int32_t>(*file_, at);
    case Gr2Kind::UInt32:
        return read_at<std::uint32_t>(*file_, at);
    default:
        wrong_kind(m, "integer");
    }
}

float Gr2Object::real(std::string_view name, std::size_t index) const {
    const auto& m = member(name);
    switch (m.kind) {
    case Gr2Kind::Real32:
        return read_at<float>(*file_, element(*this, m, index));
    case Gr2Kind::Real16:
        return half_to_float(read_at<std::uint16_t>(*file_, element(*this, m, index)));
    case Gr2Kind::BinormalInt8:
        return static_cast<float>(integer(name, index)) / 127.0f;
    case Gr2Kind::NormalUInt8:
        return static_cast<float>(integer(name, index)) / 255.0f;
    case Gr2Kind::BinormalInt16:
        return static_cast<float>(integer(name, index)) / 32767.0f;
    case Gr2Kind::NormalUInt16:
        return static_cast<float>(integer(name, index)) / 65535.0f;
    default:
        if (!is_number(m.kind)) {
            wrong_kind(m, "number");
        }
        return static_cast<float>(integer(name, index));
    }
}

std::string Gr2Object::text(std::string_view name) const {
    const auto& m = member(name);
    if (m.kind != Gr2Kind::String) {
        wrong_kind(m, "text");
    }
    const auto at = file_->pointer(element(*this, m, 0));
    return at ? file_->text(*at) : std::string();
}

Gr2Transform Gr2Object::transform(std::string_view name) const {
    const auto& m = member(name);
    if (m.kind != Gr2Kind::Transform) {
        wrong_kind(m, "transform");
    }
    ByteReader reader(file_->bytes(element(*this, m, 0), Gr2Transform::serialized_size));
    Gr2Transform transform;
    transform.flags = reader.read<std::uint32_t>();
    for (auto& value : transform.position) {
        value = reader.read<float>();
    }
    for (auto& value : transform.orientation) {
        value = reader.read<float>();
    }
    for (auto& value : transform.scale_shear) {
        value = reader.read<float>();
    }
    return transform;
}

Gr2Object Gr2Object::part(std::string_view name, std::size_t index) const {
    const auto& m = member(name);
    if (m.kind != Gr2Kind::Inline) {
        wrong_kind(m, "structure held in this one");
    }
    return {*file_, *m.type, element(*this, m, index)};
}

std::optional<Gr2Object> Gr2Object::target(std::string_view name) const {
    const auto& m = member(name);
    const auto at = element(*this, m, 0);
    std::optional<Location> type = m.type;
    std::optional<Location> to;
    if (m.kind == Gr2Kind::Reference) {
        to = file_->pointer(at);
    } else if (m.kind == Gr2Kind::VariantReference) {
        type = file_->pointer(at);
        to = file_->pointer(at + pointer_size);
    } else {
        wrong_kind(m, "reference");
    }
    if (!to) {
        return std::nullopt;
    }
    if (!type) {
        throw FormatError("gr2: member " + m.name + " leads to data without a description");
    }
    return Gr2Object(*file_, *type, *to);
}

Gr2Array Gr2Object::array(std::string_view name) const {
    const auto& m = member(name);
    auto at = element(*this, m, 0);
    std::optional<Location> type = m.type;
    if (m.kind == Gr2Kind::ReferenceToVariantArray) {
        type = file_->pointer(at);
        at = at + pointer_size;
    } else if (m.kind != Gr2Kind::ReferenceToArray && m.kind != Gr2Kind::ArrayOfReferences) {
        wrong_kind(m, "array");
    }
    const auto size = read_at<std::uint32_t>(*file_, at);
    const auto first = file_->pointer(at + 4);
    if (size != 0 && (!first || !type)) {
        throw FormatError("gr2: member " + m.name + " counts elements that are not there");
    }
    auto element_type = std::make_shared<const Gr2Type>(type ? Gr2Type::read(*file_, *type) : Gr2Type());
    return {*file_, std::move(element_type), size == 0 ? std::nullopt : first, size, m.kind == Gr2Kind::ArrayOfReferences};
}

Gr2Array::Gr2Array(const Gr2File& file, std::shared_ptr<const Gr2Type> type, std::optional<Gr2File::Location> location,
                   std::size_t size, bool of_references)
    : file_(&file), type_(std::move(type)), location_(location), size_(size), of_references_(of_references) {
    if (location_) {
        file.bytes(*location_, size_ * (of_references_ ? pointer_size : std::size_t{type_->size}));
    }
}

Gr2Object Gr2Array::operator[](std::size_t index) const {
    if (index >= size_) {
        throw FormatError("gr2: no such element in an array");
    }
    if (!of_references_) {
        return {*file_, type_, *location_ + index * type_->size};
    }
    const auto to = file_->pointer(*location_ + index * pointer_size);
    if (!to) {
        throw FormatError("gr2: an array with an element that is not there");
    }
    return {*file_, type_, *to};
}

} // namespace odl::formats
