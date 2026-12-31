#include "engine/importer/x86_machine.h"

#include "engine/formats/byte_reader.h"

#include <bit>
#include <cmath>
#include <cstdio>
#include <limits>
#include <utility>

namespace odl::importer {

using formats::FormatError;

namespace {

constexpr std::uint32_t page_size = 4096;
constexpr std::uint32_t stack_top = 0x7FFF0000;
constexpr std::uint32_t stack_size = 0x10000;
constexpr std::uint32_t return_address = 0xFFFFFFF0;
constexpr std::size_t float_stack_depth = 8;

enum : int { Add = 0, Or = 1, Adc = 2, Sbb = 3, And = 4, Sub = 5, Xor = 6, Cmp = 7 };

constexpr std::uint32_t mask_of(int bytes) {
    return bytes == 4 ? 0xFFFFFFFFu : (1u << (bytes * 8)) - 1;
}

constexpr std::uint32_t sign_of(int bytes) {
    return 1u << (bytes * 8 - 1);
}

constexpr std::uint32_t sign_extend(std::uint32_t value, int bytes) {
    const auto sign = sign_of(bytes);
    return ((value & mask_of(bytes)) ^ sign) - sign;
}

constexpr bool in_stack(std::uint32_t address) {
    return address >= stack_top - stack_size && address < stack_top;
}

std::string missing_memory_message(std::uint32_t address) {
    char text[64];
    std::snprintf(text, sizeof text, "x86: read of memory that is not there, at %08x", static_cast<unsigned>(address));
    return text;
}

// The x86 parity flag covers only the low byte.
bool even_parity(std::uint32_t value) {
    return std::popcount(value & 0xFF) % 2 == 0;
}

// The condition codes a comparison leaves in the x87 status word.
constexpr std::uint16_t float_below = 0x0100;
constexpr std::uint16_t float_equal = 0x4000;
constexpr std::uint16_t float_unordered = 0x4500;

// The x87 operations 0 to 7 on ST(0) and an operand, apart from the two that compare.
std::optional<double> float_operation(int operation, double top, double operand) {
    switch (operation) {
    case 0: return top + operand;
    case 1: return top * operand;
    case 4: return top - operand;
    case 5: return operand - top;
    case 6: return top / operand;
    case 7: return operand / top;
    default: return std::nullopt;
    }
}

double rounded(double value, std::uint16_t control) {
    switch ((control >> 10) & 3) {
    case 0: return std::nearbyint(value);
    case 1: return std::floor(value);
    case 2: return std::ceil(value);
    default: return std::trunc(value);
    }
}

} // namespace

X86MissingMemory::X86MissingMemory(std::uint32_t missing_address)
    : FormatError(missing_memory_message(missing_address)), address(missing_address) {}

X86Machine::X86Machine(const PeImage& image) : image_(image) {
    regs_[ESP] = stack_top;
}

void X86Machine::call(std::uint32_t entry, std::uint64_t step_limit) {
    push(return_address);
    eip_ = entry;
    stopped_ = false;
    for (std::uint64_t steps = 0; eip_ != return_address && !stopped_; ++steps) {
        if (steps == step_limit) {
            throw FormatError("x86: routine did not return within the step limit");
        }
        step();
    }
}

std::vector<std::byte> X86Machine::read(std::uint32_t address, std::size_t size) const {
    std::vector<std::byte> bytes(size);
    for (std::size_t i = 0; i < size; ++i) {
        bytes[i] = std::byte{read8(address + static_cast<std::uint32_t>(i))};
    }
    return bytes;
}

std::optional<std::string> X86Machine::text(std::uint32_t address, std::size_t max_length) const {
    std::string found;
    try {
        while (const auto c = read8(address++)) {
            if (found.size() == max_length) {
                return std::nullopt;
            }
            found.push_back(static_cast<char>(c));
        }
    } catch (const X86MissingMemory&) {
        return std::nullopt;
    }
    return found;
}

std::optional<std::string> X86Machine::pointed_text(std::uint32_t address, std::size_t max_length) const {
    try {
        return text(read_u32(address), max_length);
    } catch (const X86MissingMemory&) {
        return std::nullopt;
    }
}

std::uint8_t X86Machine::read8(std::uint32_t address) const {
    if (const auto page = pages_.find(address / page_size); page != pages_.end()) {
        return (*page->second)[address % page_size];
    }
    if (in_stack(address)) {
        return 0;
    }
    if (image_.section_at(address) == nullptr) {
        throw X86MissingMemory(address);
    }
    return image_.byte_at(address);
}

X86Machine::Page& X86Machine::written_page(std::uint32_t address) {
    if (!in_stack(address) && image_.section_at(address) == nullptr && !mapped_pages_.contains(address / page_size)) {
        throw FormatError("x86: write outside the image and the stack");
    }
    auto& page = pages_[address / page_size];
    if (!page) {
        page = std::make_unique<Page>();
        if (!in_stack(address)) {
            image_.copy_to(*page, address - address % page_size);
        }
    }
    return *page;
}

void X86Machine::write_bytes(std::uint32_t address, std::uint32_t value, std::uint32_t bytes) {
    const auto offset = address % page_size;
    if (offset + bytes <= page_size) {
        auto& page = written_page(address);
        // Throws when the value runs past the end of its section.
        written_page(address + bytes - 1);
        for (std::uint32_t i = 0; i < bytes; ++i) {
            page[offset + i] = static_cast<std::uint8_t>(value >> (8 * i));
        }
        return;
    }
    for (std::uint32_t i = 0; i < bytes; ++i) {
        written_page(address + i)[(address + i) % page_size] = static_cast<std::uint8_t>(value >> (8 * i));
    }
}

void X86Machine::map(std::uint32_t address, std::uint32_t size) {
    for (std::uint64_t page = address / page_size; page * page_size < std::uint64_t{address} + size; ++page) {
        const auto number = static_cast<std::uint32_t>(page);
        mapped_pages_.insert(number);
        if (auto& slot = pages_[number]; !slot) {
            slot = std::make_unique<Page>();
        }
    }
}

std::uint32_t X86Machine::read_value(std::uint32_t address, int bytes) const {
    const auto size = static_cast<std::uint32_t>(bytes);
    const auto offset = address % page_size;
    std::uint32_t value = 0;
    if (offset + size <= page_size) {
        if (const auto found = pages_.find(address / page_size); found != pages_.end()) {
            const auto& page = *found->second;
            for (std::uint32_t i = 0; i < size; ++i) {
                value |= std::uint32_t{page[offset + i]} << (8 * i);
            }
            return value;
        }
        if (in_stack(address)) {
            return 0;
        }
        const auto* section = image_.section_at(address);
        if (section != nullptr && address - section->address + size <= section->size) {
            return image_.number_at(address, size);
        }
    }
    for (std::uint32_t i = 0; i < size; ++i) {
        value |= std::uint32_t{read8(address + i)} << (8 * i);
    }
    return value;
}

void X86Machine::write_value(std::uint32_t address, std::uint32_t value, int bytes) {
    write_bytes(address, value, static_cast<std::uint32_t>(bytes));
    if (store_hook_ && bytes == 4 && !in_stack(address)) {
        store_hook_(address, value);
    }
}

void X86Machine::write_u32(std::uint32_t address, std::uint32_t value) {
    write_bytes(address, value, 4);
}

std::uint32_t X86Machine::fetch(int bytes) {
    const auto value = read_value(eip_, bytes);
    eip_ += static_cast<std::uint32_t>(bytes);
    return value;
}

std::uint32_t X86Machine::fetch_signed8() {
    return sign_extend(fetch(1), 1);
}

X86Machine::ModRm X86Machine::decode_modrm() {
    const auto byte = fetch(1);
    const auto mode = byte >> 6;
    const auto rm = byte & 7;
    ModRm result{static_cast<int>((byte >> 3) & 7), {}};
    if (mode == 3) {
        result.rm = {true, rm};
        return result;
    }

    std::uint32_t address = 0;
    if (rm == 4) {
        const auto sib = fetch(1);
        const auto index = (sib >> 3) & 7;
        const auto base = sib & 7;
        if (index != 4) {
            address = regs_[index] << (sib >> 6);
        }
        address += base == 5 && mode == 0 ? fetch(4) : regs_[base];
    } else if (rm == 5 && mode == 0) {
        address = fetch(4);
    } else {
        address = regs_[rm];
    }
    if (mode == 1) {
        address += fetch_signed8();
    } else if (mode == 2) {
        address += fetch(4);
    }
    result.rm = {false, address};
    return result;
}

std::uint32_t X86Machine::get_reg(int index, int bytes) const {
    const auto slot = static_cast<std::size_t>(index);
    if (bytes == 1) {
        return slot < 4 ? regs_[slot] & 0xFF : (regs_[slot - 4] >> 8) & 0xFF;
    }
    return regs_[slot] & mask_of(bytes);
}

void X86Machine::set_reg(int index, std::uint32_t value, int bytes) {
    const auto slot = static_cast<std::size_t>(index);
    if (bytes == 1 && slot >= 4) {
        regs_[slot - 4] = (regs_[slot - 4] & ~0xFF00u) | ((value & 0xFF) << 8);
    } else {
        const auto mask = mask_of(bytes);
        regs_[slot] = (regs_[slot] & ~mask) | (value & mask);
    }
}

std::uint32_t X86Machine::load(const Operand& operand, int bytes) const {
    if (operand.is_register) {
        return get_reg(static_cast<int>(operand.location), bytes);
    }
    if (load_hook_ && !in_stack(operand.location)) {
        load_hook_(operand.location);
    }
    return read_value(operand.location, bytes);
}

void X86Machine::store(const Operand& operand, std::uint32_t value, int bytes) {
    if (operand.is_register) {
        set_reg(static_cast<int>(operand.location), value, bytes);
    } else {
        write_value(operand.location, value, bytes);
    }
}

void X86Machine::push(std::uint32_t value) {
    regs_[ESP] -= 4;
    write_value(regs_[ESP], value, 4);
}

std::uint32_t X86Machine::pop() {
    const auto value = read_value(regs_[ESP], 4);
    regs_[ESP] += 4;
    return value;
}

std::uint32_t X86Machine::alu(int operation, std::uint32_t a, std::uint32_t b, int bytes) {
    const auto mask = mask_of(bytes);
    const auto sign = sign_of(bytes);
    a &= mask;
    b &= mask;
    std::uint32_t result = 0;
    switch (operation) {
    case Add:
    case Adc: {
        const std::uint64_t wide = std::uint64_t{a} + b + (operation == Adc && carry_ ? 1 : 0);
        result = static_cast<std::uint32_t>(wide) & mask;
        carry_ = wide > mask;
        overflow_ = ((a ^ result) & (b ^ result) & sign) != 0;
        break;
    }
    case Sbb:
    case Sub:
    case Cmp: {
        const std::uint64_t subtrahend = std::uint64_t{b} + (operation == Sbb && carry_ ? 1 : 0);
        result = static_cast<std::uint32_t>(a - subtrahend) & mask;
        carry_ = a < subtrahend;
        overflow_ = ((a ^ b) & (a ^ result) & sign) != 0;
        break;
    }
    default:
        result = operation == Or ? a | b : operation == And ? a & b : a ^ b;
        carry_ = false;
        overflow_ = false;
    }
    zero_ = result == 0;
    sign_ = (result & sign) != 0;
    parity_ = even_parity(result);
    return result;
}

// INC and DEC leave the carry flag as it is.
std::uint32_t X86Machine::one_more_or_less(std::uint32_t value, bool less, int bytes) {
    const bool carry = carry_;
    const auto result = alu(less ? Sub : Add, value, 1, bytes);
    carry_ = carry;
    return result;
}

std::uint32_t X86Machine::shift(int operation, std::uint32_t value, std::uint32_t count, int bytes) {
    const auto bits = static_cast<std::uint32_t>(bytes * 8);
    const auto mask = mask_of(bytes);
    value &= mask;
    count &= 31;
    if (count == 0) {
        return value;
    }
    std::uint32_t result = 0;
    switch (operation) {
    case 4:
    case 6:
        carry_ = count <= bits && ((value >> (bits - count)) & 1) != 0;
        result = (value << count) & mask;
        break;
    case 5:
        carry_ = ((value >> (count - 1)) & 1) != 0;
        result = value >> count;
        break;
    case 7: {
        const auto extended = static_cast<std::int32_t>(sign_extend(value, bytes));
        carry_ = ((extended >> (count - 1)) & 1) != 0;
        result = static_cast<std::uint32_t>(extended >> count) & mask;
        break;
    }
    default:
        unsupported();
    }
    zero_ = result == 0;
    sign_ = (result & sign_of(bytes)) != 0;
    parity_ = even_parity(result);
    return result;
}

bool X86Machine::condition(int code) const {
    bool holds = false;
    switch (code >> 1) {
    case 0: holds = overflow_; break;
    case 1: holds = carry_; break;
    case 2: holds = zero_; break;
    case 3: holds = carry_ || zero_; break;
    case 4: holds = sign_; break;
    case 5: holds = parity_; break;
    case 6: holds = sign_ != overflow_; break;
    case 7: holds = zero_ || sign_ != overflow_; break;
    default: unsupported();
    }
    return (code & 1) != 0 ? !holds : holds;
}

void X86Machine::step() {
    instruction_ = eip_;
    int operand_bytes = 4;
    std::uint8_t repeat = 0;
    std::uint8_t opcode = 0;
    for (;;) {
        opcode = static_cast<std::uint8_t>(fetch(1));
        if (opcode == 0x66) {
            operand_bytes = 2;
        } else if (opcode == 0xF2 || opcode == 0xF3) {
            repeat = opcode;
        } else {
            break;
        }
    }
    const int bytes = (opcode & 1) != 0 ? operand_bytes : 1;
    const bool on_the_stack = (opcode >= 0x50 && opcode <= 0x5F) || opcode == 0x68 || opcode == 0x6A;
    if (operand_bytes == 2 && (on_the_stack || opcode == 0x99)) {
        unsupported();
    }

    // 00-3F: eight arithmetic operations, each in six operand forms.
    if (opcode < 0x40 && (opcode & 7) < 6) {
        const int operation = opcode >> 3;
        if ((opcode & 7) < 4) {
            const auto modrm = decode_modrm();
            const Operand reg{true, static_cast<std::uint32_t>(modrm.reg)};
            const bool to_register = (opcode & 2) != 0;
            const Operand& destination = to_register ? reg : modrm.rm;
            const Operand& source = to_register ? modrm.rm : reg;
            const auto result = alu(operation, load(destination, bytes), load(source, bytes), bytes);
            if (operation != Cmp) {
                store(destination, result, bytes);
            }
        } else {
            const auto result = alu(operation, get_reg(EAX, bytes), fetch(bytes), bytes);
            if (operation != Cmp) {
                set_reg(EAX, result, bytes);
            }
        }
        return;
    }
    if (opcode >= 0x40 && opcode <= 0x4F) {
        const int index = opcode & 7;
        set_reg(index, one_more_or_less(get_reg(index, operand_bytes), opcode >= 0x48, operand_bytes), operand_bytes);
        return;
    }
    if (opcode >= 0x50 && opcode <= 0x57) {
        push(regs_[opcode & 7]);
        return;
    }
    if (opcode >= 0x58 && opcode <= 0x5F) {
        regs_[opcode & 7] = pop();
        return;
    }
    if (opcode >= 0x70 && opcode <= 0x7F) {
        const auto offset = fetch_signed8();
        if (condition(opcode & 15)) {
            eip_ += offset;
        }
        return;
    }
    if (opcode >= 0xB0 && opcode <= 0xB7) {
        set_reg(opcode & 7, fetch(1), 1);
        return;
    }
    if (opcode >= 0xB8 && opcode <= 0xBF) {
        set_reg(opcode & 7, fetch(operand_bytes), operand_bytes);
        return;
    }
    if (opcode >= 0xD8 && opcode <= 0xDF) {
        floating_point(opcode);
        return;
    }

    switch (opcode) {
    case 0x0F: {
        const auto second = fetch(1);
        if (second >= 0x80 && second <= 0x8F) {
            const auto offset = fetch(4);
            if (condition(static_cast<int>(second & 15))) {
                eip_ += offset;
            }
        } else if (second >= 0x90 && second <= 0x9F) {
            const auto modrm = decode_modrm();
            store(modrm.rm, condition(static_cast<int>(second & 15)) ? 1 : 0, 1);
        } else if (second == 0xB6 || second == 0xB7 || second == 0xBE || second == 0xBF) {
            const int source_bytes = (second & 1) != 0 ? 2 : 1;
            const auto modrm = decode_modrm();
            const auto value = load(modrm.rm, source_bytes);
            set_reg(modrm.reg, second >= 0xBE ? sign_extend(value, source_bytes) : value, operand_bytes);
        } else if (second == 0xAF) {
            const auto modrm = decode_modrm();
            const auto a = static_cast<std::int32_t>(sign_extend(get_reg(modrm.reg, operand_bytes), operand_bytes));
            const auto b = static_cast<std::int32_t>(sign_extend(load(modrm.rm, operand_bytes), operand_bytes));
            const std::int64_t product = std::int64_t{a} * b;
            const auto result = static_cast<std::uint32_t>(product) & mask_of(operand_bytes);
            carry_ = product != static_cast<std::int32_t>(sign_extend(result, operand_bytes));
            overflow_ = carry_;
            set_reg(modrm.reg, result, operand_bytes);
        } else {
            unsupported();
        }
        return;
    }
    case 0x68:
        push(fetch(4));
        return;
    case 0x6A:
        push(fetch_signed8());
        return;
    case 0x69:
    case 0x6B: {
        const auto modrm = decode_modrm();
        const auto a = static_cast<std::int32_t>(sign_extend(load(modrm.rm, operand_bytes), operand_bytes));
        const auto b = static_cast<std::int32_t>(opcode == 0x69 ? sign_extend(fetch(operand_bytes), operand_bytes)
                                                                : fetch_signed8());
        const std::int64_t product = std::int64_t{a} * b;
        const auto result = static_cast<std::uint32_t>(product) & mask_of(operand_bytes);
        carry_ = product != static_cast<std::int32_t>(sign_extend(result, operand_bytes));
        overflow_ = carry_;
        set_reg(modrm.reg, result, operand_bytes);
        return;
    }
    case 0x80:
    case 0x81:
    case 0x83: {
        const auto modrm = decode_modrm();
        const auto immediate = opcode == 0x81 ? fetch(bytes) : fetch_signed8();
        const auto result = alu(modrm.reg, load(modrm.rm, bytes), immediate, bytes);
        if (modrm.reg != Cmp) {
            store(modrm.rm, result, bytes);
        }
        return;
    }
    case 0x84:
    case 0x85: {
        const auto modrm = decode_modrm();
        alu(And, load(modrm.rm, bytes), get_reg(modrm.reg, bytes), bytes);
        return;
    }
    case 0x88:
    case 0x89: {
        const auto modrm = decode_modrm();
        store(modrm.rm, get_reg(modrm.reg, bytes), bytes);
        return;
    }
    case 0x8A:
    case 0x8B: {
        const auto modrm = decode_modrm();
        set_reg(modrm.reg, load(modrm.rm, bytes), bytes);
        return;
    }
    case 0x8D: {
        const auto modrm = decode_modrm();
        if (modrm.rm.is_register) {
            unsupported();
        }
        set_reg(modrm.reg, modrm.rm.location, operand_bytes);
        return;
    }
    case 0x90:
    case 0x9B:
        return;
    case 0x99:
        regs_[EDX] = (regs_[EAX] & 0x80000000u) != 0 ? 0xFFFFFFFFu : 0;
        return;
    case 0xA0:
    case 0xA1:
        set_reg(EAX, read_value(fetch(4), bytes), bytes);
        return;
    case 0xA2:
    case 0xA3:
        write_value(fetch(4), get_reg(EAX, bytes), bytes);
        return;
    case 0xA4:
    case 0xA5:
    case 0xAA:
    case 0xAB:
    case 0xAE:
    case 0xAF:
        string_operation(opcode, repeat, operand_bytes);
        return;
    case 0xA8:
    case 0xA9:
        alu(And, get_reg(EAX, bytes), fetch(bytes), bytes);
        return;
    case 0xC0:
    case 0xC1:
    case 0xD0:
    case 0xD1:
    case 0xD2:
    case 0xD3: {
        const auto modrm = decode_modrm();
        const auto count = opcode < 0xD0 ? fetch(1) : opcode < 0xD2 ? 1 : get_reg(ECX, 1);
        store(modrm.rm, shift(modrm.reg, load(modrm.rm, bytes), count, bytes), bytes);
        return;
    }
    case 0xC2: {
        const auto released = fetch(2);
        eip_ = pop();
        regs_[ESP] += released;
        return;
    }
    case 0xC3:
        eip_ = pop();
        return;
    case 0xC6:
    case 0xC7: {
        const auto modrm = decode_modrm();
        if (modrm.reg != 0) {
            unsupported();
        }
        store(modrm.rm, fetch(bytes), bytes);
        return;
    }
    case 0xC9:
        regs_[ESP] = regs_[EBP];
        regs_[EBP] = pop();
        return;
    case 0xE8: {
        const auto offset = fetch(4);
        call_routine(eip_ + offset);
        return;
    }
    case 0xE9: {
        const auto offset = fetch(4);
        eip_ += offset;
        return;
    }
    case 0xEB: {
        const auto offset = fetch_signed8();
        eip_ += offset;
        return;
    }
    case 0xFE:
    case 0xFF: {
        const auto modrm = decode_modrm();
        if (modrm.reg == 0 || modrm.reg == 1) {
            store(modrm.rm, one_more_or_less(load(modrm.rm, bytes), modrm.reg == 1, bytes), bytes);
        } else if (bytes != 4) {
            unsupported();
        } else if (modrm.reg == 2) {
            call_routine(load(modrm.rm, 4));
        } else if (modrm.reg == 4) {
            eip_ = load(modrm.rm, 4);
        } else if (modrm.reg == 6) {
            push(load(modrm.rm, 4));
        } else {
            unsupported();
        }
        return;
    }
    case 0xF6:
    case 0xF7: {
        const auto modrm = decode_modrm();
        const auto value = load(modrm.rm, bytes);
        if (modrm.reg == 0) {
            alu(And, value, fetch(bytes), bytes);
        } else if (modrm.reg == 2) {
            store(modrm.rm, ~value, bytes);
        } else if (modrm.reg == 3) {
            store(modrm.rm, alu(Sub, 0, value, bytes), bytes);
        } else if (modrm.reg == 4 || modrm.reg == 5) {
            multiply(value, bytes, modrm.reg == 5);
        } else if (modrm.reg == 6 || modrm.reg == 7) {
            divide(value, bytes, modrm.reg == 7);
        } else {
            unsupported();
        }
        return;
    }
    default:
        unsupported();
    }
}

void X86Machine::multiply(std::uint32_t factor, int bytes, bool is_signed) {
    if (bytes != 4) {
        unsupported();
    }
    const auto product = is_signed ? static_cast<std::uint64_t>(std::int64_t{static_cast<std::int32_t>(regs_[EAX])} *
                                                                std::int64_t{static_cast<std::int32_t>(factor)})
                                   : std::uint64_t{regs_[EAX]} * std::uint64_t{factor};
    regs_[EAX] = static_cast<std::uint32_t>(product);
    regs_[EDX] = static_cast<std::uint32_t>(product >> 32);
    const std::uint32_t nothing_above = is_signed && (regs_[EAX] & 0x80000000u) != 0 ? 0xFFFFFFFFu : 0;
    carry_ = overflow_ = regs_[EDX] != nothing_above;
}

void X86Machine::call_routine(std::uint32_t target) {
    if (call_hook_ && call_hook_(*this, target)) {
        return;
    }
    push(eip_);
    eip_ = target;
}

void X86Machine::divide(std::uint32_t divisor, int bytes, bool is_signed) {
    if (bytes != 4) {
        unsupported();
    }
    const auto dividend = std::uint64_t{regs_[EDX]} << 32 | regs_[EAX];
    const auto no_quotient = FormatError("x86: a division without a quotient");
    if (divisor == 0) {
        throw no_quotient;
    }
    if (is_signed) {
        const auto by = std::int64_t{static_cast<std::int32_t>(divisor)};
        const auto of = static_cast<std::int64_t>(dividend);
        // INT64_MIN / -1 overflows in C++.
        if (of == std::numeric_limits<std::int64_t>::min() && by == -1) {
            throw no_quotient;
        }
        const auto quotient = of / by;
        if (quotient < std::numeric_limits<std::int32_t>::min() || quotient > std::numeric_limits<std::int32_t>::max()) {
            throw no_quotient;
        }
        regs_[EAX] = static_cast<std::uint32_t>(quotient);
        regs_[EDX] = static_cast<std::uint32_t>(of % by);
    } else {
        if (dividend / divisor > std::numeric_limits<std::uint32_t>::max()) {
            throw no_quotient;
        }
        regs_[EAX] = static_cast<std::uint32_t>(dividend / divisor);
        regs_[EDX] = static_cast<std::uint32_t>(dividend % divisor);
    }
}

void X86Machine::string_operation(std::uint8_t opcode, std::uint8_t repeat, int operand_bytes) {
    const int bytes = (opcode & 1) != 0 ? operand_bytes : 1;
    const auto advance = static_cast<std::uint32_t>(bytes);
    const int kind = opcode & 0xFE;
    if (repeat != 0 && regs_[ECX] == 0) {
        return;
    }

    const auto start = regs_[EDI];
    for (;;) {
        if (kind == 0xA4) {
            write_value(regs_[EDI], read_value(regs_[ESI], bytes), bytes);
            regs_[ESI] += advance;
        } else if (kind == 0xAA) {
            write_value(regs_[EDI], get_reg(EAX, bytes), bytes);
        } else {
            alu(Cmp, get_reg(EAX, bytes), read_value(regs_[EDI], bytes), bytes);
        }
        regs_[EDI] += advance;
        if (repeat == 0 || --regs_[ECX] == 0) {
            break;
        }
        // REPNE stops on a match, REPE on a mismatch.
        if (kind == 0xAE && (repeat == 0xF2) == zero_) {
            break;
        }
    }
    if (kind == 0xAA && repeat != 0) {
        fills_.push_back({start, regs_[EDI] - start, get_reg(EAX, bytes)});
    }
}

void X86Machine::floating_point(std::uint8_t opcode) {
    if ((read8(eip_) >> 6) == 3) {
        float_registers(opcode, static_cast<std::uint8_t>(fetch(1)));
        return;
    }

    const auto modrm = decode_modrm();
    const auto address = modrm.rm.location;
    const auto low = read_value(address, 4);
    const auto eight_bytes = [&] { return std::uint64_t{low} | std::uint64_t{read_value(address + 4, 4)} << 32; };
    const auto as_double = [&] { return std::bit_cast<double>(eight_bytes()); };
    double operand = 0.0;
    switch (opcode) {
    case 0xD9:
        if (modrm.reg == 0) {
            float_push(std::bit_cast<float>(low));
        } else if (modrm.reg == 2) {
            write_value(address, std::bit_cast<std::uint32_t>(static_cast<float>(float_at(0))), 4);
        } else if (modrm.reg == 3) {
            write_value(address, std::bit_cast<std::uint32_t>(static_cast<float>(float_pop())), 4);
        } else if (modrm.reg == 5) {
            float_control_ = static_cast<std::uint16_t>(low);
        } else if (modrm.reg == 7) {
            write_value(address, float_control_, 2);
        } else {
            unsupported();
        }
        return;
    case 0xDF:
        if (modrm.reg == 5) {
            float_push(static_cast<double>(static_cast<std::int64_t>(eight_bytes())));
        } else if (modrm.reg == 7) {
            const double integral = rounded(float_pop(), float_control_);
            // NaN fails this comparison too.
            if (!(std::abs(integral) < 0x1p63)) {
                throw FormatError("x86: a number that is too large for an integer");
            }
            const auto bits = static_cast<std::uint64_t>(static_cast<std::int64_t>(integral));
            write_value(address, static_cast<std::uint32_t>(bits), 4);
            write_value(address + 4, static_cast<std::uint32_t>(bits >> 32), 4);
        } else {
            unsupported();
        }
        return;
    case 0xDB:
        if (modrm.reg == 0) {
            float_push(static_cast<std::int32_t>(low));
        } else if (modrm.reg == 2 || modrm.reg == 3) {
            const double integral = rounded(float_at(0), float_control_);
            // NaN fails this comparison too.
            if (!(std::abs(integral) < 0x1p31)) {
                throw FormatError("x86: a number that is too large for an integer");
            }
            write_value(address, static_cast<std::uint32_t>(static_cast<std::int32_t>(integral)), 4);
            if (modrm.reg == 3) {
                float_pop();
            }
        } else {
            unsupported();
        }
        return;
    case 0xDD:
        if (modrm.reg == 0) {
            float_push(as_double());
        } else if (modrm.reg == 2 || modrm.reg == 3) {
            const auto bits = std::bit_cast<std::uint64_t>(float_at(0));
            write_value(address, static_cast<std::uint32_t>(bits), 4);
            write_value(address + 4, static_cast<std::uint32_t>(bits >> 32), 4);
            if (modrm.reg == 3) {
                float_pop();
            }
        } else {
            unsupported();
        }
        return;
    case 0xD8:
        operand = std::bit_cast<float>(low);
        break;
    case 0xDA:
        operand = static_cast<std::int32_t>(low);
        break;
    case 0xDC:
        operand = as_double();
        break;
    default:
        unsupported();
    }

    if (modrm.reg == 2 || modrm.reg == 3) {
        float_compare(float_at(0), operand);
        if (modrm.reg == 3) {
            float_pop();
        }
        return;
    }
    float_at(0) = float_operation(modrm.reg, float_at(0), operand).value();
}

// The register forms (ModR/M mod 3): `second` picks the operation and the register ST(i).
void X86Machine::float_registers(std::uint8_t opcode, std::uint8_t second) {
    const int operation = (second >> 3) & 7;
    const std::size_t other = second & 7;
    if (opcode == 0xD9 && second == 0xEE) {
        float_push(0.0);
    } else if (opcode == 0xD9 && second == 0xE8) {
        float_push(1.0);
    } else if (opcode == 0xD9 && second == 0xE0) {
        float_at(0) = -float_at(0);
    } else if (opcode == 0xD9 && second == 0xE1) {
        float_at(0) = std::abs(float_at(0));
    } else if (opcode == 0xD9 && second == 0xFA) {
        float_at(0) = std::sqrt(float_at(0));
    } else if (opcode == 0xD9 && second == 0xFE) {
        float_at(0) = std::sin(float_at(0));
    } else if (opcode == 0xD9 && second == 0xFF) {
        float_at(0) = std::cos(float_at(0));
    } else if (opcode == 0xD9 && operation == 0) {
        float_push(float_at(other));
    } else if (opcode == 0xD9 && operation == 1) {
        std::swap(float_at(0), float_at(other));
    } else if (opcode == 0xDD && (operation == 2 || operation == 3)) {
        float_at(other) = float_at(0);
        if (operation == 3) {
            float_pop();
        }
    } else if (opcode == 0xDD && (operation == 4 || operation == 5)) {
        float_compare(float_at(0), float_at(other));
        if (operation == 5) {
            float_pop();
        }
    } else if (opcode == 0xDF && second == 0xE0) {
        set_reg(EAX, float_status_, 2);
    } else if (opcode == 0xDE && second == 0xD9) {
        float_compare(float_at(0), float_at(1));
        float_pop();
        float_pop();
    } else if (opcode == 0xD8 && (operation == 2 || operation == 3)) {
        float_compare(float_at(0), float_at(other));
        if (operation == 3) {
            float_pop();
        }
    } else if (opcode == 0xD8 || opcode == 0xDC || opcode == 0xDE) {
        // DC and DE put the result in ST(i), where the plain and reversed forms of
        // subtraction and of division trade places.
        const auto result = float_operation(operation, float_at(0), float_at(other));
        if (!result) {
            unsupported();
        }
        float_at(opcode == 0xD8 ? 0 : other) = *result;
        if (opcode == 0xDE) {
            float_pop();
        }
    } else {
        unsupported();
    }
}

void X86Machine::float_compare(double top, double operand) {
    float_status_ = top > operand ? 0 : top < operand ? float_below : top == operand ? float_equal : float_unordered;
}

void X86Machine::float_push(double value) {
    if (float_stack_.size() == float_stack_depth) {
        throw FormatError("x86: floating-point stack overflow");
    }
    float_stack_.push_back(value);
}

double X86Machine::float_pop() {
    if (float_stack_.empty()) {
        throw FormatError("x86: floating-point stack underflow");
    }
    const double value = float_stack_.back();
    float_stack_.pop_back();
    return value;
}

double& X86Machine::float_at(std::size_t depth) {
    if (depth >= float_stack_.size()) {
        throw FormatError("x86: floating-point stack underflow");
    }
    return float_stack_[float_stack_.size() - 1 - depth];
}

void X86Machine::unsupported() const {
    char text[80];
    std::snprintf(text, sizeof text, "x86: unsupported instruction at %08x (first byte %02x)",
                  static_cast<unsigned>(instruction_), static_cast<unsigned>(read8(instruction_)));
    throw FormatError(text);
}

} // namespace odl::importer
