#include "engine/importer/attachment_extraction.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/body_extraction.h"
#include "engine/importer/code.h"
#include "engine/importer/code_search.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <array>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace odl::importer {

using data::AttachmentTable;
using formats::FormatError;

namespace {

constexpr std::string_view first_socket = "HandRBase";
constexpr std::string_view attach_message = "DAK: INVALID ATTACHITEM RECORD FOR OBJECT: %d";
constexpr std::uint64_t step_limit = 100'000;
constexpr std::uint32_t page_size = 4096;
// The routine that dresses a creature has at least this many call sites of the attach routine.
constexpr std::size_t min_dresser_attachments = 4;
// Two consecutive monster creature numbers, one odd and one even.
constexpr std::uint32_t odd_creature = 9;
constexpr std::uint32_t even_creature = 10;
// Numbers that none of the game's tables holds; the first fits the 16 bits a creature keeps
// its body type in.
constexpr std::uint32_t other_body_type = 0x7FF0;
constexpr std::uint32_t no_model = 0x7FF1;
constexpr std::uint32_t untouched = 0x7FF2;
constexpr std::uint32_t none = 0xFFFFFFFF;
// The routine that picks a body type's hair takes three more arguments on the stack.
constexpr std::uint32_t hair_stack_bytes = 12;
// The routines that pick a model for a player character take its sex on the stack.
constexpr std::uint32_t sex_stack_bytes = 4;
// The fake object address that the stubs return for every callee of the routine that makes a creature's
// object.
constexpr std::uint32_t object_address = 0x60000000;
constexpr std::uint32_t made_size = 0x4000;
constexpr std::size_t max_pages_missed = 64;
// Larger than the stride of any of the game's model tables.
constexpr std::uint32_t widest_record = 64;

struct NotAsExpected {};

// The game indexes a table of socket bone names without a bounds check, so the table ends where the run of
// consecutive names ends.
std::vector<std::string> sockets_of(const PeImage& image) {
    const X86Machine memory(image);
    std::vector<std::string> longest;
    for (const auto name : find_text(image, first_socket)) {
        for (const auto& section : image.sections()) {
            if (section.executable) {
                continue;
            }
            for (const auto first : mentions_of(image, section, name)) {
                std::vector<std::string> sockets;
                for (std::uint32_t entry = first; sockets.size() < AttachmentTable::max_sockets; entry += 4) {
                    const auto socket = memory.pointed_text(entry, AttachmentTable::max_socket_name);
                    if (!socket || !AttachmentTable::valid_socket(*socket)) {
                        break;
                    }
                    sockets.push_back(*socket);
                }
                if (sockets.size() > longest.size()) {
                    longest = std::move(sockets);
                }
            }
        }
    }
    if (longest.size() < 2) {
        throw FormatError("attachments: no table in the executable names the bones that objects are attached to");
    }
    return longest;
}

struct Run {
    std::uint32_t result = 0;
    // The addresses it loaded from outside the stack, in order.
    std::vector<std::uint32_t> loads;
};

// Runs a routine that takes two arguments in registers and must call nothing. Passes on what the machine
// throws, and throws NotAsExpected if the routine calls another.
Run run(const PeImage& image, std::uint32_t entry, std::uint32_t first, std::uint32_t second,
        const std::function<void(X86Machine&)>& prepare = {}) {
    X86Machine machine(image);
    if (prepare) {
        prepare(machine);
    }
    Run done;
    bool called = false;
    machine.replace_calls([&called](X86Machine& m, std::uint32_t) {
        called = true;
        m.stop();
        return true;
    });
    machine.watch_loads([&done](std::uint32_t address) { done.loads.push_back(address); });
    machine.set_reg(X86Machine::ECX, first);
    machine.set_reg(X86Machine::EDX, second);
    machine.set_reg(X86Machine::EAX, untouched);
    machine.call(entry, step_limit);
    if (called) {
        throw NotAsExpected{};
    }
    done.result = machine.reg(X86Machine::EAX);
    return done;
}

// Returns nothing if the routine does not behave as `run` expects, or reads unmapped memory.
std::optional<Run> run_image_routine(const PeImage& image, std::uint32_t entry, std::uint32_t first,
                                     std::uint32_t second, const std::function<void(X86Machine&)>& prepare = {}) {
    try {
        return run(image, entry, first, second, prepare);
    } catch (const FormatError&) {
        return std::nullopt;
    } catch (const NotAsExpected&) {
        return std::nullopt;
    }
}

std::vector<std::uint32_t> body_types_and_end(std::size_t body_type_count) {
    std::vector<std::uint32_t> body_types(body_type_count + 1);
    for (std::size_t i = 0; i < body_type_count; ++i) {
        body_types[i] = static_cast<std::uint32_t>(i);
    }
    body_types.back() = other_body_type;
    return body_types;
}

struct Shoulders {
    std::uint8_t left = 0;
    std::uint8_t right = 0;
};

// What a routine that picks the socket of a shoulder returns for each body type: the left one's when
// its second argument is 0, the right one's when it is 1.
std::optional<std::vector<Shoulders>> find_shoulder_picks(const PeImage& image, std::uint32_t entry,
                                                          const std::vector<std::uint32_t>& body_types,
                                                          std::size_t socket_count) {
    std::vector<Shoulders> picked;
    for (const auto body_type : body_types) {
        const auto left = run_image_routine(image, entry, body_type, 0);
        const auto right = run_image_routine(image, entry, body_type, 1);
        if (!left || !right || left->result >= socket_count || right->result >= socket_count ||
            left->result == right->result) {
            return std::nullopt;
        }
        picked.push_back({static_cast<std::uint8_t>(left->result), static_cast<std::uint8_t>(right->result)});
    }
    return picked;
}

// What a routine that picks the socket of a shield returns for each body type: -1 for a body type that has
// none. It is passed a creature, whose body type is its first load from the game's memory.
std::optional<std::vector<std::optional<std::uint8_t>>> find_shield_picks(const PeImage& image, std::uint32_t entry,
                                                                          const std::vector<std::uint32_t>& body_types,
                                                                          std::size_t socket_count) {
    std::uint32_t body_type_at = 0;
    try {
        const auto loads = run(image, entry, odd_creature, untouched).loads;
        if (loads.empty()) {
            return std::nullopt;
        }
        body_type_at = loads.front();
    } catch (const X86MissingMemory& missing) {
        body_type_at = missing.address;
    } catch (const FormatError&) {
        return std::nullopt;
    } catch (const NotAsExpected&) {
        return std::nullopt;
    }
    std::vector<std::optional<std::uint8_t>> picked;
    for (const auto body_type : body_types) {
        const auto socket = run_image_routine(image, entry, odd_creature, untouched, [&](X86Machine& machine) {
            if (image.section_at(body_type_at) == nullptr) {
                machine.map(body_type_at, 4);
            }
            machine.write_u32(body_type_at, body_type);
        });
        if (!socket || (socket->result >= socket_count && socket->result != none)) {
            return std::nullopt;
        }
        picked.push_back(socket->result == none ? std::nullopt
                                                : std::optional(static_cast<std::uint8_t>(socket->result)));
    }
    const bool all_alike = std::adjacent_find(picked.begin(), picked.end(), std::not_equal_to<>()) == picked.end();
    return all_alike ? std::nullopt : std::optional(picked);
}

using Hair = AttachmentTable::Hair;

// The hair that a routine picks for a body type, as an item for each kind of helm. Its three stack arguments are
// the chosen look of a player character.
std::optional<Hair> hair_picked_by(const PeImage& image, std::uint32_t entry, std::uint32_t body_type,
                                   data::Look look) {
    const auto picked = [look](X86Machine& machine) {
        const auto stack = machine.reg(X86Machine::ESP) - hair_stack_bytes;
        machine.set_reg(X86Machine::ESP, stack);
        machine.write_u32(stack, look.skin);
        machine.write_u32(stack + 4, look.hair_style);
        machine.write_u32(stack + 8, look.hair_colour);
    };
    Hair hair{};
    for (std::uint32_t helm = 0; helm < hair.size(); ++helm) {
        const auto item = run_image_routine(image, entry, body_type, helm, picked);
        if (!item || item->result > 0xFFFF) {
            return std::nullopt;
        }
        hair[helm] = static_cast<std::uint16_t>(item->result);
    }
    return hair;
}

// The same for each body type, for a creature with no chosen look. Returns nothing if the routine gives hair to
// a body type that the game does not know.
std::optional<std::vector<Hair>> hair_picked_by(const PeImage& image, std::uint32_t entry,
                                                const std::vector<std::uint32_t>& body_types) {
    std::vector<Hair> picked;
    for (const auto body_type : body_types) {
        const auto hair = hair_picked_by(image, entry, body_type, data::Look{});
        if (!hair) {
            return std::nullopt;
        }
        picked.push_back(*hair);
    }
    const bool all_alike = std::adjacent_find(picked.begin(), picked.end(), std::not_equal_to<>()) == picked.end();
    return all_alike || picked.back() != Hair{} ? std::nullopt : std::optional(picked);
}

// The body types for which some look gives different hair than no chosen look.
std::vector<AttachmentTable::PickedHair> find_look_hair(const PeImage& image, std::uint32_t picker,
                                                        const std::vector<Hair>& unpicked) {
    std::vector<AttachmentTable::PickedHair> picked;
    // The last is the body type past the table.
    for (std::size_t body_type = 0; body_type + 1 < unpicked.size(); ++body_type) {
        AttachmentTable::PickedHair body_type_hair{static_cast<std::int32_t>(body_type), {}};
        bool differs = false;
        for (std::size_t number = 0; number < data::Look::count; ++number) {
            const auto hair =
                hair_picked_by(image, picker, static_cast<std::uint32_t>(body_type), data::Look::numbered(number));
            if (!hair) {
                throw FormatError("attachments: a look with hair that is no item");
            }
            body_type_hair.hair_by_look[number] = *hair;
            differs = differs || *hair != unpicked[body_type];
        }
        if (differs) {
            picked.push_back(body_type_hair);
        }
    }
    return picked;
}

// The result of the only candidate that `picked_by` accepts.
template <typename Picked, typename PickedBy>
Picked find_picks(const std::vector<std::uint32_t>& candidates, const PickedBy& picked_by, const char* what) {
    std::optional<Picked> found;
    for (const auto entry : candidates) {
        if (auto picked = picked_by(entry)) {
            if (found) {
                throw FormatError(std::string("attachments: more than one routine ") + what);
            }
            found = std::move(picked);
        }
    }
    if (!found) {
        throw FormatError(std::string("attachments: no routine in the executable ") + what);
    }
    return *found;
}

// The contents of the object that `maker` makes for a creature of `body_type`. Every routine it calls is
// replaced by a stub that returns the same zeroed memory, and the game memory it reads is zeroed too.
// `pages` collects the pages it reads.
std::optional<std::vector<std::byte>> run_maker(Code& code, std::uint32_t maker, std::uint32_t creature,
                                                std::uint32_t body_type, std::set<std::uint32_t>& pages) {
    while (pages.size() <= max_pages_missed) {
        X86Machine machine(code.image());
        machine.map(object_address, made_size);
        for (const auto page : pages) {
            machine.map(page * page_size, page_size);
        }
        machine.replace_calls([&code](X86Machine& m, std::uint32_t target) {
            m.set_reg(X86Machine::ESP, m.reg(X86Machine::ESP) + code.stack_release_of(target));
            m.set_reg(X86Machine::EAX, object_address);
            return true;
        });
        machine.set_reg(X86Machine::ECX, creature);
        machine.set_reg(X86Machine::EDX, body_type);
        try {
            machine.call(maker, step_limit);
            return machine.read(object_address, made_size);
        } catch (const X86MissingMemory& missing) {
            pages.insert(missing.address / page_size);
        } catch (const FormatError&) {
            return std::nullopt;
        }
    }
    return std::nullopt;
}

// Whether the game draws each body type's odd-numbered creatures mirrored: what the routine that makes a
// creature's object marks in an odd creature's object but not in an even one's.
std::optional<std::vector<bool>> mirrored_by(Code& code, std::uint32_t maker,
                                             const std::vector<std::uint32_t>& body_types) {
    std::set<std::uint32_t> pages;
    std::optional<std::size_t> mark;
    std::vector<std::vector<std::byte>> odd;
    for (const auto body_type : body_types) {
        auto made = run_maker(code, maker, odd_creature, body_type, pages);
        if (!made) {
            return std::nullopt;
        }
        odd.push_back(std::move(*made));
        if (mark) {
            continue;
        }
        const auto even = run_maker(code, maker, even_creature, body_type, pages);
        if (!even) {
            return std::nullopt;
        }
        std::vector<std::size_t> marks;
        for (std::size_t i = 0; i < odd.back().size(); ++i) {
            if (odd.back()[i] == std::byte{1} && (*even)[i] == std::byte{0}) {
                marks.push_back(i);
            }
        }
        if (marks.size() > 1) {
            return std::nullopt;
        }
        if (marks.size() == 1) {
            mark = marks.front();
        }
    }
    if (!mark) {
        return std::nullopt;
    }
    std::vector<bool> mirrored;
    for (const auto& object : odd) {
        mirrored.push_back(object[*mark] == std::byte{1});
    }
    return mirrored;
}

// A routine that looks a body type and a model up in a table and returns the model unchanged when
// the table does not have the pair.
struct Lookup {
    std::uint32_t entry = 0;
    // The address, in each record of its table, of the field the routine loads first.
    std::vector<std::uint32_t> records;
};

std::optional<Lookup> lookup_at(const PeImage& image, std::uint32_t entry) {
    const auto missed = run_image_routine(image, entry, other_body_type, no_model);
    if (!missed || missed->result != no_model || missed->loads.empty()) {
        return std::nullopt;
    }
    Lookup lookup{entry, missed->loads};
    std::sort(lookup.records.begin(), lookup.records.end());
    lookup.records.erase(std::unique(lookup.records.begin(), lookup.records.end()), lookup.records.end());
    return lookup;
}

struct Found {
    std::int32_t body_type = 0;
    std::int32_t model = 0;
    std::uint32_t value_address = 0;
    std::int32_t given = 0;
};

// The records of a lookup's table that the routine can reach. It loads a record's body type, then the record's
// model if the body type matches, then the replacement model if the model matches too.
std::vector<Found> records_of(const PeImage& image, const Lookup& lookup) {
    const auto unknown =
        FormatError("attachments: a table of models that the game reads in a way the importer does not know");
    const std::uint32_t stride =
        lookup.records.size() > 1 ? lookup.records[1] - lookup.records[0] : widest_record;
    // The lowest address above `record`, within one record, that is in `loads` and not in `known`.
    const auto next_read = [&](std::uint32_t record, const std::vector<std::uint32_t>& loads,
                               const std::set<std::uint32_t>& known) -> std::optional<std::uint32_t> {
        std::optional<std::uint32_t> nearest;
        for (const auto address : loads) {
            if (address > record && address - record < stride && !known.contains(address) &&
                (!nearest || address < *nearest)) {
                nearest = address;
            }
        }
        return nearest;
    };
    std::vector<Found> found;
    for (const auto record : lookup.records) {
        const auto body_type = image.number_at(record);
        std::set<std::uint32_t> known(lookup.records.begin(), lookup.records.end());
        const auto body_type_run = run_image_routine(image, lookup.entry, body_type, no_model);
        if (!body_type_run || body_type_run->result != no_model) {
            throw unknown;
        }
        const auto model_at = next_read(record, body_type_run->loads, known);
        if (!model_at) {
            throw unknown;
        }
        const auto model = image.number_at(*model_at);
        known.insert(body_type_run->loads.begin(), body_type_run->loads.end());
        const auto full_run = run_image_routine(image, lookup.entry, body_type, model);
        if (!full_run) {
            throw unknown;
        }
        // An earlier record of the same body type and model shadows this one.
        const auto value_address = next_read(record, full_run->loads, known);
        if (!value_address) {
            continue;
        }
        if (image.number_at(*value_address) != full_run->result) {
            throw unknown;
        }
        found.push_back({static_cast<std::int32_t>(body_type), static_cast<std::int32_t>(model), *value_address,
                         static_cast<std::int32_t>(full_run->result)});
    }
    return found;
}

// The tables of the models shown in place of an item's model: one that a single routine reads, and one of
// pairs of shoulder pieces that two routines read, one for each side.
void read_replacements(const PeImage& image, const std::vector<std::uint32_t>& candidates, AttachmentTable& table) {
    std::map<std::vector<std::uint32_t>, std::vector<Lookup>> by_table;
    for (const auto entry : candidates) {
        if (const auto lookup = lookup_at(image, entry)) {
            by_table[lookup->records].push_back(*lookup);
        }
    }
    const Lookup* single = nullptr;
    const std::vector<Lookup>* sides = nullptr;
    for (const auto& [records, lookups] : by_table) {
        if (lookups.size() == 1 && single == nullptr) {
            single = &lookups.front();
        } else if (lookups.size() == 2 && sides == nullptr) {
            sides = &lookups;
        } else {
            throw FormatError("attachments: more tables of models than the importer knows what to do with");
        }
    }
    if (single == nullptr || sides == nullptr) {
        throw FormatError("attachments: no routines in the executable give the model shown in place of an item's");
    }
    for (const auto& found : records_of(image, *single)) {
        table.replacements.push_back({found.body_type, found.model, found.given});
    }
    const auto one = records_of(image, sides->front());
    const auto other = records_of(image, sides->back());
    if (one.size() != other.size()) {
        throw FormatError("attachments: the two sides of the shoulder pieces do not come from one table");
    }
    for (std::size_t i = 0; i < one.size(); ++i) {
        if (one[i].body_type != other[i].body_type || one[i].model != other[i].model ||
            one[i].value_address == other[i].value_address) {
            throw FormatError("attachments: the two sides of the shoulder pieces do not come from one table");
        }
        // A record holds the right side's model before the left side's.
        const bool one_is_right = one[i].value_address < other[i].value_address;
        table.shoulder_pairs.push_back({one[i].body_type, one[i].model, one_is_right ? one[i].given : other[i].given,
                                        one_is_right ? other[i].given : one[i].given});
    }
}

// A routine that looks up a model for a player character by race and sex, and returns the model unchanged if its table
// does not have it.
struct PlayerModelLookup {
    std::uint32_t entry = 0;
    // The addresses of the models in its table.
    std::vector<std::uint32_t> models_at;
};

std::optional<Run> run_player_routine(const PeImage& image, std::uint32_t entry, std::uint32_t model,
                                      std::uint32_t people, std::uint32_t sex) {
    return run_image_routine(image, entry, model, people, [sex](X86Machine& machine) {
        const auto stack = machine.reg(X86Machine::ESP) - sex_stack_bytes;
        machine.set_reg(X86Machine::ESP, stack);
        machine.write_u32(stack, sex);
    });
}

std::optional<PlayerModelLookup> player_model_lookup_at(const PeImage& image, std::uint32_t entry) {
    const auto missed = run_player_routine(image, entry, no_model, 0, 0);
    if (!missed || missed->result != no_model || missed->loads.empty()) {
        return std::nullopt;
    }
    PlayerModelLookup lookup{entry, missed->loads};
    std::sort(lookup.models_at.begin(), lookup.models_at.end());
    lookup.models_at.erase(std::unique(lookup.models_at.begin(), lookup.models_at.end()), lookup.models_at.end());
    return lookup;
}

struct PlayerItemModels {
    std::vector<AttachmentTable::PlayerItemModel> models;
    // The address from which the routine loads the replacement for the first of them.
    std::uint32_t first_value_address = 0;
};

PlayerItemModels player_item_models_of(const PeImage& image, const PlayerModelLookup& lookup) {
    PlayerItemModels found;
    for (const auto address : lookup.models_at) {
        const auto model = image.number_at(address);
        // An earlier record of the same model shadows this one.
        if (std::any_of(found.models.begin(), found.models.end(), [model](const auto& earlier) {
                return static_cast<std::uint32_t>(earlier.model) == model;
            })) {
            continue;
        }
        AttachmentTable::PlayerItemModel item_model{static_cast<std::int32_t>(model), {}};
        for (std::uint32_t people = 0; people < AttachmentTable::peoples; ++people) {
            for (std::uint32_t sex = 0; sex < 2; ++sex) {
                const auto given = run_player_routine(image, lookup.entry, model, people, sex);
                if (!given || given->loads.empty() || image.number_at(given->loads.back()) != given->result) {
                    throw FormatError(
                        "attachments: a table of a player's models that the game reads in a way the importer "
                        "does not know");
                }
                if (found.models.empty() && people == 0 && sex == 0) {
                    found.first_value_address = given->loads.back();
                }
                item_model.shown_model[people][sex] = static_cast<std::int32_t>(given->result);
            }
        }
        found.models.push_back(item_model);
    }
    return found;
}

// The tables of the models that a player character shows in place of an item's model: one of helms that a single
// routine reads, and one of pairs of shoulder pieces that two routines read, one for each side.
void read_player_item_models(Code& code, const std::vector<std::uint32_t>& candidates, AttachmentTable& table) {
    const auto& image = code.image();
    std::map<std::vector<std::uint32_t>, std::vector<PlayerModelLookup>> by_table;
    for (const auto entry : candidates) {
        try {
            if (code.stack_release_of(entry) != sex_stack_bytes) {
                continue;
            }
        } catch (const FormatError&) {
            continue;
        }
        if (const auto lookup = player_model_lookup_at(image, entry)) {
            by_table[lookup->models_at].push_back(*lookup);
        }
    }
    const PlayerModelLookup* single = nullptr;
    const std::vector<PlayerModelLookup>* sides = nullptr;
    for (const auto& [models_at, lookups] : by_table) {
        if (lookups.size() == 1 && single == nullptr) {
            single = &lookups.front();
        } else if (lookups.size() == 2 && sides == nullptr) {
            sides = &lookups;
        } else {
            throw FormatError("attachments: more tables of a player's models than the importer knows what to do with");
        }
    }
    if (single == nullptr || sides == nullptr) {
        throw FormatError("attachments: no routines in the executable give the models that a player character shows");
    }
    table.player_helms = player_item_models_of(image, *single).models;
    auto one = player_item_models_of(image, sides->front());
    auto other = player_item_models_of(image, sides->back());
    if (one.first_value_address == other.first_value_address) {
        throw FormatError("attachments: the two sides of a player's shoulder pieces come from one place");
    }
    // A record holds the right side's model before the left side's.
    const bool one_is_right = one.first_value_address < other.first_value_address;
    table.player_right_shoulders = std::move(one_is_right ? one.models : other.models);
    table.player_left_shoulders = std::move(one_is_right ? other.models : one.models);
}

struct Dressing {
    std::uint32_t attach = 0;
    std::uint32_t dresser = 0;
};

// The routine that attaches an item to a creature logs a message when it gets no item. The routine that
// dresses a creature calls it once for each slot.
Dressing dressing_routines(Code& code) {
    const auto& image = code.image();
    for (const auto& mention : find_mentions(image, find_text(image, attach_message), Code::max_routine_size)) {
        const auto callers = code.callers_of(mention.entry);
        const auto busiest = std::max_element(callers.begin(), callers.end(),
                                              [](const auto& a, const auto& b) { return a.second < b.second; });
        if (busiest != callers.end() && busiest->second >= min_dresser_attachments) {
            return {mention.entry, busiest->first};
        }
    }
    throw FormatError("attachments: no routine in the executable dresses a creature");
}

// The routines called by the dresser's callees that take as many stack arguments as the hair picker.
std::vector<std::uint32_t> hair_pickers(Code& code, const std::vector<std::uint32_t>& dresser_callees) {
    std::vector<std::uint32_t> pickers;
    for (const auto routine : dresser_callees) {
        try {
            for (const auto entry : code.routines_called_by(routine)) {
                if (code.stack_release_of(entry) == hair_stack_bytes) {
                    pickers.push_back(entry);
                }
            }
        } catch (const FormatError&) {
        }
    }
    std::sort(pickers.begin(), pickers.end());
    pickers.erase(std::unique(pickers.begin(), pickers.end()), pickers.end());
    return pickers;
}

std::vector<bool> mirrored_body_types(Code& code, const std::vector<std::uint32_t>& body_types) {
    const auto set_up = body_set_up_routine(code.image());
    for (const auto& [maker, calls] : code.callers_of(set_up)) {
        if (calls < 2) {
            continue;
        }
        if (auto mirrored = mirrored_by(code, maker, body_types)) {
            return *mirrored;
        }
    }
    throw FormatError("attachments: no routine in the executable makes a creature's object as the importer knows it");
}

} // namespace

