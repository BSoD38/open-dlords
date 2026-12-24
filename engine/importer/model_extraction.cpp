#include "engine/importer/model_extraction.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/code_search.h"
#include "engine/importer/x86_decode.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace odl::importer {

using data::Model;
using data::ModelTable;
using formats::ByteReader;
using formats::FormatError;

namespace {

// What a loader says when a number is past the room the game has for models.
constexpr std::string_view out_of_room_message = "DAKGRANNY_MAX_PROPMODELS EXCEEDED";
constexpr std::string_view item_out_of_room_message = "DAKGRANNY_MAX_ITEMMODELS EXCEEDED";
constexpr std::uint32_t farthest_message_from_entry = 0x40;
constexpr std::uint32_t farthest_bound_from_call = 0x200;
constexpr std::uint64_t step_limit = 10'000;
constexpr std::uint32_t animation_numbers = 0x100;
// The loader takes a scale and two settings on the stack.
constexpr std::uint32_t loader_stack_bytes = 12;

// The one layout of a record that the importer knows, the same in both releases. A model of
// an item has a name and a scale and nothing after them.
constexpr std::uint32_t record_size = 100;
constexpr std::uint32_t item_record_size = 84;
constexpr std::size_t name_size = 0x50;
constexpr std::size_t scale_offset = 0x50;
constexpr std::uint32_t light_offset = 0x54;

std::optional<std::string> text_at(const X86Machine& machine, std::uint32_t address) {
    std::string text;
    try {
        for (;; ++address) {
            const auto c = static_cast<char>(machine.read(address, 1).front());
            if (c == '\0') {
                return text;
            }
            if (text.size() == ModelTable::max_file_length) {
                return std::nullopt;
            }
            text.push_back(c);
        }
    } catch (const FormatError&) {
        return std::nullopt;
    }
}

// Runs a routine as the game's model loader and notes what it hands to the routines it
// calls: the model's file and its animations to one, the sprite kinds of its leaves to
// another.
class Loader {
public:
    struct Load {
        // Whether the routine handed on a file for the model.
        bool happened = false;
        bool out_of_room = false;
        Model model;
    };

    Loader(const PeImage& image, std::uint32_t entry, std::uint32_t message)
        : image_(image), entry_(entry), message_(message) {}

    std::uint32_t entry() const { return entry_; }

    Load load(std::uint32_t number) {
        Load load;
        std::optional<std::uint32_t> file_routine;
        try {
            X86Machine machine(image_);
            machine.replace_calls([&](X86Machine& m, std::uint32_t target) {
                const auto stack = m.reg(X86Machine::ESP);
                const auto release = stack_release_of(target);
                const auto done = [&] {
                    m.set_reg(X86Machine::ESP, stack + release);
                    return true;
                };
                if (release == 4 && (!file_routine || target == *file_routine)) {
                    // The file routine takes what it keeps the model in, a number and a
                    // name: 0 and the name at the start of the model for the model's own
                    // file, then each animation's.
                    const auto name = text_at(m, m.read_u32(stack));
                    const auto animation = m.reg(X86Machine::EDX);
                    const bool own = !file_routine && animation == 0 && m.read_u32(stack) == m.reg(X86Machine::ECX);
                    if (name && own) {
                        file_routine = target;
                        load.model.file = *name;
                        // Past the table's end the loader would go on with whatever lies there.
                        if (!name->empty()) {
                            return done();
                        }
                    } else if (name && file_routine && animation < animation_numbers) {
                        load.model.animations.push_back({static_cast<std::uint8_t>(animation), *name});
                        return done();
                    }
                } else if (release == 8 && file_routine && !load.model.leaves) {
                    // The leaf routine takes a sprite kind, a second one or 0, and a scale.
                    const auto kind = m.reg(X86Machine::EDX);
                    const auto second = m.read_u32(stack);
                    if (kind != 0 && kind <= 0xFFFF && second <= 0xFFFF) {
                        load.model.leaves = static_cast<std::uint16_t>(kind);
                        if (second != 0) {
                            load.model.second_leaves = static_cast<std::uint16_t>(second);
                        }
                        return done();
                    }
                } else if (release == 0 && !file_routine) {
                    // Before it loads anything the loader only clears memory, or complains.
                    load.out_of_room = m.reg(X86Machine::ECX) == message_;
                    if (!load.out_of_room) {
                        return true;
                    }
                }
                // Anything else is the loader going on to make an object.
                m.stop();
                return true;
            });
            machine.set_reg(X86Machine::ECX, number);
            machine.set_reg(X86Machine::ESP, machine.reg(X86Machine::ESP) - loader_stack_bytes);
            machine.call(entry_, step_limit);
        } catch (const FormatError&) {
            return {};
        }
        load.happened = file_routine.has_value();
        return load;
    }

private:
    std::uint32_t stack_release_of(std::uint32_t target) {
        auto found = stack_releases_.find(target);
        if (found == stack_releases_.end()) {
            found = stack_releases_.emplace(target, x86_read_routine(image_, target).stack_release).first;
        }
        return found->second;
    }

