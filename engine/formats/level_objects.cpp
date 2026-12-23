#include "engine/formats/level_objects.h"

#include "engine/formats/level_reading.h"

namespace odl::formats {

namespace {

constexpr std::size_t record_size = 64;

std::uint16_t read_number(ByteReader& reader) {
    unsigned number = 0;
    for (int i = 0; i < 3; ++i) {
        const auto digit = reader.read<std::uint8_t>();
        if (digit < '0' || digit > '9') {
            throw FormatError("level objects: object number is not three digits");
        }
        number = number * 10 + (digit - '0');
    }
    return static_cast<std::uint16_t>(number);
}

} // namespace

LevelObjects LevelObjects::parse(std::span<const std::byte> data) {
    ByteReader reader(data);
    // The first record only holds the record count, itself included.
    const auto count = reader.read<std::uint32_t>();
    if (count == 0 || data.size() != std::size_t{count} * record_size) {
        throw FormatError("level objects: record count does not match the file size");
    }

    LevelObjects result;
    result.objects.reserve(count - 1);
    for (std::uint32_t i = 1; i < count; ++i) {
        reader.seek(std::size_t{i} * record_size);
        Object object;
        object.kind = static_cast<Kind>(reader.read<std::uint8_t>());
        object.number = read_number(reader);
        object.position = read_vec3(reader);
        object.angles = read_vec3(reader);
        reader.read<std::uint32_t>();
        for (auto& option : object.options) {
            option = reader.read<std::uint8_t>();
        }
        result.objects.push_back(object);
    }
    return result;
}

} // namespace odl::formats
