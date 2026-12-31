#include "engine/assets/sound_library.h"

#include "engine/assets/read_all.h"
#include "engine/formats/io.h"
#include "engine/formats/sound_table.h"

#include <cstddef>
#include <exception>
#include <filesystem>
#include <set>
#include <string>

namespace odl::assets {

SoundLibrary::SoundLibrary(const Install& install) {
    formats::SoundTable table;
    try {
        table = formats::SoundTable::parse(install.read("MONSOUND.DAT"));
    } catch (const std::exception& error) {
        install.report(std::string("the game has no sound effects: ") + error.what());
        return;
    }
    const auto file_of = [&](const formats::SoundTable::Entry& entry) { return install.find("sounds/" + entry.file); };
    std::set<std::filesystem::path> files;
    for (const auto& entry : table.entries) {
        if (const auto file = file_of(entry)) {
            files.insert(*file);
        }
    }
    const auto decoded = read_all<audio::Sound>(
        files, [](const std::filesystem::path& file) { return audio::decode(formats::read_file(file)); });
    sounds_.resize(table.entries.size());
    for (std::size_t number = 0; number < sounds_.size(); ++number) {
        const auto& entry = table.entries[number];
        if (entry.file.empty()) {
            continue;
        }
        const auto file = file_of(entry);
        const auto found = file ? decoded.find(*file) : decoded.end();
        if (found == decoded.end()) {
            install.report("sound " + std::to_string(number) + " cannot be read: sounds/" + entry.file);
            continue;
        }
        sounds_[number] = {found->second.samples, entry.rate};
    }
}

const audio::Sound* SoundLibrary::find(std::int32_t number) const {
    const auto at = static_cast<std::size_t>(number);
    return number >= 0 && at < sounds_.size() && !sounds_[at].samples.empty() ? &sounds_[at] : nullptr;
}

} // namespace odl::assets