    const PeImage& image_;
    std::uint32_t entry_;
    std::uint32_t message_;
    std::unordered_map<std::uint32_t, std::uint32_t> stack_releases_;
};

// `what` starts what a failure says.
std::vector<Model> models_loaded_by(Loader& loader, const std::string& what) {
    std::vector<Model> models;
    for (std::uint32_t number = 0;; ++number) {
        const auto load = loader.load(number);
        if (load.out_of_room || (number > 0 && load.happened && load.model.file.empty())) {
            return models;
        }
        if (!load.happened || !ModelTable::valid_model(load.model) || models.size() == ModelTable::max_models) {
            throw FormatError(what + ": a model the importer cannot make sense of");
        }
        models.push_back(load.model);
    }
}

// Whether a routine that calls the loader compares a number with `count` shortly before.
bool callers_stop_at(const PeImage& image, std::uint32_t loader, std::size_t count) {
    for (const auto& section : image.sections()) {
        if (!section.executable) {
            continue;
        }
        const auto bounds = mentions_of(image, section, static_cast<std::uint32_t>(count));
        for (const auto call : calls_to(image, section, loader)) {
            if (std::any_of(bounds.begin(), bounds.end(), [call](std::uint32_t bound) {
                    return bound < call && call - bound <= farthest_bound_from_call;
                })) {
                return true;
            }
        }
    }
    return false;
}

bool names_lie_at(const X86Machine& memory, std::uint32_t table, std::uint32_t size_of_record,
                  const std::vector<Model>& models) {
    try {
        for (std::size_t number = 0; number < models.size(); ++number) {
            const auto name = memory.read(table + static_cast<std::uint32_t>(number) * size_of_record, name_size);
            const auto& file = models[number].file;
            const bool same = std::equal(file.begin(), file.end(), name.begin(),
                                         [](char c, std::byte b) { return static_cast<std::byte>(c) == b; }) &&
                              std::all_of(name.begin() + static_cast<std::ptrdiff_t>(file.size()), name.end(),
                                          [](std::byte b) { return b == std::byte{0}; });
            if (!same) {
                return false;
            }
        }
        return true;
    } catch (const FormatError&) {
        return false;
    }
}

// The loader copies a name before it hands it on, so the names it hands on do not say
// where the table lies.
std::uint32_t table_holding(const PeImage& image, std::uint32_t size_of_record, const std::vector<Model>& models,
                            const std::string& what) {
    const X86Machine memory(image);
    for (const auto first_name : find_text(image, models[1].file)) {
        if (names_lie_at(memory, first_name - size_of_record, size_of_record, models)) {
            return first_name - size_of_record;
        }
    }
    throw FormatError(what + ": the names do not lie in a table the importer knows");
}

void read_numbers(const PeImage& image, std::vector<Model>& models) {
    const auto table = table_holding(image, record_size, models, "models");
    // The game reads a model's scale and its three light factors straight from the table, each by
    // the field's address in record 0 and the model's offset.
    if (!code_mentions(image, table + scale_offset)) {
        throw FormatError("models: the game reads a model's scale in a way the importer does not know");
    }
    for (std::uint32_t factor = 0; factor < 3; ++factor) {
        if (!code_mentions(image, table + light_offset + factor * 4)) {
            throw FormatError("models: the game reads a model's light factors in a way the importer does not know");
        }
    }
    const X86Machine memory(image);
    for (std::size_t number = 0; number < models.size(); ++number) {
        const auto record = memory.read(table + static_cast<std::uint32_t>(number) * record_size, record_size);
        ByteReader reader(record);
        reader.seek(scale_offset);
        models[number].scale = reader.read<float>();
        models[number].light.lit = reader.read<float>();
        models[number].light.highlight = reader.read<float>();
        models[number].light.ambient = reader.read<float>();
        if (!ModelTable::valid_model(models[number])) {
            throw FormatError("models: a model the importer cannot make sense of");
        }
    }
}

ModelTable table_loaded_by(const PeImage& image, Loader& loader) {
    ModelTable table;
    table.models = models_loaded_by(loader, "models");
    if (!callers_stop_at(image, loader.entry(), table.models.size())) {
        throw FormatError("models: the table ends where the game does not stop taking model numbers");
    }
    read_numbers(image, table.models);
    return table;
}

// The routine that says `said` close to where it starts and hands on a file for number 1.
std::optional<Loader> loader_saying(const PeImage& image, std::string_view said) {
    for (const auto message : find_text(image, said)) {
        for (const auto& section : image.sections()) {
            if (!section.executable) {
                continue;
            }
            for (const auto mention : mentions_of(image, section, message)) {
                for (const auto entry : call_targets_up_to(image, section, mention)) {
                    if (mention - entry > farthest_message_from_entry) {
                        break;
                    }
                    Loader loader(image, entry, message);
                    if (const auto first = loader.load(1); first.happened && !first.model.file.empty()) {
                        return loader;
                    }
                }
            }
        }
    }
    return std::nullopt;
}

} // namespace

