#include "engine/formats/sound_table.h"

#include "engine/formats/byte_reader.h"

#include <cstdint>
#include <limits>
#include <optional>
#include <sstream>

namespace odl::formats {

SoundTable SoundTable::parse(std::span<const std::byte> file) {
    std::istringstream lines(std::string(reinterpret_cast<const char*>(file.data()), file.size()));
    SoundTable table;
    std::optional<std::int64_t> count;
    for (std::string line; std::getline(lines, line);) {
        std::istringstream fields(line.substr(0, line.find('*')));
        std::int64_t number = 0;
        if ((fields >> std::ws).eof()) {
            continue;
        }
        if (!(fields >> number)) {
            throw FormatError("a line of the sound table without a number: " + line);
        }
        if (!count) {
            if (number < 0 || number > std::numeric_limits<std::uint16_t>::max()) {
                throw FormatError("a sound table for " + std::to_string(number) + " sounds");
            }
            count = number;
            table.entries.resize(static_cast<std::size_t>(number));
            continue;
        }
        if (number == -1) {
            break;
        }
        std::string skipped;
        Entry entry;
        char comma = 0;
        std::getline(fields, skipped, '"');
        std::getline(fields, entry.file, '"');
        fields >> comma >> entry.rate;
        if (number < 0 || number >= *count || !fields || entry.rate == 0) {
            throw FormatError("a line of the sound table that cannot be read: " + line);
        }
        table.entries[static_cast<std::size_t>(number)] = std::move(entry);
    }
    return table;
}

} // namespace odl::formats
