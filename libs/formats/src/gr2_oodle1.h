#pragma once

#include <cstdint>
#include <vector>

namespace odl::formats::gr2 {

// How often each value has come up so far in one of the streams of an Oodle1 run. Entry 0 stands for the
// values without a share of the scale: those that have no entry yet, and those that got one after the
// shares were last worked out.
class Oodle1Table {
public:
    static constexpr std::uint32_t scale = 0x4000;
    static constexpr std::uint32_t most_entries = 0x10000;

    Oodle1Table(std::uint32_t largest_value, std::uint32_t distinct_values);

    // Works the shares out again when enough values have gone by since the last time.
    void settle_if_due();
    std::uint32_t entry_at(std::uint32_t point) const;
    std::uint32_t start(std::uint32_t index) const { return starts_[index]; }
    std::uint32_t share(std::uint32_t index) const { return starts_[index + 1] - starts_[index]; }
    std::uint32_t settled() const { return settled_; }
    std::uint32_t late() const { return used() - settled_; }
    std::uint16_t value(std::uint32_t index) const { return values_[index]; }

    void count(std::uint32_t index);
    void count_late(std::uint32_t index);
    void add(std::uint16_t value);

private:
    std::uint32_t used() const { return static_cast<std::uint32_t>(weights_.size()) - 1; }
    void halve();
    void settle();

    std::uint32_t distinct_;
    std::uint32_t halve_at_;
    std::uint32_t step_limit_;
    std::uint32_t step_ = 4;
    std::uint32_t settle_at_ = 8;
    std::uint32_t total_ = 4;
    std::uint32_t settled_ = 0;
    std::vector<std::uint32_t> weights_{4};
    std::vector<std::uint16_t> values_{0};
    std::vector<std::uint16_t> starts_{0, scale};
};

} // namespace odl::formats::gr2
