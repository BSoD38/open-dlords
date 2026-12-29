#pragma once

#include "engine/formats/gr2_oodle0.h"
#include "engine/formats/gr2_oodle1.h"
#include "engine/formats/gr2_compression.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <stdexcept>
#include <vector>

// Compressors for the two ways a Granny section is compressed, for making test files. They share the library's
// tables of weights and do the rest themselves.
namespace gr2_compressor {

using namespace odl::formats::gr2;

struct Token {
    std::uint32_t length_symbol = 0; // 0: a literal
    std::uint32_t distance = 0;
    std::uint8_t literal = 0;
};

inline constexpr std::array<std::uint32_t, 4> long_lengths{128, 192, 256, 512};

// The length symbol of the longest copy that is no longer than `length`.
inline std::uint32_t length_symbol_within(std::size_t length) {
    for (std::size_t i = long_lengths.size(); i-- > 0;) {
        if (length >= long_lengths[i]) {
            return 61 + static_cast<std::uint32_t>(i);
        }
    }
    return static_cast<std::uint32_t>(std::min<std::size_t>(length, 61)) - 1;
}

// Copies start within the run, as far back as the last position the same three bytes were seen.
inline std::vector<Token> tokens_of(std::span<const std::byte> run) {
    std::vector<Token> tokens;
    std::map<std::array<std::byte, 3>, std::size_t> seen;
    const auto remember = [&](std::size_t at) {
        if (at + 3 <= run.size()) {
            seen[{run[at], run[at + 1], run[at + 2]}] = at;
        }
    };
    for (std::size_t position = 0; position < run.size();) {
        std::size_t length = 0;
        std::size_t from = 0;
        if (position + 3 <= run.size()) {
            if (const auto found = seen.find({run[position], run[position + 1], run[position + 2]}); found != seen.end()) {
                from = found->second;
                while (position + length < run.size() && run[from + length] == run[position + length]) {
                    ++length;
                }
            }
        }
        if (length >= 3) {
            const auto symbol = length_symbol_within(length);
            tokens.push_back({symbol, static_cast<std::uint32_t>(position - from), 0});
            for (std::size_t i = 0; i < copy_length(symbol); ++i) {
                remember(position + i);
            }
            position += copy_length(symbol);
        } else {
            tokens.push_back({0, 0, std::to_integer<std::uint8_t>(run[position])});
            remember(position);
            ++position;
        }
    }
    return tokens;
}

inline std::uint32_t group_shift(std::uint32_t length_symbol) {
    return (3 - std::min(length_symbol / 16, 3u)) * 8;
}

// The settings that a run's 12 bytes hold, except the number of distinct distances, which each compression counts
// differently.
inline RunSettings settings_of(const std::vector<Token>& tokens) {
    RunSettings settings;
    std::set<std::uint32_t> literals;
    std::array<std::set<std::uint32_t>, length_symbols> followers;
    std::uint32_t before = 0;
    for (const auto& token : tokens) {
        followers[before].insert(token.length_symbol);
        before = token.length_symbol;
        if (token.length_symbol == 0) {
            literals.insert(token.literal);
            settings.literal_limit = std::max(settings.literal_limit, std::uint32_t{token.literal} + 1);
        } else {
            settings.max_distance = std::max(settings.max_distance, token.distance);
        }
    }
    settings.distinct_literals = static_cast<std::uint32_t>(literals.size());
    for (std::uint32_t symbol = 0; symbol < length_symbols; ++symbol) {
        const auto distinct = static_cast<std::uint32_t>(followers[symbol].size());
        const auto shift = group_shift(symbol);
        if (distinct > ((settings.distinct_lengths >> shift) & 0xFF)) {
            settings.distinct_lengths = (settings.distinct_lengths & ~(0xFFu << shift)) | (distinct << shift);
        }
    }
    return settings;
}

inline void append_settings(std::vector<std::byte>& compressed, const RunSettings& settings) {
    const std::uint32_t words[3] = {settings.literal_limit | (settings.max_distance << 9),
                                    settings.distinct_literals | (settings.distinct_distances << 9),
                                    settings.distinct_lengths};
    for (const std::uint32_t word : words) {
        for (int i = 0; i < 4; ++i) {
            compressed.push_back(static_cast<std::byte>((word >> (8 * i)) & 0xFF));
        }
    }
}

// The counterpart of the reader's arithmetic decoder of 31 bits.
class ArithmeticWriter {
public:
    void put(std::uint32_t start, std::uint32_t weight, std::uint32_t scale) {
        const std::uint64_t width = std::uint64_t{high_ - low_} + 1;
        high_ = low_ + static_cast<std::uint32_t>(width * (start + weight) / scale) - 1;
        low_ = low_ + static_cast<std::uint32_t>(width * start / scale);
        for (;;) {
            if (((low_ ^ high_) & top) == 0) {
                bit_with_waiting((low_ & top) != 0);
                low_ = (low_ << 1) & mask;
                high_ = ((high_ << 1) | 1) & mask;
            } else if ((low_ & second) != 0 && (high_ & second) == 0) {
                ++waiting_;
                low_ = (low_ & (second - 1)) << 1;
                high_ = ((high_ << 1) | top | 1) & mask;
            } else {
                return;
            }
        }
    }

