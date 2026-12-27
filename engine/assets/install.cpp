#include "engine/assets/install.h"

#include "engine/formats/io.h"
#include "engine/formats/text.h"

#include <stdexcept>
#include <utility>

namespace fs = std::filesystem;

namespace odl::assets {

Install::Install(fs::path directory, Report report) : directory_(std::move(directory)), report_(std::move(report)) {
    if (!fs::is_directory(directory_)) {
        throw std::runtime_error("no folder of a game at " + formats::text_of(directory_));
    }
}

const Install::Folder& Install::folder(const fs::path& path) const {
    const std::scoped_lock lock(mutex_);
    if (const auto known = folders_.find(path); known != folders_.end()) {
        return known->second;
    }
    Folder names;
    if (fs::is_directory(path)) {
        for (const auto& entry : fs::directory_iterator(path)) {
            names.emplace(formats::lower(formats::text_of(entry.path().filename())), entry.path());
        }
    }
    return folders_.emplace(path, std::move(names)).first->second;
}

std::optional<fs::path> Install::find(std::string_view path) const {
    auto found = directory_;
    while (!path.empty()) {
        const auto end = path.find('/');
        const auto& names = folder(found);
        const auto entry = names.find(formats::lower(path.substr(0, end)));
        if (entry == names.end() || end + 1 == path.size()) {
            return std::nullopt;
        }
        found = entry->second;
        path = end == std::string_view::npos ? std::string_view() : path.substr(end + 1);
    }
    return found;
}

std::vector<std::byte> Install::read(std::string_view path) const {
    const auto file = find(path);
    if (!file) {
        throw std::runtime_error("no " + std::string(path) + " in " + formats::text_of(directory_));
    }
    return formats::read_file(*file);
}

std::vector<fs::path> Install::files_in(std::string_view folder_name, std::string_view ending) const {
    std::vector<fs::path> files;
    if (const auto path = find(folder_name)) {
        for (const auto& [name, file] : folder(*path)) {
            if (name.ends_with(formats::lower(ending)) && fs::is_regular_file(file)) {
                files.push_back(file);
            }
        }
    }
    return files;
}

} // namespace odl::assets
