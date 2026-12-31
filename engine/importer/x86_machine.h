#pragma once

#include "engine/formats/byte_reader.h"
#include "engine/importer/pe_image.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace odl::importer {

// A routine read an address that is not in the image, not on the stack and not mapped.
class X86MissingMemory : public formats::FormatError {
public:
    explicit X86MissingMemory(std::uint32_t missing_address);

    std::uint32_t address;
};

// Emulates the subset of 32-bit x86 that the game's table-building routines use. Any other instruction
// throws a FormatError that names it.
class X86Machine {
public:
    enum Register { EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI };

    struct Fill {
        std::uint32_t address = 0;
        std::uint32_t size = 0;
        std::uint32_t value = 0;
    };

    // A hook returns false to let the call run.
    using CallHook = std::function<bool(X86Machine&, std::uint32_t target)>;
    using StoreHook = std::function<void(std::uint32_t address, std::uint32_t value)>;
    using LoadHook = std::function<void(std::uint32_t address)>;

    explicit X86Machine(const PeImage& image);

    // Runs the function at `entry`, without arguments, until it returns. A machine can run
    // one function after another.
    void call(std::uint32_t entry, std::uint64_t step_limit);
    // For hooks: ends the run after the current instruction. The function is not unwound.
    void stop() { stopped_ = true; }
    // The address of the current instruction.
    std::uint32_t instruction() const { return instruction_; }

    // Runs `hook` on every CALL. A hook can stand in for the callee; it must then leave the registers and
    // the stack as the callee would have.
    void replace_calls(CallHook hook) { call_hook_ = std::move(hook); }
    // Runs `hook` after every four-byte store that an instruction makes outside the stack.
    void watch_stores(StoreHook hook) { store_hook_ = std::move(hook); }
    // Runs `hook` before every load from outside the stack through a memory operand.
    void watch_loads(LoadHook hook) { load_hook_ = std::move(hook); }
    // Makes the pages that hold a range readable and writable, zero-filled.
    void map(std::uint32_t address, std::uint32_t size);

    std::uint32_t reg(Register index) const { return regs_[index]; }
    void set_reg(Register index, std::uint32_t value) { regs_[index] = value; }
    std::vector<std::byte> read(std::uint32_t address, std::size_t size) const;
    std::uint32_t read_u32(std::uint32_t address) const { return read_value(address, 4); }
    // The zero-terminated text at `address`. Returns nothing if it is longer than `max_length` or runs into memory that
    // is not there.
    std::optional<std::string> text(std::uint32_t address, std::size_t max_length) const;
    // Like `text`, for the string that the pointer at `address` points to.
    std::optional<std::string> pointed_text(std::uint32_t address, std::size_t max_length) const;
    void write_u32(std::uint32_t address, std::uint32_t value);
    // Every REP STOS that ran, in order.
    const std::vector<Fill>& fills() const { return fills_; }
    // The x87 register stack, on which a routine returns a floating-point value.
    void float_push(double value);
    double float_pop();
    std::size_t float_depth() const { return float_stack_.size(); }

private:
    struct Operand {
        bool is_register = false;
        std::uint32_t location = 0;
    };
    struct ModRm {
        int reg = 0;
        Operand rm;
    };
    using Page = std::array<std::uint8_t, 4096>;

    std::uint8_t read8(std::uint32_t address) const;
    // The page to write `address` in, filled from the image when it is new.
    Page& written_page(std::uint32_t address);
    void write_bytes(std::uint32_t address, std::uint32_t value, std::uint32_t bytes);
    std::uint32_t read_value(std::uint32_t address, int bytes) const;
    void write_value(std::uint32_t address, std::uint32_t value, int bytes);

    std::uint32_t fetch(int bytes);
    std::uint32_t fetch_signed8();
    ModRm decode_modrm();

    std::uint32_t get_reg(int index, int bytes) const;
    void set_reg(int index, std::uint32_t value, int bytes);
    std::uint32_t load(const Operand& operand, int bytes) const;
    void store(const Operand& operand, std::uint32_t value, int bytes);
    void push(std::uint32_t value);
    std::uint32_t pop();

    std::uint32_t alu(int operation, std::uint32_t a, std::uint32_t b, int bytes);
    std::uint32_t one_more_or_less(std::uint32_t value, bool less, int bytes);
    std::uint32_t shift(int operation, std::uint32_t value, std::uint32_t count, int bytes);
    bool condition(int code) const;

    void step();
    void string_operation(std::uint8_t opcode, std::uint8_t repeat, int operand_bytes);
    void call_routine(std::uint32_t target);
    void multiply(std::uint32_t factor, int bytes, bool is_signed);
    void divide(std::uint32_t divisor, int bytes, bool is_signed);
    void floating_point(std::uint8_t opcode);
    void float_registers(std::uint8_t opcode, std::uint8_t second);
    void float_compare(double top, double operand);
    double& float_at(std::size_t depth);
    [[noreturn]] void unsupported() const;

    const PeImage& image_;
    std::unordered_map<std::uint32_t, std::unique_ptr<Page>> pages_;
    std::unordered_set<std::uint32_t> mapped_pages_;
    CallHook call_hook_;
    StoreHook store_hook_;
    LoadHook load_hook_;
    std::array<std::uint32_t, 8> regs_{};
    std::uint32_t eip_ = 0;
    std::uint32_t instruction_ = 0;
    bool carry_ = false;
    bool zero_ = false;
    bool sign_ = false;
    bool overflow_ = false;
    bool parity_ = false;
    bool stopped_ = false;
    std::vector<double> float_stack_;
    std::uint16_t float_status_ = 0;
    // Round to nearest, 53 bits of precision: what the game runs with.
    std::uint16_t float_control_ = 0x027F;
    std::vector<Fill> fills_;
};

} // namespace odl::importer