AttachmentTable extract_attachments(const PeImage& image, std::size_t body_type_count) {
    if (body_type_count > AttachmentTable::max_body_types) {
        throw FormatError("attachments: more body types than the importer takes");
    }
    AttachmentTable table;
    table.sockets = sockets_of(image);
    Code code(image);
    const auto body_types = body_types_and_end(body_type_count);
    const auto dressing = dressing_routines(code);
    const auto pickers = code.routines_called_by(dressing.dresser);
    const auto shoulders = find_picks<std::vector<Shoulders>>(
        pickers,
        [&](std::uint32_t entry) { return find_shoulder_picks(image, entry, body_types, table.sockets.size()); },
        "picks the sockets of a body type's shoulders");
    const auto shields = find_picks<std::vector<std::optional<std::uint8_t>>>(
        pickers, [&](std::uint32_t entry) { return find_shield_picks(image, entry, body_types, table.sockets.size()); },
        "picks the socket of a body type's shield");
    std::uint32_t hair_picker = 0;
    const auto hair = find_picks<std::vector<Hair>>(
        hair_pickers(code, pickers),
        [&](std::uint32_t entry) {
            auto picked = hair_picked_by(image, entry, body_types);
            hair_picker = picked ? entry : hair_picker;
            return picked;
        },
        "picks a body type's hair");
    table.picked_hair = find_look_hair(image, hair_picker, hair);
    const auto mirrored = mirrored_body_types(code, body_types);
    const auto rules_of = [&](std::size_t i) {
        return AttachmentTable::BodyTypeRules{mirrored[i], shields[i], shoulders[i].left, shoulders[i].right, hair[i]};
    };
    for (std::size_t i = 0; i < body_type_count; ++i) {
        table.body_types.push_back(rules_of(i));
    }
    table.other_body_types = rules_of(body_type_count);
    const auto called_to_attach = code.routines_called_by(dressing.attach);
    read_replacements(image, called_to_attach, table);
    read_player_item_models(code, called_to_attach, table);
    return table;
}

std::uint32_t dress_routine(const PeImage& image) {
    Code code(image);
    return dressing_routines(code).dresser;
}

} // namespace odl::importer