ModelTable extract_models(const PeImage& image) {
    if (auto loader = loader_saying(image, out_of_room_message)) {
        return table_loaded_by(image, *loader);
    }
    throw FormatError("models: no routine in the executable loads a model by its number");
}

data::ItemModelTable extract_item_models(const PeImage& image) {
    auto loader = loader_saying(image, item_out_of_room_message);
    if (!loader) {
        throw FormatError("item models: no routine in the executable loads the model of an item by its number");
    }
    const auto loaded = models_loaded_by(*loader, "item models");
    if (!callers_stop_at(image, loader->entry(), loaded.size())) {
        throw FormatError("item models: the table ends where the game does not stop taking model numbers");
    }
    // The loader is handed a model's scale, which its callers read from the table by the field's
    // address in record 0 and the model's offset.
    const auto table = table_holding(image, item_record_size, loaded, "item models");
    if (!code_mentions(image, table + scale_offset)) {
        throw FormatError("item models: the game reads a model's scale in a way the importer does not know");
    }
    const X86Machine memory(image);
    data::ItemModelTable models;
    for (std::size_t number = 0; number < loaded.size(); ++number) {
        const auto record =
            memory.read(table + static_cast<std::uint32_t>(number) * item_record_size, item_record_size);
        ByteReader reader(record);
        reader.seek(scale_offset);
        models.models.push_back({loaded[number].file, reader.read<float>()});
        if (!data::ItemModelTable::valid_model(models.models.back())) {
            throw FormatError("item models: a model the importer cannot make sense of");
        }
    }
    return models;
}

} // namespace odl::importer
