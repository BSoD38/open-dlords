#include "engine/data/save_files.h"

#include "engine/data/character_id.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/io.h"
#include "engine/formats/text.h"

#include <algorithm>
#include <exception>
#include <fstream>
#include <iterator>
#include <span>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace odl::data {

namespace {

constexpr std::string_view autosave_name = "autosave";

std::string stem_of(const SaveSlot& slot) {
    switch (slot.kind) {
    case SaveSlot::Kind::Quick: return "quick";
    case SaveSlot::Kind::Autosave: return std::string(autosave_name);
    case SaveSlot::Kind::Numbered: break;
    }
    return std::to_string(slot.number);
}

std::filesystem::path file_of(const std::filesystem::path& folder, const SaveSlot& slot, const char* extension) {
    if (!is_character_id(slot.character_id)) {
        throw std::invalid_argument("saved game: the id of its character is no UUID");
    }
    return folder / slot.character_id / (stem_of(slot) + extension);
}

std::filesystem::path screenshot_file(const std::filesystem::path& folder, const SaveSlot& slot) {
    return file_of(folder, slot, ".bmp");
}

std::optional<SaveSlot> slot_of(std::string_view character_id, const std::filesystem::path& file) {
    SaveSlot slot{std::string(character_id)};
    const auto name = formats::text_of(file.stem());
    if (const auto number = formats::number_from<std::uint32_t>(name)) {
        slot.kind = SaveSlot::Kind::Numbered;
        slot.number = *number;
    } else if (name == autosave_name) {
        slot.kind = SaveSlot::Kind::Autosave;
    }
    // A number in another form, such as 07, is no slot.
    return save_file({}, slot).filename() == file.filename() ? std::optional(slot) : std::nullopt;
}

// The engine writes the segments last. They are nearly all of a file, and a summary needs nothing of them.
std::string without_segments(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    std::string json;
    for (std::string line; std::getline(stream, line) && !line.starts_with(R"(  "segments":)");) {
        json += line;
    }
    if (json.ends_with(',')) {
        json.back() = '}';
    }
    return json;
}

Save read_without_segments(const std::filesystem::path& file) {
    try {
        const auto json = without_segments(file);
        return Save::parse(std::as_bytes(std::span(json)));
    } catch (const formats::FormatError&) {
        // Another program may have written the file in another order.
        return Save::parse(formats::read_file(file));
    }
}

std::chrono::sys_seconds written_at(const std::filesystem::path& file) {
    // Not every standard library converts the clock of its files to that of the system.
    const auto age = std::filesystem::file_time_type::clock::now() - std::filesystem::last_write_time(file);
    return std::chrono::round<std::chrono::seconds>(std::chrono::system_clock::now() - age);
}

SaveSummary summary_of(const std::filesystem::path& file, const SaveSlot& slot) {
    auto save = read_without_segments(file);
    SaveSummary summary{slot, std::move(save.name), save.saved_at, save.day, save.hour, save.segment, {}};
    if (summary.saved_at == std::chrono::sys_seconds()) {
        summary.saved_at = written_at(file);
    }
    for (auto& player : save.players) {
        if (!player.character) {
            throw formats::FormatError("saved game: a player has no character");
        }
        summary.players.push_back({std::move(player.character->name), player.character->level});
    }
    return summary;
}

void sort_newest_first(std::vector<SaveSummary>& saves) {
    std::ranges::sort(saves, std::ranges::greater(), &SaveSummary::saved_at);
}

} // namespace

std::filesystem::path save_file(const std::filesystem::path& folder, const SaveSlot& slot) {
    return file_of(folder, slot, ".json");
}

std::vector<SaveSummary> saves_of(const std::filesystem::path& folder, std::string_view character_id,
                                  const ReportDamagedSave& report) {
    std::vector<SaveSummary> saves;
    if (!is_character_id(character_id)) {
        return saves;
    }
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(folder / character_id, error)) {
        const auto slot = slot_of(character_id, entry.path());
        if (!slot || !entry.is_regular_file(error)) {
            continue;
        }
        try {
            saves.push_back(summary_of(entry.path(), *slot));
        } catch (const std::exception& damage) {
            report(formats::text_of(entry.path()) + ": " + damage.what());
        }
    }
    sort_newest_first(saves);
    return saves;
}

std::vector<SaveSummary> saves_in(const std::filesystem::path& folder, const ReportDamagedSave& report) {
    std::vector<SaveSummary> saves;
    std::error_code error;
    for (const auto& character : std::filesystem::directory_iterator(folder, error)) {
        std::ranges::move(saves_of(folder, formats::text_of(character.path().filename()), report),
                          std::back_inserter(saves));
    }
    sort_newest_first(saves);
    return saves;
}

bool has_save(const std::filesystem::path& folder, const SaveSlot& slot) {
    std::error_code error;
    return is_character_id(slot.character_id) && (std::filesystem::exists(save_file(folder, slot), error) || error);
}

SaveSlot next_slot(const std::filesystem::path& folder, std::string_view character_id) {
    SaveSlot next{std::string(character_id), SaveSlot::Kind::Numbered};
    std::error_code error;
    using Entries = std::filesystem::directory_iterator;
    for (Entries character(folder, error); character != Entries(); character.increment(error)) {
        const auto id = formats::text_of(character->path().filename());
        if (!is_character_id(id)) {
            continue;
        }
        for (Entries file(character->path(), error); file != Entries(); file.increment(error)) {
            if (const auto slot = slot_of(id, file->path())) {
                next.number = std::max(next.number, slot->number);
            }
        }
    }
    do {
        ++next.number;
    } while (has_save(folder, next));
    return next;
}

std::optional<formats::Image> screenshot_of(const std::filesystem::path& folder, const SaveSlot& slot) {
    const auto file = screenshot_file(folder, slot);
    try {
        return formats::read_bmp(formats::read_file(file));
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

void write_save(const std::filesystem::path& folder, const SaveSlot& slot, Save save,
                const std::optional<formats::Image>& screenshot) {
    save.saved_at = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    const auto json = save.serialize();
    const auto file = save_file(folder, slot);
    std::filesystem::create_directories(file.parent_path());
    formats::replace_file(file, std::as_bytes(std::span(json)));
    const auto picture = screenshot_file(folder, slot);
    std::error_code error;
    std::filesystem::remove(picture, error);
    if (!screenshot) {
        return;
    }
    try {
        formats::replace_file(picture, formats::encode_bmp(*screenshot));
    } catch (const std::exception&) {
        // The game itself is saved by now, so this is no failure to save.
    }
}

void delete_save(const std::filesystem::path& folder, const SaveSlot& slot) {
    std::filesystem::remove(save_file(folder, slot));
    std::error_code error;
    std::filesystem::remove(screenshot_file(folder, slot), error);
}

} // namespace odl::data