    void plain(std::uint32_t value, std::uint32_t limit) { put(value, 1, limit); }

    std::vector<std::byte> finish() {
        ++waiting_;
        bit_with_waiting((low_ & second) != 0);
        while (filled_ != 0) {
            bit(false);
        }
        return std::move(bytes_);
    }

private:
    static constexpr std::uint32_t mask = 0x7FFFFFFF;
    static constexpr std::uint32_t top = 0x40000000;
    static constexpr std::uint32_t second = 0x20000000;

    void bit(bool value) {
        word_ |= std::uint32_t{value} << filled_;
        if (++filled_ == 32) {
            for (int i = 0; i < 4; ++i) {
                bytes_.push_back(static_cast<std::byte>((word_ >> (8 * i)) & 0xFF));
            }
            word_ = 0;
            filled_ = 0;
        }
    }

    void bit_with_waiting(bool value) {
        bit(value);
        for (; waiting_ != 0; --waiting_) {
            bit(!value);
        }
    }

    std::vector<std::byte> bytes_;
    std::uint32_t word_ = 0;
    unsigned filled_ = 0;
    std::uint32_t low_ = 0;
    std::uint32_t high_ = mask;
    std::uint32_t waiting_ = 0;
};

// `fresh` writes a value that has no entry in the table yet.
template <class Fresh>
void put_or(Oodle0Table& table, ArithmeticWriter& writer, std::uint32_t value, Fresh&& fresh) {
    const std::uint32_t scale = table.total();
    const auto values = table.values();
    const auto weights = table.weights();
    std::uint32_t index = 0;
    for (std::uint32_t i = 1; i < values.size(); ++i) {
        if (values[i] == value) {
            index = i;
        }
    }
    std::uint32_t start = 0;
    for (std::uint32_t i = 0; i < index; ++i) {
        start += weights[i];
    }
    if (weights[index] == 0) {
        throw std::logic_error("a value that an Oodle0 table has no room for");
    }
    writer.put(start, weights[index], scale);
    if (table.count(index)) {
        fresh();
        table.learn(static_cast<std::uint16_t>(value));
    }
}

inline void put(Oodle0Table& table, ArithmeticWriter& writer, std::uint32_t value, std::uint32_t limit) {
    put_or(table, writer, value, [&] { writer.plain(value, limit); });
}

inline std::vector<std::byte> compress_oodle0(std::span<const std::byte> data, const SectionRuns& runs) {
    std::vector<std::byte> compressed;
    ArithmeticWriter writer;
    std::size_t position = 0;
    for (std::size_t run = 0; run < run_count; ++run) {
        const std::size_t end = std::max(runs.end_of(run), position);
        const auto tokens = tokens_of(data.subspan(position, end - position));
        position = end;

        auto settings = settings_of(tokens);
        std::set<std::uint32_t> high_parts;
        for (const auto& token : tokens) {
            if (token.length_symbol != 0) {
                high_parts.insert((token.distance - 1) >> 2);
            }
        }
        settings.distinct_distances = static_cast<std::uint32_t>(high_parts.size());
        append_settings(compressed, settings);

        const std::uint32_t low_limit = std::min(settings.max_distance, 4u);
        Oodle0Table literals(settings.distinct_literals);
        Oodle0Table low_reaches(low_limit);
        Oodle0Table high_distances(settings.distinct_distances);
        std::vector<Oodle0Table> lengths;
        for (std::uint32_t before = 0; before < length_symbols; ++before) {
            lengths.emplace_back(settings.distinct_lengths_after(before));
        }

        std::uint32_t before = 0;
        std::uint32_t decompressed = 0;
        for (const auto& token : tokens) {
            put(lengths[before], writer, token.length_symbol, length_symbols);
            before = token.length_symbol;
            if (token.length_symbol == 0) {
                put(literals, writer, token.literal, settings.literal_limit);
                ++decompressed;
            } else {
                put(low_reaches, writer, (token.distance - 1) & 3, low_limit);
                put(high_distances, writer, (token.distance - 1) >> 2,
                    (std::min(settings.max_distance, decompressed) >> 2) + 1);
                decompressed += copy_length(token.length_symbol);
            }
        }
    }
    const auto stream = writer.finish();
    compressed.insert(compressed.end(), stream.begin(), stream.end());
    return compressed;
}

// The counterpart of the reader's range decoder.
class RangeWriter {
public:
    void put(std::uint32_t start, std::uint32_t share, std::uint32_t scale) {
        make_room();
        const std::uint32_t step = range_ / scale;
        low_ += step * start;
        range_ = start + share < scale ? step * share : range_ - step * start;
    }

