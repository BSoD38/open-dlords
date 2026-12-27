#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace odl::assets {

// The files of an installed game, which are named without regard to case. A folder is listed once,
// when something in it is first asked for. Any thread may use it.
class Install {
public:
    // Told of what cannot be read and is gone without.
    using Report = std::function<void(const std::string& message)>;

    // Throws when there is no such folder.
    Install(std::filesystem::path directory, Report report);

    const std::filesystem::path& directory() const { return directory_; }
    // By the name of its executable.
    bool is_steam_release() const { return find("DLSteamEdition.exe").has_value(); }

    // A file or a folder, by its path from the game's folder with a `/` between its parts. An
    // empty path is the game's folder.
    std::optional<std::filesystem::path> find(std::string_view path) const;
    // Throws when there is no such file.
    std::vector<std::byte> read(std::string_view path) const;
    // The files of a folder with names that end so, in the order of their names in lower case.
    std::vector<std::filesystem::path> files_in(std::string_view folder, std::string_view ending) const;

    void report(const std::string& message) const { report_(message); }

private:
    // By name in lower case.
    using Folder = std::map<std::string, std::filesystem::path, std::less<>>;

    const Folder& folder(const std::filesystem::path& path) const;

    std::filesystem::path directory_;
    Report report_;
    mutable std::mutex mutex_;
    mutable std::map<std::filesystem::path, Folder> folders_;
};

} // namespace odl::assets
