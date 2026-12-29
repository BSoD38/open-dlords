#include "engine/importer/code.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/code_search.h"

#include <algorithm>

namespace odl::importer {

namespace {

// The maximum distance from the push of a message to the CALL that takes it as an argument.
constexpr std::uint32_t farthest_call_from_message = 16;
constexpr std::uint32_t routine_alignment = 16;

void sort_uniquely(std::vector<std::uint32_t>& addresses) {
    std::sort(addresses.begin(), addresses.end());
    addresses.erase(std::unique(addresses.begin(), addresses.end()), addresses.end());
}

} // namespace

const X86Flow& Code::flow(std::uint32_t entry) {
    auto found = flows_.find(entry);
    if (found == flows_.end()) {
        found = flows_.emplace(entry, x86_follow_routine(image_, entry)).first;
    }
    return found->second;
}

std::optional<std::uint32_t> Code::routine_calling_at(const PeImage::Section& section, std::uint32_t site,
                                                      std::uint32_t within) {
    auto entries = call_targets_up_to(image_, section, site);
    // Try aligned addresses first: the game's compilers align every routine, but a false call target found
    // by the scan need not be aligned.
    std::stable_partition(entries.begin(), entries.end(),
                          [](std::uint32_t entry) { return entry % routine_alignment == 0; });
    for (const auto entry : entries) {
        if (site - entry > longest_routine) {
            continue;
        }
        const auto& sites = flow(entry).call_sites;
        if (std::any_of(sites.begin(), sites.end(),
                        [&](std::uint32_t call) { return call >= site && call - site <= within; })) {
            return entry;
        }
    }
    return std::nullopt;
}

std::map<std::uint32_t, std::size_t> Code::callers_of(std::uint32_t target) {
    std::map<std::uint32_t, std::size_t> callers;
    for (const auto& section : image_.sections()) {
        if (!section.executable) {
            continue;
        }
        for (const auto site : calls_to(image_, section, target)) {
            if (const auto caller = routine_calling_at(section, site, 0)) {
                ++callers[*caller];
            }
        }
    }
    return callers;
}

std::vector<std::uint32_t> Code::routines_called_by(std::uint32_t entry) {
    auto targets = flow(entry).call_targets;
    sort_uniquely(targets);
    return targets;
}

std::vector<std::uint32_t> Code::routines_saying(std::string_view text) {
    std::vector<std::uint32_t> routines;
    for (const auto address : find_text(image_, text)) {
        for (const auto& section : image_.sections()) {
            if (!section.executable) {
                continue;
            }
            for (const auto mention : mentions_of(image_, section, address)) {
                if (const auto routine = routine_calling_at(section, mention, farthest_call_from_message)) {
                    routines.push_back(*routine);
                }
            }
        }
    }
    sort_uniquely(routines);
    return routines;
}

std::uint32_t Code::stack_release_of(std::uint32_t target) {
    try {
        return stack_releases_.of(target);
    } catch (const formats::FormatError&) {
        return 0;
    }
}

} // namespace odl::importer