    void plain(std::uint32_t value, std::uint32_t limit) { put(value, 1, limit); }

    std::vector<std::byte> finish() {
        make_room();
        low_ += range_ / 2;
        for (int i = 0; i < 5; ++i) {
            shift_out();
        }
        return std::move(bytes_);
    }

private:
    void make_room() {
        while (range_ <= 0x800000) {
            shift_out();
            range_ <<= 8;
        }
    }

    // The top byte of low_ can still change by a carry while the bytes after it are 0xFF, so it is held back.
    void shift_out() {
        if (low_ < (0xFFu << 23)) {
            emit(held_);
            for (; waiting_ != 0; --waiting_) {
                emit(0xFF);
            }
            held_ = low_ >> 23;
        } else if ((low_ & 0x80000000) != 0) {
            emit(held_ + 1);
            for (; waiting_ != 0; --waiting_) {
                emit(0);
            }
            held_ = (low_ >> 23) & 0xFF;
        } else {
            ++waiting_;
        }
        low_ = (low_ << 8) & 0x7FFFFFFF;
    }

    // The stream starts with the byte after the one first held back, which has to be zero.
    void emit(std::uint32_t byte) {
        if (started_) {
            bytes_.push_back(static_cast<std::byte>(byte & 0xFF));
        } else if (byte != 0) {
            throw std::logic_error("data whose Oodle1 stream would start with a carry");
        }
        started_ = true;
    }

