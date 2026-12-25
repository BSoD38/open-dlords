#include "engine/importer/attachment_extraction.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/body_extraction.h"
#include "engine/importer/code_search.h"
#include "engine/importer/x86_decode.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <array>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace odl::importer {

using data::AttachmentTable;
using formats::FormatError;

namespace {

constexpr std::string_view first_socket = "HandRBase";
constexpr std::string_view attach_message = "DAK: INVALID ATTACHITEM RECORD FOR OBJECT: %d";
constexpr std::uint32_t longest_routine = 0x4000;
constexpr std::uint64_t step_limit = 100'000;
constexpr std::uint32_t page_size = 4096;
// The routine that dresses a creature attaches a thing in this many places at the least.
constexpr std::size_t fewest_attachments_of_the_dresser = 4;
// A creature that the game takes for a monster, and the next.
constexpr std::uint32_t odd_creature = 9;
constexpr std::uint32_t even_creature = 10;
// Numbers that none of the game's tables holds; the first fits the 16 bits a creature keeps
// its body in.
constexpr std::uint32_t other_body = 0x7FF0;
constexpr std::uint32_t no_model = 0x7FF1;
constexpr std::uint32_t untouched = 0x7FF2;
constexpr std::uint32_t none = 0xFFFFFFFF;
// The routine that picks a body's hair takes three more numbers on the stack.
constexpr std::uint32_t hair_stack_bytes = 12;
// Where the stand-in for every routine that the maker of a creature calls says its object is.
constexpr std::uint32_t made_at = 0x60000000;
constexpr std::uint32_t made_size = 0x4000;
constexpr std::size_t most_pages_missed = 64;
// Past any stride of the game's tables of models.
constexpr std::uint32_t widest_record = 64;

struct NotAsExpected {};

std::optional<std::uint32_t> number_at(const PeImage& image, std::uint32_t address) {
    std::uint32_t value = 0;
    for (std::uint32_t i = 0; i < 4; ++i) {
        if (image.section_at(address + i) == nullptr) {
            return std::nullopt;
        }
        value |= std::uint32_t{image.byte_at(address + i)} << (8 * i);
    }
    return value;
}

std::optional<std::string> socket_at(const PeImage& image, std::uint32_t address) {
    std::string name;
    for (; image.section_at(address) != nullptr; ++address) {
        const auto c = static_cast<char>(image.byte_at(address));
        if (c == '\0') {
            return AttachmentTable::valid_socket(name) ? std::optional(name) : std::nullopt;
        }
        if (name.size() == AttachmentTable::max_socket_name) {
            break;
        }
        name.push_back(c);
    }
    return std::nullopt;
}

// The game picks a socket's bone from a table of names without checking the number, so the
// table is as long as names follow one another.
std::vector<std::string> sockets_of(const PeImage& image) {
    std::vector<std::string> longest;
    for (const auto name : find_text(image, first_socket)) {
        for (const auto& section : image.sections()) {
            if (section.executable) {
                continue;
            }
            for (const auto first : mentions_of(image, section, name)) {
                std::vector<std::string> sockets;
                for (std::uint32_t entry = first; sockets.size() < AttachmentTable::max_sockets; entry += 4) {
                    const auto pointer = number_at(image, entry);
                    const auto socket = pointer ? socket_at(image, *pointer) : std::nullopt;
                    if (!socket) {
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
        throw FormatError("attachments: no table in the executable names the bones that things are attached to");
    }
    return longest;
}

class Code {
public:
    explicit Code(const PeImage& image) : image_(image) {}

    const PeImage& image() const { return image_; }

    const X86Flow& flow(std::uint32_t entry) {
        auto found = flows_.find(entry);
        if (found == flows_.end()) {
            found = flows_.emplace(entry, x86_follow_routine(image_, entry)).first;
        }
        return found->second;
    }

    // The routines that call `target`, each with how often it does.
    std::map<std::uint32_t, std::size_t> callers_of(std::uint32_t target) {
        std::map<std::uint32_t, std::size_t> callers;
        for (const auto& section : image_.sections()) {
            if (!section.executable) {
                continue;
            }
            for (const auto site : calls_to(image_, section, target)) {
                for (const auto entry : call_targets_up_to(image_, section, site)) {
                    if (site - entry > longest_routine) {
                        break;
                    }
                    const auto& sites = flow(entry).call_sites;
                    if (std::find(sites.begin(), sites.end(), site) != sites.end()) {
                        ++callers[entry];
                        break;
                    }
                }
            }
        }
        return callers;
    }

    std::vector<std::uint32_t> routines_called_by(std::uint32_t entry) {
        auto targets = flow(entry).call_targets;
        std::sort(targets.begin(), targets.end());
        targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
        return targets;
    }

    std::uint32_t stack_release_of(std::uint32_t target) {
        auto found = stack_releases_.find(target);
        if (found == stack_releases_.end()) {
            std::uint32_t release = 0;
            try {
                release = x86_read_routine(image_, target).stack_release;
            } catch (const FormatError&) {
            }
            found = stack_releases_.emplace(target, release).first;
        }
        return found->second;
    }

private:
    const PeImage& image_;
    std::unordered_map<std::uint32_t, X86Flow> flows_;
    std::unordered_map<std::uint32_t, std::uint32_t> stack_releases_;
};

struct Run {
    std::uint32_t result = 0;
    // Where it read from outside the stack, in the order it did.
    std::vector<std::uint32_t> loads;
};

// Runs a routine that takes two numbers in registers and is to call nothing. Throws what the
// machine throws, and NotAsExpected for a routine that calls another.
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

// Nothing for a routine that does not come back as `run` wants it, or reads memory that is not
// there.
std::optional<Run> run_in_the_image(const PeImage& image, std::uint32_t entry, std::uint32_t first,
                                    std::uint32_t second, const std::function<void(X86Machine&)>& prepare = {}) {
    try {
        return run(image, entry, first, second, prepare);
    } catch (const FormatError&) {
        return std::nullopt;
    } catch (const NotAsExpected&) {
        return std::nullopt;
    }
}

std::vector<std::uint32_t> bodies_and_one_past(std::size_t body_count) {
    std::vector<std::uint32_t> bodies(body_count + 1);
    for (std::size_t i = 0; i < body_count; ++i) {
        bodies[i] = static_cast<std::uint32_t>(i);
    }
    bodies.back() = other_body;
    return bodies;
}

struct Shoulders {
    std::uint8_t left = 0;
    std::uint8_t right = 0;
};

// What a routine that picks the socket of a shoulder gives for each body: the left one's when
// its second number is 0, the right one's when it is 1.
std::optional<std::vector<Shoulders>> shoulders_picked_by(const PeImage& image, std::uint32_t entry,
                                                          const std::vector<std::uint32_t>& bodies,
                                                          std::size_t socket_count) {
    std::vector<Shoulders> picked;
    for (const auto body : bodies) {
        const auto left = run_in_the_image(image, entry, body, 0);
        const auto right = run_in_the_image(image, entry, body, 1);
        if (!left || !right || left->result >= socket_count || right->result >= socket_count ||
            left->result == right->result) {
            return std::nullopt;
        }
        picked.push_back({static_cast<std::uint8_t>(left->result), static_cast<std::uint8_t>(right->result)});
    }
    return picked;
}

// What a routine that picks the socket of a shield gives for each body: -1 for a body that has
// none. It is handed a creature, whose body is what it reads first of the game's memory.
std::optional<std::vector<std::optional<std::uint8_t>>> shields_picked_by(const PeImage& image, std::uint32_t entry,
                                                                          const std::vector<std::uint32_t>& bodies,
                                                                          std::size_t socket_count) {
    std::uint32_t body_at = 0;
    try {
        const auto loads = run(image, entry, odd_creature, untouched).loads;
        if (loads.empty()) {
            return std::nullopt;
        }
        body_at = loads.front();
    } catch (const X86MissingMemory& missing) {
        body_at = missing.address;
    } catch (const FormatError&) {
        return std::nullopt;
    } catch (const NotAsExpected&) {
        return std::nullopt;
    }
    std::vector<std::optional<std::uint8_t>> picked;
    for (const auto body : bodies) {
        const auto socket = run_in_the_image(image, entry, odd_creature, untouched, [&](X86Machine& machine) {
            if (image.section_at(body_at) == nullptr) {
                machine.map(body_at, 4);
            }
            machine.write_u32(body_at, body);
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

using Hair = std::array<std::uint16_t, AttachmentTable::helm_kinds>;

// What a routine that picks the hair of a creature gives for each body and each kind of helm,
// for a creature that has picked nothing: an item, and none for a body that the game does not
// know. Its three numbers on the stack are what a creature of the party has picked.
std::optional<std::vector<Hair>> hair_picked_by(const PeImage& image, std::uint32_t entry,
                                                const std::vector<std::uint32_t>& bodies) {
    const auto nothing_picked = [](X86Machine& machine) {
        const auto stack = machine.reg(X86Machine::ESP) - hair_stack_bytes;
        machine.set_reg(X86Machine::ESP, stack);
        for (std::uint32_t at = 0; at < hair_stack_bytes; at += 4) {
            machine.write_u32(stack + at, 0);
        }
    };
    std::vector<Hair> picked;
    for (const auto body : bodies) {
        Hair hair{};
        for (std::uint32_t helm = 0; helm < hair.size(); ++helm) {
            const auto item = run_in_the_image(image, entry, body, helm, nothing_picked);
            if (!item || item->result > 0xFFFF) {
                return std::nullopt;
            }
            hair[helm] = static_cast<std::uint16_t>(item->result);
        }
        picked.push_back(hair);
    }
    const bool all_alike = std::adjacent_find(picked.begin(), picked.end(), std::not_equal_to<>()) == picked.end();
    return all_alike || picked.back() != Hair{} ? std::nullopt : std::optional(picked);
}

// The one among `candidates` that `picked_by` takes for what is sought.
template <typename Picked, typename PickedBy>
Picked picked_by_one_of(const std::vector<std::uint32_t>& candidates, const PickedBy& picked_by, const char* what) {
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

// What the routine at `maker` leaves of the object it makes for a creature of a body. Every
// routine it calls is stood in for by one that hands back the same empty memory, and what it
// reads of the game's memory is empty too: `pages` grows by the pages it reads.
std::optional<std::vector<std::byte>> made_by(Code& code, std::uint32_t maker, std::uint32_t creature,
                                              std::uint32_t body, std::set<std::uint32_t>& pages) {
    while (pages.size() <= most_pages_missed) {
        X86Machine machine(code.image());
        machine.map(made_at, made_size);
        for (const auto page : pages) {
            machine.map(page * page_size, page_size);
        }
        machine.replace_calls([&code](X86Machine& m, std::uint32_t target) {
            m.set_reg(X86Machine::ESP, m.reg(X86Machine::ESP) + code.stack_release_of(target));
            m.set_reg(X86Machine::EAX, made_at);
            return true;
        });
        machine.set_reg(X86Machine::ECX, creature);
        machine.set_reg(X86Machine::EDX, body);
        try {
            machine.call(maker, step_limit);
            return machine.read(made_at, made_size);
        } catch (const X86MissingMemory& missing) {
            pages.insert(missing.address / page_size);
        } catch (const FormatError&) {
            return std::nullopt;
        }
    }
    return std::nullopt;
}

// Whether the game draws the odd creatures of each body mirrored: what the maker of a
// creature's object marks in the object of an odd creature and not in that of an even one.
std::optional<std::vector<bool>> mirrored_by(Code& code, std::uint32_t maker,
                                             const std::vector<std::uint32_t>& bodies) {
    std::set<std::uint32_t> pages;
    std::optional<std::size_t> mark;
    std::vector<std::vector<std::byte>> odd;
    for (const auto body : bodies) {
        auto made = made_by(code, maker, odd_creature, body, pages);
        if (!made) {
            return std::nullopt;
        }
        odd.push_back(std::move(*made));
        if (mark) {
            continue;
        }
        const auto even = made_by(code, maker, even_creature, body, pages);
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

// A routine that looks a body and a model up in a table and gives the model back when the
// table does not have the two.
struct Lookup {
    std::uint32_t entry = 0;
    // Where each record of its table holds what the routine reads of it first.
    std::vector<std::uint32_t> records;
};

std::optional<Lookup> lookup_at(const PeImage& image, std::uint32_t entry) {
    const auto missed = run_in_the_image(image, entry, other_body, no_model);
    if (!missed || missed->result != no_model || missed->loads.empty()) {
        return std::nullopt;
    }
    Lookup lookup{entry, missed->loads};
    std::sort(lookup.records.begin(), lookup.records.end());
    lookup.records.erase(std::unique(lookup.records.begin(), lookup.records.end()), lookup.records.end());
    return lookup;
}

struct Found {
    std::int32_t body = 0;
    std::int32_t model = 0;
    std::uint32_t given_at = 0;
    std::int32_t given = 0;
};

// The records of a lookup's table that the routine can come to. It reads a record's body, the
// record's model when the body is the one sought, and what it gives when the model is too.
std::vector<Found> records_of(const PeImage& image, const Lookup& lookup) {
    const auto unknown =
        FormatError("attachments: a table of models that the game reads in a way the importer does not know");
    const std::uint32_t stride =
        lookup.records.size() > 1 ? lookup.records[1] - lookup.records[0] : widest_record;
    // The address nearest above `record` that `loads` has and `known` does not.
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
        const auto body = number_at(image, record);
        if (!body) {
            throw unknown;
        }
        std::set<std::uint32_t> known(lookup.records.begin(), lookup.records.end());
        const auto with_the_body = run_in_the_image(image, lookup.entry, *body, no_model);
        if (!with_the_body || with_the_body->result != no_model) {
            throw unknown;
        }
        const auto model_at = next_read(record, with_the_body->loads, known);
        const auto model = model_at ? number_at(image, *model_at) : std::nullopt;
        if (!model) {
            throw unknown;
        }
        known.insert(with_the_body->loads.begin(), with_the_body->loads.end());
        const auto with_both = run_in_the_image(image, lookup.entry, *body, *model);
        if (!with_both) {
            throw unknown;
        }
        // An earlier record of the same body and model hides this one.
        const auto given_at = next_read(record, with_both->loads, known);
        if (!given_at) {
            continue;
        }
        if (number_at(image, *given_at) != with_both->result) {
            throw unknown;
        }
        found.push_back({static_cast<std::int32_t>(*body), static_cast<std::int32_t>(*model), *given_at,
                         static_cast<std::int32_t>(with_both->result)});
    }
    return found;
}

// The tables of the models shown in place of an item's: one that a single routine reads, and
// one of pairs of shoulder pieces that two routines read, each for one side.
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
        table.replacements.push_back({found.body, found.model, found.given});
    }
    const auto one = records_of(image, sides->front());
    const auto other = records_of(image, sides->back());
    if (one.size() != other.size()) {
        throw FormatError("attachments: the two sides of the shoulder pieces do not come from one table");
    }
    for (std::size_t i = 0; i < one.size(); ++i) {
        if (one[i].body != other[i].body || one[i].model != other[i].model || one[i].given_at == other[i].given_at) {
            throw FormatError("attachments: the two sides of the shoulder pieces do not come from one table");
        }
        // A record holds the right side's model before the left side's.
        const bool one_is_right = one[i].given_at < other[i].given_at;
        table.shoulder_pairs.push_back({one[i].body, one[i].model, one_is_right ? one[i].given : other[i].given,
                                        one_is_right ? other[i].given : one[i].given});
    }
}

struct Dressing {
    std::uint32_t attach = 0;
    std::uint32_t dresser = 0;
};

// The routine that attaches an item to a creature says so when it is handed no item, and the
// routine that dresses a creature calls it for one place after another.
Dressing dressing_routines(Code& code) {
    const auto& image = code.image();
    for (const auto message : find_text(image, attach_message)) {
        for (const auto& section : image.sections()) {
            if (!section.executable) {
                continue;
            }
            for (const auto mention : mentions_of(image, section, message)) {
                for (const auto entry : call_targets_up_to(image, section, mention)) {
                    if (mention - entry > longest_routine) {
                        break;
                    }
                    const auto callers = code.callers_of(entry);
                    const auto busiest = std::max_element(
                        callers.begin(), callers.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
                    if (busiest != callers.end() && busiest->second >= fewest_attachments_of_the_dresser) {
                        return {entry, busiest->first};
                    }
                }
            }
        }
    }
    throw FormatError("attachments: no routine in the executable dresses a creature");
}

// The routines that those which the dresser calls call themselves, of those that take what
// the picker of a body's hair takes.
std::vector<std::uint32_t> hair_pickers(Code& code, const std::vector<std::uint32_t>& called_by_the_dresser) {
    std::vector<std::uint32_t> pickers;
    for (const auto routine : called_by_the_dresser) {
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

std::vector<bool> mirrored_bodies(Code& code, const std::vector<std::uint32_t>& bodies) {
    const auto set_up = body_set_up_routine(code.image());
    for (const auto& [maker, calls] : code.callers_of(set_up)) {
        if (calls < 2) {
            continue;
        }
        if (auto mirrored = mirrored_by(code, maker, bodies)) {
            return *mirrored;
        }
    }
    throw FormatError("attachments: no routine in the executable makes a creature's object as the importer knows it");
}

} // namespace

AttachmentTable extract_attachments(const PeImage& image, std::size_t body_count) {
    if (body_count > AttachmentTable::max_bodies) {
        throw FormatError("attachments: more bodies than the importer takes");
    }
    AttachmentTable table;
    table.sockets = sockets_of(image);
    Code code(image);
    const auto bodies = bodies_and_one_past(body_count);
    const auto dressing = dressing_routines(code);
    const auto pickers = code.routines_called_by(dressing.dresser);
    const auto shoulders = picked_by_one_of<std::vector<Shoulders>>(
        pickers,
        [&](std::uint32_t entry) { return shoulders_picked_by(image, entry, bodies, table.sockets.size()); },
        "picks the sockets of a body's shoulders");
    const auto shields = picked_by_one_of<std::vector<std::optional<std::uint8_t>>>(
        pickers, [&](std::uint32_t entry) { return shields_picked_by(image, entry, bodies, table.sockets.size()); },
        "picks the socket of a body's shield");
    const auto hair = picked_by_one_of<std::vector<Hair>>(
        hair_pickers(code, pickers), [&](std::uint32_t entry) { return hair_picked_by(image, entry, bodies); },
        "picks a body's hair");
    const auto mirrored = mirrored_bodies(code, bodies);
    const auto rules_of = [&](std::size_t i) {
        return AttachmentTable::BodyRules{mirrored[i], shields[i], shoulders[i].left, shoulders[i].right, hair[i]};
    };
    for (std::size_t i = 0; i < body_count; ++i) {
        table.bodies.push_back(rules_of(i));
    }
    table.other_bodies = rules_of(body_count);
    read_replacements(image, code.routines_called_by(dressing.attach), table);
    return table;
}

std::uint32_t dress_routine(const PeImage& image) {
    Code code(image);
    return dressing_routines(code).dresser;
}

} // namespace odl::importer
