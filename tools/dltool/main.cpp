#include "odl/formats/al_texture.h"
#include "odl/formats/code_file.h"
#include "odl/formats/io.h"
#include "odl/formats/npc_pak.h"
#include "odl/formats/npc_script.h"
#include "odl/formats/string_table.h"
#include "odl/formats/text_pak.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace odl::formats;

namespace {

void write_file(const fs::path& path, std::span<const std::byte> bytes) {
    std::ofstream stream(path, std::ios::binary);
    stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!stream) {
        throw std::runtime_error("cannot write " + path.string());
    }
}

void write_tga(const fs::path& path, std::uint32_t width, std::uint32_t height, std::span<const std::byte> bgra) {
    const auto low = [](std::uint32_t value) { return static_cast<std::byte>(value & 0xFF); };
    const auto high = [](std::uint32_t value) { return static_cast<std::byte>((value >> 8) & 0xFF); };
    // Uncompressed true-colour, 32 bits, top-left origin, 8 alpha bits.
    std::vector<std::byte> file = {
        std::byte{0}, std::byte{0}, std::byte{2},  std::byte{0},    std::byte{0}, std::byte{0},
        std::byte{0}, std::byte{0}, std::byte{0},  std::byte{0},    std::byte{0}, std::byte{0},
        low(width),   high(width),  low(height),   high(height),    std::byte{32}, std::byte{0x28},
    };
    file.insert(file.end(), bgra.begin(), bgra.end());
    write_file(path, file);
}

int cmd_strings(std::span<const std::string> args) {
    const auto data = read_file(args[0]);
    for (const auto& entry : StringTable::parse(data).entries) {
        std::cout << entry.id << '\t' << entry.text << '\n';
    }
    return 0;
}

int cmd_textpak(std::span<const std::string> args) {
    const auto data = read_file(args[0]);
    for (const auto& entry : TextPak::parse(data).entries) {
        std::cout << entry.id << '\t' << entry.text << '\n';
    }
    return 0;
}

int cmd_npcpak(std::span<const std::string> args) {
    const auto data = read_file(args[0]);
    const auto pak = NpcPak::parse(data);
    std::cout << pak.slots.size() << " slots, room for " << pak.script_capacity() << " scripts, "
              << pak.global_keywords().size() << " global keywords\n";
    for (std::size_t script = 1; script <= pak.script_capacity(); ++script) {
        if (!pak.bytecode(script).empty()) {
            std::cout << script << '\t' << pak.bytecode(script).size() << " bytes\t" << pak.messages(script).size()
                      << " messages\t" << pak.keywords(script).size() << " keywords\n";
        }
    }
    return 0;
}

int cmd_npcscript(std::span<const std::string> args) {
    if (args.size() < 2) {
        throw std::runtime_error("npcscript needs a script number");
    }
    const auto data = read_file(args[0]);
    const auto pak = NpcPak::parse(data);
    const auto script = static_cast<std::size_t>(std::stoul(args[1]));
    if (script < 1 || script > pak.script_capacity()) {
        throw std::runtime_error("script number out of range");
    }
    if (args.size() > 2) {
        write_file(args[2], pak.bytecode(script));
    }
    std::cout << "bytecode: " << pak.bytecode(script).size() << " bytes\n";
    const auto print = [](std::string_view title, const std::vector<std::string>& strings) {
        std::cout << title << ":\n";
        for (std::size_t i = 0; i < strings.size(); ++i) {
            std::cout << "  " << i << '\t' << strings[i] << '\n';
        }
    };
    print("keywords", pak.keywords(script));
    print("messages", pak.messages(script));
    return 0;
}

int cmd_npcdis(std::span<const std::string> args) {
    if (args.size() < 2) {
        throw std::runtime_error("npcdis needs a script number");
    }
    const auto data = read_file(args[0]);
    const auto pak = NpcPak::parse(data);
    const auto script = static_cast<std::size_t>(std::stoul(args[1]));
    if (script < 1 || script > pak.script_capacity()) {
        throw std::runtime_error("script number out of range");
    }
    CodeFile listing;
    if (args.size() > 2) {
        const auto listing_data = read_file(args[2]);
        listing = CodeFile::parse(listing_data);
    }

    const auto messages = pak.messages(script);
    const auto keywords = pak.keywords(script);
    auto line = listing.lines.begin();
    for (const auto& instruction : disassemble_npc_script(pak.bytecode(script))) {
        for (; line != listing.lines.end() && line->bytecode_offset <= instruction.offset; ++line) {
            std::printf("      ; %s\n", line->text.c_str());
        }
        std::printf("%04X  %s\n", instruction.offset, format_npc_instruction(instruction, messages, keywords).c_str());
    }
    return 0;
}

int cmd_codefile(std::span<const std::string> args) {
    const auto data = read_file(args[0]);
    for (const auto& line : CodeFile::parse(data).lines) {
        std::printf("%06x  %s\n", line.bytecode_offset, line.text.c_str());
    }
    return 0;
}

int cmd_altex(std::span<const std::string> args) {
    const auto data = read_file(args[0]);
    const auto texture = AlTexture::parse(data);
    std::cout << texture.width << 'x' << texture.height << ", " << texture.frames.size() << " frame(s), "
              << texture.bytes_per_pixel() * 8 << " bits per pixel\n";
    if (args.size() > 1) {
        fs::create_directories(args[1]);
        const auto stem = fs::path(args[0]).stem().string();
        for (std::size_t i = 0; i < texture.frames.size(); ++i) {
            char suffix[32];
            std::snprintf(suffix, sizeof suffix, "_%03zu.tga", i);
            write_tga(fs::path(args[1]) / (stem + suffix), texture.width, texture.height,
                      texture.frame_as_bgra8888(i));
        }
    }
    return 0;
}

struct Command {
    std::string_view name;
    std::string_view usage;
    std::string_view summary;
    int (*run)(std::span<const std::string>);
};

constexpr Command commands[] = {
    {"strings", "<file>", "List a string table (D6STRING.DAT, iname.dat, mname.dat, pname.dat)", cmd_strings},
    {"textpak", "<file>", "List a text pak (TEXTPAK.000, QUESTTEXT.PAK)", cmd_textpak},
    {"npcpak", "<file>", "List the scripts stored in NPCDATA.PAK", cmd_npcpak},
    {"npcscript", "<file> <number> [bytecode-out]", "Show one script's keywords and messages, optionally saving its bytecode",
     cmd_npcscript},
    {"npcdis", "<file> <number> [codefile]", "Disassemble one script, optionally interleaved with its source listing",
     cmd_npcdis},
    {"codefile", "<file>", "Print an npccode/CODEFILE.NNN listing with bytecode offsets", cmd_codefile},
    {"altex", "<file> [out-dir]", "Describe an .al8/.al4 texture, optionally exporting frames as TGA", cmd_altex},
};

int usage() {
    std::cerr << "usage: dltool <command> <args>\n\n";
    for (const auto& command : commands) {
        std::cerr << "  " << command.name << ' ' << command.usage << "\n      " << command.summary << '\n';
    }
    return 2;
}

} // namespace

int main(int argc, char** argv) {
    const std::vector<std::string> args(argv + std::min(argc, 2), argv + argc);
    if (argc < 3) {
        return usage();
    }
    for (const auto& command : commands) {
        if (command.name == argv[1]) {
            try {
                return command.run(args);
            } catch (const std::exception& error) {
                std::cerr << "dltool: " << error.what() << '\n';
                return 1;
            }
        }
    }
    return usage();
}