    std::vector<std::byte> bytes_;
    std::uint32_t low_ = 0;
    std::uint32_t range_ = 0x80000000;
    std::uint32_t held_ = 0;
    std::uint32_t waiting_ = 0;
    bool started_ = false;
};

template <class Fresh>
void put_or(Oodle1Table& table, RangeWriter& writer, std::uint32_t value, Fresh&& fresh) {
    table.settle_if_due();
    for (std::uint32_t index = 1; index <= table.settled(); ++index) {
        if (table.value(index) == value) {
            writer.put(table.start(index), table.share(index), Oodle1Table::scale);
            table.count(index);
            return;
        }
    }
    if (table.share(0) == 0) {
        throw std::logic_error("a value that an Oodle1 table has no room for");
    }
    writer.put(table.start(0), table.share(0), Oodle1Table::scale);
    table.count(0);
    for (std::uint32_t late = 0; late < table.late(); ++late) {
        if (table.value(table.settled() + 1 + late) == value) {
            writer.plain(1, 2);
            writer.plain(late, table.late());
            table.count_late(table.settled() + 1 + late);
            return;
        }
    }
    if (table.late() != 0) {
        writer.plain(0, 2);
    }
    fresh();
    table.add(static_cast<std::uint16_t>(value));
}

inline void put(Oodle1Table& table, RangeWriter& writer, std::uint32_t value, std::uint32_t limit) {
    put_or(table, writer, value, [&] { writer.plain(value, limit); });
}

inline std::vector<std::byte> compress_oodle1(std::span<const std::byte> data, const SectionRuns& runs) {
    std::vector<std::byte> compressed;
    RangeWriter writer;
    std::size_t position = 0;
    for (std::size_t run = 0; run < run_count; ++run) {
        const std::size_t end = std::max(runs.end_of(run), position);
        const auto tokens = tokens_of(data.subspan(position, end - position));

        auto settings = settings_of(tokens);
        std::set<std::uint32_t> high_parts;
        for (const auto& token : tokens) {
            if (token.length_symbol != 0) {
                high_parts.insert((token.distance - 1) >> 10);
            }
        }
        if (!high_parts.empty()) {
            settings.distinct_distances = static_cast<std::uint32_t>(high_parts.size() - 1) << 10;
        }
        append_settings(compressed, settings);

        const std::uint32_t low_limit = std::min(settings.max_distance + 1, 4u);
        const std::uint32_t middle_limit = std::min((settings.max_distance >> 2) + 1, 256u);
        const std::uint32_t largest_literal = settings.literal_limit == 0 ? 0 : settings.literal_limit - 1;
        std::vector<Oodle1Table> literals(4, Oodle1Table(largest_literal, settings.distinct_literals));
        std::vector<Oodle1Table> lengths;
        for (std::uint32_t before = 0; before < length_symbols; ++before) {
            lengths.emplace_back(length_symbols - 1, settings.distinct_lengths_after(before));
        }
        Oodle1Table low_reaches(low_limit - 1, low_limit);
        Oodle1Table high_distances(settings.max_distance >> 10, (settings.distinct_distances >> 10) + 1);
        std::vector<Oodle1Table> middle_distances((settings.max_distance >> 10) + 1,
                                                  Oodle1Table(middle_limit - 1, middle_limit));

        std::uint32_t before = 0;
        std::uint32_t decompressed = 0;
        for (const auto& token : tokens) {
            put(lengths[before], writer, token.length_symbol, length_symbols);
            before = token.length_symbol;
            if (token.length_symbol == 0) {
                put(literals[position & 3], writer, token.literal, settings.literal_limit);
                ++position;
                ++decompressed;
            } else {
                const std::uint32_t max_distance = std::min(settings.max_distance, decompressed);
                const std::uint32_t distance = token.distance - 1;
                put(low_reaches, writer, distance & 3, low_limit);
                put(high_distances, writer, distance >> 10, (max_distance >> 10) + 1);
                put(middle_distances[distance >> 10], writer, (distance >> 2) & 0xFF,
                    std::min((max_distance >> 2) + 1, 256u));
                position += copy_length(token.length_symbol);
                decompressed += copy_length(token.length_symbol);
            }
        }
    }
    const auto stream = writer.finish();
    compressed.insert(compressed.end(), stream.begin(), stream.end());
    return compressed;
}

} // namespace gr2_compressor
