#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::formats::gr2 {

// How often each value has come up so far in one of the streams of an Oodle0 run. Entry 0 stands for every
// value that has no entry yet: after it the value itself follows in the stream.
class Oodle0Table {
public:
    static constexpr std::uint32_t weight_limit = 16384;

    explicit Oodle0Table(std::uint32_t distinct_values);

    struct Entry {
        std::uint32_t index = 0;
        std::uint32_t start = 0; // the weights before it, added up
        std::uint32_t weight = 0;
    };

    // Halves the weights first once they have reached the limit.
    std::uint32_t total();
    Entry entry_at(std::uint32_t point) const;
    std::uint16_t value(std::uint32_t index) const { return values_[index]; }
    // True for entry 0: the value that the stream gives next is then to be handed to `learn`.
    bool count(std::uint32_t index);
    void learn(std::uint16_t value) { values_[used_] = value; }

    std::span<const std::uint32_t> weights() const { return {weights_.data(), used_ + 1}; }
    std::span<const std::uint16_t> values() const { return {values_.data(), used_ + 1}; }

private:
    static constexpr std::uint32_t bin_count = 16;

    std::uint32_t bin_of(std::uint32_t index) const;
    void lay_out_bins(std::uint32_t entries);
    void add(std::uint32_t index, std::uint32_t weight);
    void halve();

    std::uint32_t distinct_;
    std::uint32_t used_ = 0;
    std::vector<std::uint32_t> weights_;
    std::vector<std::uint16_t> values_;
    // Entries are counted in bins of 1 << bin_shift_ so that one is found without adding up all before it;
    // the last bin takes every entry from last_bin_start_ on.
    std::uint32_t bin_shift_ = 0;
    std::uint32_t last_bin_start_ = 0;
    std::array<std::uint32_t, bin_count> bins_{};
    std::uint32_t total_ = 0;
};

} // namespace odl::formats::gr2
