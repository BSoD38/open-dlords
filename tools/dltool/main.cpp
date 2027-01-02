#include "engine/data/action_table.h"
#include "engine/data/animation_sound_table.h"
#include "engine/data/attachment_table.h"
#include "engine/data/body_table.h"
#include "engine/data/body_texture_table.h"
#include "engine/data/character_rules.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/data/model_table.h"
#include "engine/data/prop_light_table.h"
#include "engine/data/segment_table.h"
#include "engine/data/settings.h"
#include "engine/data/effect_table.h"
#include "engine/data/encounter_table.h"
#include "engine/data/font_table.h"
#include "engine/data/icon_table.h"
#include "engine/data/scene_rules.h"
#include "engine/data/sky_model_table.h"
#include "engine/data/spell_table.h"
#include "engine/data/sprite_kind_table.h"
#include "engine/data/texture_rules.h"
#include "engine/formats/al_texture.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/code_file.h"
#include "engine/formats/configuration.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/font.h"
#include "engine/formats/io.h"
#include "engine/formats/npc_pak.h"
#include "engine/formats/npc_script.h"
#include "engine/formats/saved_game.h"
#include "engine/formats/string_table.h"
#include "engine/formats/text_pak.h"
#include "engine/importer/import.h"
#include "engine/importer/item_extraction.h"
#include "engine/importer/pe_image.h"

#include "arguments.h"
#include "gr2_commands.h"
#include "level_commands.h"
#include "scene_commands.h"
#include "terrain_commands.h"
#include "tga.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace odl::formats;

namespace {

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
    const auto script = number_argument(args[1], "the script");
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
    const auto script = number_argument(args[1], "the script");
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
        const auto stem = text_of(fs::path(args[0]).stem());
        for (std::size_t i = 0; i < texture.frames.size(); ++i) {
            char suffix[32];
            std::snprintf(suffix, sizeof suffix, "_%03zu.tga", i);
            write_tga(fs::path(args[1]) / (stem + suffix), texture.width, texture.height,
                      texture.frame_as_bgra8888(i));
        }
    }
    return 0;
}

int cmd_config(std::span<const std::string> args) {
    const auto data = read_file(args[0]);
    if (!same_ignoring_case(text_of(fs::path(args[0]).extension()), ".kbd")) {
        std::cout << odl::data::options_json(GameOptions::parse(data));
        return 0;
    }
    const auto script = KeyScript::parse(data);
    for (const auto& binding : script.bindings) {
        std::cout << "bind\t" << binding.key_name << '\t' << binding.command << '\n';
    }
    for (const auto& file : script.executes) {
        std::cout << "exec\t" << file << '\n';
    }
    for (const auto& words : script.others) {
        for (std::size_t i = 0; i < words.size(); ++i) {
            std::cout << (i == 0 ? "" : "\t") << words[i];
        }
        std::cout << '\n';
    }
    return 0;
}

void save_image(const fs::path& path, Image image) {
    for (std::size_t i = 0; i + 3 < image.rgba.size(); i += 4) {
        std::swap(image.rgba[i], image.rgba[i + 2]);
    }
    write_tga(path, image.width, image.height, image.rgba);
}

int cmd_font(std::span<const std::string> args) {
    const auto path = fs::absolute(args[0]);
    const auto data = read_file(path);
    const auto save = [&](Image image) { save_image(args[1], std::move(image)); };

    std::optional<BitmapFont> bitmap;
    try {
        bitmap = BitmapFont::parse(data);
    } catch (const FormatError&) {
    }
    if (!bitmap) {
        const auto font = AtlasFont::parse(data);
        std::cout << "atlas " << font.atlas.width << 'x' << font.atlas.height << ", " << font.glyphs.size()
                  << " glyphs\ncharacter\tx\ty\twidth\theight\tascent\n";
        for (const auto& glyph : font.glyphs) {
            std::cout << int{glyph.character} << '\t' << glyph.x << '\t' << glyph.y << '\t' << glyph.width << '\t'
                      << glyph.height << '\t' << glyph.ascent << '\n';
        }
        if (args.size() > 1) {
            save(font.atlas);
        }
        return 0;
    }

    std::cout << "cell " << bitmap->cell_width << 'x' << bitmap->height << ", "
              << (bitmap->kind == BitmapFont::Kind::Mask ? "mask" : "indexed") << ", spacing " << bitmap->spacing << ", "
              << bitmap->glyphs.size() << " glyphs\ncharacter\twidth\n";
    for (std::size_t character = 0; character < bitmap->glyphs.size(); ++character) {
        std::cout << character << '\t' << bitmap->glyphs[character].width << '\n';
    }
    if (args.size() > 1) {
        const auto beside = [&](const std::string& name) { return find_file_ignoring_case(path.parent_path(), name); };
        if (const auto p16 = beside(text_of(path.stem()) + ".p16")) {
            save(bitmap->sheet(FontPalette::parse(read_file(*p16))));
        } else if (const auto base = beside("DEEP6.PAL")) {
            save(bitmap->sheet(FontPalette::shades_of(read_file(*base))));
        } else {
            throw std::runtime_error("no .p16 of the font's name and no DEEP6.PAL beside it");
        }
    }
    return 0;
}

int cmd_table(std::span<const std::string> args) {
    if (args.size() != 2) {
        throw std::runtime_error("expected <npcs|lists|treasures|monsters|sounds|props> <file>");
    }
    const auto& kind = args[0];
    const auto data = read_file(args[1]);
    const auto each = [&data](std::size_t record_size, auto print) {
        const auto table = RecordTable::parse(data, record_size);
        for (std::size_t i = 1; i <= table.count(); ++i) {
            std::cout << i << '\t';
            print(table.record(i));
            std::cout << '\n';
        }
    };

    if (kind == "npcs") {
        each(NpcRecord::size, [](auto record) {
            const auto npc = NpcRecord::parse(record);
            std::cout << npc.name << "\tgold " << npc.gold << "\tstock treasures " << npc.stock_treasures[0] << ' '
                      << npc.stock_treasures[1] << "\tcapacity " << npc.stock_capacity;
        });
    } else if (kind == "lists") {
        each(TreasureListRecord::size, [](auto record) {
            const auto list = TreasureListRecord::parse(record);
            std::cout << list.name << '\t';
            for (const auto slot : list.slots) {
                std::cout << ' ' << slot;
            }
        });
    } else if (kind == "treasures") {
        each(TreasureRecord::size, [](auto record) {
            for (const auto& entry : TreasureRecord::parse(record).entries) {
                if (entry.kind == TreasureRecord::Empty) {
                    continue;
                }
                std::cout << ' ' << entry.chance << "% ";
                if (entry.kind == TreasureRecord::List) {
                    std::cout << "lists " << entry.lists[0] << '/' << entry.lists[1] << '/' << entry.lists[2] << " weights "
                              << entry.list_weights[0] << '/' << entry.list_weights[1];
                } else {
                    std::cout << (entry.kind == TreasureRecord::Gold         ? "gold "
                                  : entry.kind == TreasureRecord::Item       ? "item "
                                  : entry.kind == TreasureRecord::Experience ? "experience "
                                                                             : "kind? ")
                              << entry.roll.count << 'd' << entry.roll.sides << '+' << entry.roll.base;
                }
                std::cout << ';';
            }
        });
    } else if (kind == "monsters") {
        each(MonsterRecord::size, [](auto record) {
            const auto monster = MonsterRecord::parse(record);
            const auto roll = [](const Dice& dice) {
                std::cout << dice.count << 'd' << dice.sides << '+' << dice.base;
            };
            const auto list = [](std::string_view title, const auto& values) {
                std::cout << '\t' << title;
                for (const auto value : values) {
                    std::cout << ' ' << int{value};
                }
            };
            std::cout << monster.name << "\ttype " << monster.type << "\tnpc " << monster.npc << "\tbody type "
                      << monster.body_type << "\tflags " << std::hex << monster.flags << std::dec << "\thp ";
            roll(monster.hit_points);
            std::cout << "\texp " << monster.experience;
            list("attributes", monster.attributes);
            list("resistances", monster.resistances);
            std::cout << "\tattack " << monster.attack << "\tdefences " << monster.defences[0] << ' '
                      << monster.defences[1] << "\tweight " << monster.weight << "\tblood " << monster.blood
                      << "\tflies at " << monster.flying_height << "\tquest " << monster.quest << "\tdelay "
                      << monster.delay << "\tgroup ";
            roll(monster.group);
            std::cout << "\tcompanions " << monster.companions[0] << ' ' << monster.companions[1] << '@'
                      << monster.companion_chance << '%';
            const auto& chances = monster.chances;
            list("chances", std::array{chances.strike, chances.cast, chances.leap, chances.steal, chances.raise_shield,
                                       chances.step_aside, chances.step_back, chances.fly});
            std::cout << "\tnear spells";
            for (const auto& entry : monster.near_spells) {
                std::cout << ' ' << entry.spell << '<' << entry.range << '@' << int{entry.chance} << '%';
            }
            list("magic", monster.magic);
            list("spells", monster.spells);
            std::cout << "\ttreasures " << monster.treasures[0] << ' ' << monster.treasures[1] << "\tsounds "
                      << monster.sound_set << "\tgear";
            for (const auto& gear : monster.gear) {
                std::cout << ' ' << int{gear.placement} << ':' << gear.item << '@' << int{gear.chance} << '%';
            }
        });
    } else if (kind == "props") {
        each(PropRecord::size, [](auto record) {
            const auto prop = PropRecord::parse(record);
            std::cout << prop.name << "\tmodels " << prop.model << ' ' << prop.second_model << "\tflags " << std::hex
                      << prop.flags << std::dec << "\tradius " << prop.radius << "\theight " << prop.height
                      << "\tbreaking " << prop.breaking << "\tsound " << prop.sound << '<' << prop.sound_range
                      << "\temitter " << prop.emitter;
        });
    } else if (kind == "sounds") {
        each(MonsterSoundRecord::size, [](auto record) {
            const auto sounds = MonsterSoundRecord::parse(record);
            std::cout << sounds.name << '\t';
            for (std::size_t group = 0; group < sounds.groups.size(); ++group) {
                if (sounds.groups[group].sounds.empty()) {
                    continue;
                }
                std::cout << ' ' << group << ":";
                for (const auto sound : sounds.groups[group].sounds) {
                    std::cout << ' ' << sound;
                }
                std::cout << ';';
            }
        });
    } else {
        throw std::runtime_error("unknown table kind " + kind);
    }
    return 0;
}

int cmd_import(std::span<const std::string> args) {
    if (args.size() != 2) {
        throw std::runtime_error("expected <game-dir> <out-dir>");
    }
    if (!odl::importer::import_needed(args[0], args[1])) {
        std::cout << "already imported from this executable\n";
        return 0;
    }
    odl::importer::import_game(args[0], args[1]);
    for (const auto name : odl::importer::imported_files()) {
        std::cout << "wrote " << text_of(fs::path(args[1]) / name) << '\n';
    }
    return 0;
}

int cmd_items(std::span<const std::string> args) {
    if (args.size() > 2) {
        throw std::runtime_error("expected <items.odl> [iname.dat]");
    }
    const auto table = odl::data::ItemTable::parse(read_file(args[0]));
    StringTable names;
    if (args.size() == 2) {
        names = StringTable::parse(read_file(args[1]));
    }
    for (std::size_t number = 1; number <= table.count(); ++number) {
        const auto& item = table.item(number);
        if (!item.exists()) {
            continue;
        }
        const auto* name = names.find(static_cast<std::uint32_t>(number));
        std::cout << number << '\t' << (name != nullptr ? *name : "") << "\tcategory " << item.category << " kind "
                  << item.kind << "\tvalue " << item.value << "\tflags " << std::hex << item.flags << std::dec << '\n';
    }
    return 0;
}

int cmd_item(std::span<const std::string> args) {
    if (args.size() != 2) {
        throw std::runtime_error("expected <items.odl> <number>");
    }
    const auto table = odl::data::ItemTable::parse(read_file(args[0]));
    const auto& item = table.item(number_argument(args[1], "the item"));
    if (!item.exists()) {
        std::cout << "the game leaves this item number undefined\n";
        return 0;
    }
    const auto line = [](const char* label, auto value) { std::cout << label << ": " << +value << '\n'; };
    line("category", item.category);
    line("kind", item.kind);
    std::cout << "flags: " << std::hex << item.flags << "\nattack flags: " << item.attack_flags << std::dec << '\n';
    line("value", item.value);
    line("weight", item.weight);
    line("stance", item.stance);
    line("small icon", item.small_icon);
    line("icon", item.icon);
    line("worn icon", item.worn_icon);
    line("world model", item.world_model);
    line("body variant", item.body_variant);
    line("sound class", item.sound_class);
    line("blade shape", item.blade_shape);
    line("identify level", item.identify_level);
    line("durability", item.durability);
    line("quantity", item.quantity);
    line("charges per use", item.charges_per_use);
    line("recharge seconds", item.recharge_seconds);
    line("pickup text", item.pickup_text);
    std::cout << "pickup trigger: " << std::hex << item.pickup_trigger << std::dec << '\n';
    line("skill", item.skill);
    line("required skill level", item.required_skill_level);
    line("required strength", item.required_strength);
    line("level", item.level);
    line("invoke", item.invoke);
    line("use effect", item.use_effect);
    line("use parameter", item.use_parameter);
    line("use time ms", item.use_time_ms);
    line("cooldown ms", item.cooldown_ms);
    line("mana cost", item.mana_cost);
    line("reach", item.reach);
    line("medium range", item.medium_range);
    line("range", item.range);
    std::cout << "damage: " << item.damage.count << " d " << item.damage.sides << " + " << item.damage.base << '\n';
    for (const auto& hit : item.hit_effects) {
        if (hit.effect != 0) {
            std::cout << "hit effect: " << hit.effect << " chance " << hit.chance << " strength " << hit.strength << '\n';
        }
    }
    line("strike effect", item.strike_effect);
    line("charge type", item.charge_type);
    line("ammunition kind", item.ammunition_kind);
    line("projectile item", item.projectile_item);
    line("accuracy", item.accuracy);
    std::cout << "effective against: " << std::hex << item.effective_against << std::dec << '\n';
    line("armour", item.armour);
    line("armour bonus", item.armour_bonus);
    line("strike bonus", item.strike_bonus);
    line("parry bonus", item.parry_bonus);
    line("damage bonus percent", item.damage_bonus_percent);
    line("attack delay", item.attack_delay);
    line("influence bonus", item.influence_bonus);
    line("critical bonus", item.critical_bonus);
    line("power bonus", item.power_bonus);
    std::cout << "resistances:";
    for (const auto resistance : item.resistances) {
        std::cout << ' ' << +resistance;
    }
    std::cout << '\n';
    line("regeneration seconds", item.regeneration_seconds);
    line("quality", item.quality);
    line("min rolled quality", item.min_rolled_quality);
    return 0;
}

int cmd_segments(std::span<const std::string> args) {
    if (args.size() != 1) {
        throw std::runtime_error("expected <segments.odl>");
    }
    const auto table = odl::data::SegmentTable::parse(read_file(args[0]));
    const auto print_view = [](const odl::data::SegmentSettings& settings) {
        std::cout << "\tview " << settings.view_distance << "\tfog colour " << int{settings.fog_colour} << "\tfog "
                  << settings.fog_start << " to " << settings.fog_end << "\tdevice fog " << settings.device_fog_start
                  << " to " << settings.device_fog_end;
    };
    for (std::size_t number = 0; number < table.segments.size(); ++number) {
        if (const auto& settings = table.segments[number].settings) {
            std::cout << "segment " << number << '\t' << (settings->terrain ? "terrain" : "levels");
            print_view(*settings);
            std::cout << "\twater " << (settings->water_texture.empty() ? "-" : settings->water_texture) << '\n';
            const auto& encounters = table.segments[number].encounters;
            std::cout << "segment " << number << "\tencounters " << (encounters.on ? "on" : "off") << "\twait "
                      << encounters.wait << "\tdistance " << encounters.distance << "\tafter a fight "
                      << encounters.wait_after_fight << "\trest " << encounters.rest << '\n';
        }
        const auto print_arrival = [number](const std::string& entry, const odl::data::SegmentArrival& arrival) {
            std::cout << "segment " << number << "\tarrival " << entry << "\tat " << arrival.x << ' ' << arrival.y << ' '
                      << arrival.z << "\theading " << arrival.heading << '\n';
        };
        if (const auto& arrival = table.segments[number].arrival) {
            print_arrival("-", *arrival);
        }
        for (const auto& entry : table.segments[number].entries) {
            print_arrival(std::to_string(entry.number), entry.arrival);
        }
        const auto& levels = table.segments[number].levels;
        for (std::size_t i = 0; i < levels.size(); ++i) {
            const auto& level = levels[i];
            std::cout << "segment " << number << "\tlevel " << i + 1 << '\t' << level.name << "\tobjects " << level.objects
                      << "\tat " << level.x << ' ' << level.z << "\tfootprint " << level.min_x << ' ' << level.min_z
                      << " to " << level.min_x + level.width << ' ' << level.min_z + level.depth << '\n';
            if (level.settings) {
                std::cout << "segment " << number << "\tlevel " << i + 1 << "\tsettings";
                print_view(*level.settings);
                std::cout << '\n';
            }
        }
    }
    const auto print_colour = [](const odl::data::FogColour::Rgb& colour) {
        std::cout << int{colour[0]} << ' ' << int{colour[1]} << ' ' << int{colour[2]};
    };
    for (std::size_t rule = 0; rule < table.fog_colours.size(); ++rule) {
        std::cout << "fog colour " << rule << "\tnight ";
        print_colour(table.fog_colours[rule].night);
        std::cout << "\tday ";
        print_colour(table.fog_colours[rule].day);
        std::cout << '\n';
    }
    std::cout << "daylight by hour";
    for (const float share : table.daylight) {
        std::cout << ' ' << share;
    }
    std::cout << '\n';
    return 0;
}

int cmd_scene_rules(std::span<const std::string> args) {
    using odl::data::SceneRules;
    const auto rules = SceneRules::parse(read_file(args[0]));
    const auto print_hazards = [](const char* title, const std::vector<odl::data::Hazard>& hazards,
                                  std::span<const char* const> kinds) {
        std::cout << title << '\n';
        for (std::size_t row = 0; row < hazards.size(); ++row) {
            const auto& hazard = hazards[row];
            std::cout << "  " << row << '\t' << kinds[hazard.kind] << "\tlevel " << int{hazard.level} << '\t'
                      << hazard.damage.count << 'd' << hazard.damage.sides << '+' << hazard.damage.base << "\tevery "
                      << hazard.interval << " ms\n";
        }
    };
    const auto print_places = [](const char* title, std::span<const Vec3> places) {
        std::cout << title << '\n';
        for (const auto& place : places) {
            std::cout << "  " << place.x << ' ' << place.y << ' ' << place.z << '\n';
        }
    };
    constexpr std::array<const char*, odl::data::pool_kinds> pool_names{"heals", "hurts", "poisons"};
    constexpr std::array<const char*, odl::data::fire_kinds> fire_names{"burns", "heals", "burns at any distance",
                                                                        "poisons", "kills"};
    print_hazards("pools:", rules.pools, pool_names);
    print_hazards("fires:", rules.fires, fire_names);
    std::cout << "symbols of the traps by effect:\n";
    for (std::size_t effect = 1; effect < rules.trap_symbols.size(); ++effect) {
        std::cout << "  " << effect << '\t';
        for (std::size_t symbol = 0; symbol < SceneRules::symbols; ++symbol) {
            if ((rules.trap_symbols[effect] >> symbol & 1U) != 0) {
                std::cout << ' ' << symbol;
            }
        }
        std::cout << '\n';
    }
    std::cout << "beams:\n";
    for (std::size_t row = 0; row < rules.beams.size(); ++row) {
        const auto& beam = rules.beams[row];
        std::cout << "  " << row << "\thalf width " << beam.half_width << "\tcolour " << int{beam.colour[0]} << ' '
                  << int{beam.colour[1]} << ' ' << int{beam.colour[2]} << "\topacity " << int{beam.opacity} << '\n';
    }
    std::cout << "sounds of doors, for the movement and the arrival:\n";
    for (std::size_t row = 0; row < rules.door_sounds.size(); ++row) {
        std::cout << "  " << row << '\t' << rules.door_sounds[row].moving << '\t' << rules.door_sounds[row].arrival
                  << '\n';
    }
    print_places("chessmen, where they start:", rules.chess.men_start);
    print_places("the player before the board:", rules.chess.party_start);
    for (const auto& row : rules.chess.squares) {
        print_places("squares of a man:", row);
    }
    for (const auto& ladder : rules.ladders) {
        std::cout << "ladder of segment " << int{ladder.segment} << ", props";
        for (const auto prop : ladder.props) {
            std::cout << ' ' << prop.value;
        }
        print_places(": bottom, top and beside the top", std::array{ladder.bottom, ladder.top, ladder.top_exit});
    }
    std::cout << "passages, by segment, prop and string:\n";
    for (const auto& passage : rules.passages) {
        std::cout << "  " << int{passage.segment} << '\t' << passage.prop.value << '\t' << passage.string << '\n';
    }
    std::cout << "props that spin:\n";
    for (const auto& spinner : rules.spinners) {
        std::cout << "  segment " << int{spinner.segment} << "\tprop " << spinner.prop.value << "\tflag "
                  << int{spinner.flag} << "\teffect " << int{spinner.effect} << "\tsound " << spinner.sound
                  << "\tspell " << spinner.spell << "\tspins " << spinner.spin_time << " to "
                  << spinner.spin_time + spinner.extra_spin_time << " ms at up to " << spinner.top_speed
                  << " a second\topen " << spinner.open_time << " ms\tsockets";
        for (const auto socket : spinner.sockets) {
            std::cout << ' ' << int{socket};
        }
        std::cout << '\n';
    }
    std::cout << "force areas:\n";
    for (const auto& area : rules.force_areas) {
        const auto print_place = [](const char* title, const Vec3& place) {
            std::cout << title << place.x << ' ' << place.y << ' ' << place.z;
        };
        std::cout << "  segment " << int{area.segment} << "\tlevel " << area.level << "\tkind "
                  << static_cast<int>(area.kind);
        print_place("\tfrom ", area.min);
        print_place("\tto ", area.max);
        std::cout << "\twaypoint " << area.waypoint << "\tsound " << area.sound << "\tspeed " << area.speed
                  << "\tradius " << area.radius;
        print_place("\tpoint ", area.point);
        std::cout << '\n';
    }
    std::cout << "other strings of passages:";
    for (const auto string : rules.other_strings_of_passages) {
        std::cout << ' ' << string;
    }
    std::cout << '\n';
    std::cout << "Moon Bridges:\n";
    for (const auto& bridge : rules.moon_bridges) {
        std::cout << "  segment " << int{bridge.segment} << "\tlevel " << bridge.level << "\tprop " << bridge.prop.value
                  << "\tblocking flag " << int{bridge.blocking_flag} << "\trunes " << int{bridge.runes[0]} << ' '
                  << int{bridge.runes[1]} << ' ' << int{bridge.runes[2]} << "\titem " << bridge.teaching_item
                  << "\tarrives at " << bridge.arrival.x << ' ' << bridge.arrival.y << ' ' << bridge.arrival.z << '\n';
    }
    return 0;
}

// Names from a range of ids in D6STRING.DAT. Without a file from the user, only the numbers are given.
class StringNames {
public:
    explicit StringNames(std::span<const std::string> file) {
        if (!file.empty()) {
            strings_ = StringTable::parse(read_file(file.front()));
        }
    }

    std::string operator()(std::uint32_t first, std::size_t number) const {
        const auto* name = strings_.find(first + static_cast<std::uint32_t>(number));
        return std::to_string(number) + (name != nullptr ? " " + *name : "");
    }

private:
    StringTable strings_;
};

int cmd_character_rules(std::span<const std::string> args) {
    if (args.empty() || args.size() > 2) {
        throw std::runtime_error("expected <character_rules.odl> [D6STRING.DAT]");
    }
    constexpr std::uint32_t race_names = 1300;
    constexpr std::uint32_t class_names = 1400;
    constexpr std::uint32_t skill_names = 1800;
    const auto rules = odl::data::CharacterRules::parse(read_file(args[0]));
    const StringNames name(args.subspan(1));
    const auto print_numbers = [](const char* title, const auto& numbers) {
        std::cout << '\t' << title;
        for (const auto number : numbers) {
            std::cout << ' ' << int{number};
        }
    };
    const auto print_kit = [](const char* title, const std::vector<odl::data::KitItem>& kit) {
        std::cout << title;
        for (const auto& given : kit) {
            std::cout << " item " << given.item << " x " << given.amount << " at " << given.placement << ',';
        }
        std::cout << '\n';
    };
    std::cout << "races, by strength, intellect, dexterity, agility, vitality and honor:\n";
    for (std::size_t number = 0; number < rules.races.size(); ++number) {
        const auto& race = rules.races[number];
        std::cout << "  " << name(race_names, number);
        print_numbers("starts with", race.attributes);
        print_numbers("affinities", race.affinities);
        print_numbers("resists", race.resistances);
        std::cout << '\n';
    }
    std::cout << "  female";
    print_numbers("affinities", rules.female_affinities);

    constexpr std::array groups{"hidden", "weapons", "defence", "magic", "thief", "general", "special"};
    std::cout << "\nskills:\n";
    for (const auto number : rules.skill_order) {
        const auto& skill = rules.skills[number];
        std::cout << "  " << name(skill_names, number) << '\t' << groups[static_cast<std::size_t>(skill.group)]
                  << "\tprice x " << skill.price_factor << (skill.is_class_only ? "\tof its classes" : "");
        if (skill.required_level != 0) {
            std::cout << "\tasks for " << name(skill_names, skill.required_skill) << " at " << int{skill.required_level};
        }
        std::cout << '\n';
    }
    std::cout << "classes:\n";
    for (std::size_t number = 0; number < rules.classes.size(); ++number) {
        const auto& each = rules.classes[number];
        std::cout << "  " << name(class_names, number);
        print_numbers("asks for", each.min_attributes);
        for (const auto& required : each.min_skills) {
            std::cout << ", " << name(skill_names, required.skill) << " at " << int{required.level};
        }
        std::cout << "\n    has";
        for (const auto skill : each.skills) {
            std::cout << ' ' << name(skill_names, skill) << ',';
        }
        std::cout << "\n    learns cheaper";
        for (const auto& favoured : each.favoured_skills) {
            std::cout << ' ' << name(skill_names, favoured.skill) << " x " << favoured.price_factor << ',';
        }
        std::cout << '\n';
        if (!each.kit.empty()) {
            print_numbers("starts without the items", each.removed_items);
            print_kit("\tand with", each.kit);
        }
    }
    print_kit("everyone starts with", rules.kit);
    return 0;
}

int cmd_spells(std::span<const std::string> args) {
    if (args.empty() || args.size() > 2) {
        throw std::runtime_error("expected <spells.odl> [D6STRING.DAT]");
    }
    using odl::data::Spell;
    constexpr std::uint32_t spell_names = 9000;
    const auto table = odl::data::SpellTable::parse(read_file(args[0]));
    const StringNames name(args.subspan(1));
    constexpr std::array schools{"arcane", "celestial", "nether", "rune", "creatures"};
    const auto purpose = [](Spell::Purpose what) {
        switch (what) {
        case Spell::Attacks: return "attacks";
        case Spell::Heals:
            return "heals";
        case Spell::Helps:
            return "helps";
        case Spell::Arms:
            return "arms";
        case Spell::Summons:
            return "summons";
        }
        return "";
    };
    for (const auto& spell : table.spells) {
        std::cout << name(spell_names, spell.number) << '\t' << schools[static_cast<std::size_t>(spell.school)] << ' '
                  << int{spell.level} << '.' << int{spell.place} << '\t' << purpose(spell.purpose)
                  << (spell.targets_enemy ? ", at an enemy" : "") << (spell.needs_clear_line ? ", clear line" : "")
                  << "\t" << spell.cast_time_ms << " ms\taction " << spell.caster_action;
        if (spell.learned_at_level != 0) {
            std::cout << "\tlearned at " << int{spell.learned_at_level};
        }
        std::cout << '\n';
    }
    const auto print_recipes = [&](const char* title, const char* unit, const auto& recipes) {
        std::cout << title << '\n';
        for (const auto& recipe : recipes) {
            std::cout << "  " << name(spell_names, recipe.spell) << "\titem " << recipe.item;
            for (const auto& part : recipe.parts) {
                std::cout << "\tkind " << int{part.kind} << ' ' << part.amount << unit;
            }
            std::cout << '\n';
        }
    };
    print_recipes("reagents, with the chance that one is used up:", "%", table.reagents);
    print_recipes("stones, with the charges they give:", "", table.stones);
    return 0;
}

int cmd_encounters(std::span<const std::string> args) {
    if (args.empty() || args.size() > 2) {
        throw std::runtime_error("expected <encounters.odl> [mname.dat]");
    }
    using odl::data::EncounterTable;
    const auto table = EncounterTable::parse(read_file(args[0]));
    StringTable names;
    if (args.size() == 2) {
        names = StringTable::parse(read_file(args[1]));
    }
    const auto print_place = [](std::uint8_t segment, std::optional<std::uint8_t> level) {
        std::cout << "  segment " << int{segment} << '\t';
        if (level) {
            std::cout << "level " << int{*level};
        } else {
            std::cout << "no level";
        }
    };
    const auto print_boxes = [&](const char* title, const std::vector<odl::data::EncounterBox>& boxes) {
        std::cout << title << '\n';
        for (const auto& box : boxes) {
            print_place(box.segment, box.level);
            std::cout << "\tx " << box.min.x << " to " << box.max.x << "\ty " << box.min.y << " to " << box.max.y
                      << "\tz " << box.min.z << " to " << box.max.z << '\n';
        }
    };
    const auto print_rows = [&](const auto& rows) {
        for (const auto& row : rows) {
            std::cout << ' ';
            for (const auto monster : row) {
                const auto* name = names.find(monster);
                std::cout << '\t' << monster << (name != nullptr ? " " + *name : "");
            }
            std::cout << '\n';
        }
    };

    std::cout << "cells in the order they are taken:";
    for (const auto cell : table.cell_order) {
        std::cout << ' ' << int{cell};
    }
    print_boxes("\nno encounter starts while the player is in, cells from the level's origin:", table.quiet_boxes);
    print_boxes("no encounter is put in:", table.empty_boxes);
    std::cout << "tables of the overworld's blocks, from the highest z down:\n";
    for (std::size_t block = 0; block < table.overworld.size(); ++block) {
        std::cout << (block % EncounterTable::blocks_per_side == 0 ? "  " : " ") << int{table.overworld[block]}
                  << ((block + 1) % EncounterTable::blocks_per_side == 0 ? "\n" : "");
    }
    std::cout << "tables of the levels, the last that fits a place:\n";
    for (const auto& level : table.levels) {
        print_place(level.segment, level.level);
        std::cout << (level.level ? "" : " or any") << "\ttable " << int{level.table} << '\n';
    }
    for (std::size_t number = 1; number < table.tables.size(); ++number) {
        std::cout << "table " << number << ", a line for each of 6 rolls: 60%, 30%, 10%\n";
        print_rows(table.tables[number]);
    }
    for (std::size_t number = 0; number < table.water_tables.size(); ++number) {
        std::cout << "water table " << number << ", a line for each of 4 rolls: 60%, 30%, 10%\n";
        print_rows(table.water_tables[number]);
    }
    return 0;
}

int cmd_sprites(std::span<const std::string> args) {
    if (args.size() != 1) {
        throw std::runtime_error("expected <sprites.odl>");
    }
    const auto table = odl::data::SpriteKindTable::parse(read_file(args[0]));
    for (std::size_t number = 0; number < table.kinds.size(); ++number) {
        const auto& kind = table.kinds[number];
        std::cout << number << '\t' << kind.file << "\tsize " << kind.size << "\tsway " << kind.sway << '\n';
    }
    return 0;
}

void print_animations(const std::vector<odl::data::Model::Animation>& animations) {
    for (const auto& animation : animations) {
        std::cout << '\t' << int{animation.number} << ' ' << animation.file;
    }
}

int cmd_effects(std::span<const std::string> args) {
    if (args.size() != 1) {
        throw std::runtime_error("expected <effects.odl>");
    }
    const auto table = odl::data::EffectTable::parse(read_file(args[0]));
    for (std::size_t number = 0; number < table.textures.size(); ++number) {
        if (!table.textures[number].empty()) {
            std::cout << "texture " << number << '\t' << table.textures[number] << '\n';
        }
    }
    static constexpr std::array<std::string_view, 3> blends{"additive", "alpha", "multiply"};
    for (std::size_t number = 0; number < table.emitters.size(); ++number) {
        const auto& kind = table.emitters[number];
        std::cout << "emitter " << number << "\tflags " << std::hex << kind.flags << std::dec << "\tparticles "
                  << kind.max_particles << "\tdirection " << kind.direction[0] << ' ' << kind.direction[1] << ' '
                  << kind.direction[2] << "\tspread " << kind.spread << "\tjitter " << kind.jitter << "\tseconds "
                  << kind.seconds << "\tgravity " << kind.gravity << "\tinterval " << kind.interval << "\tphases "
                  << kind.phase_seconds[0] << ' ' << kind.phase_seconds[1] << ' ' << kind.phase_seconds[2]
                  << "\tspeed " << kind.speed << " +-" << kind.speed_range << "\tsize " << kind.size << " +-"
                  << kind.size_range << "\tnext ";
        if (kind.next) {
            std::cout << *kind.next;
        } else {
            std::cout << '-';
        }
        std::cout << "\ttextures";
        for (const auto texture : kind.textures) {
            std::cout << ' ' << texture;
        }
        std::cout << '\t' << blends[static_cast<std::size_t>(kind.blend)] << '\n';
    }
    for (std::size_t number = 0; number < table.models.size(); ++number) {
        const auto& model = table.models[number];
        std::cout << "model " << number << '\t' << model.file << "\tscale " << model.scale;
        print_animations(model.animations);
        std::cout << '\n';
    }
    return 0;
}

void print_plays(const odl::data::ActionTable::Plays& plays) {
    constexpr std::array modes{"loop", "once", "overlay", "overlay loop"};
    const auto name = [](std::optional<std::uint8_t> animation) {
        return animation ? std::to_string(*animation) : std::string("stance");
    };
    for (const auto& play : plays) {
        std::cout << '\t' << modes[static_cast<std::size_t>(play.mode)] << ' ' << name(play.animation);
        if (play.mirrored != play.animation) {
            std::cout << " (mirrored " << name(play.mirrored) << ')';
        }
        std::cout << " ease " << play.ease;
        if (play.mode == odl::data::ActionTable::PlaybackMode::Once) {
            std::cout << " then " << name(play.next) << " ease " << play.next_ease;
        }
    }
}

int cmd_actions(std::span<const std::string> args) {
    if (args.size() != 1) {
        throw std::runtime_error("expected <actions.odl>");
    }
    const auto table = odl::data::ActionTable::parse(read_file(args[0]));
    for (std::size_t number = 0; number < table.actions.size(); ++number) {
        const auto& action = table.actions[number];
        if (action.plays.empty()) {
            continue;
        }
        std::cout << number;
        print_plays(action.plays);
        std::cout << '\n';
        for (const auto& exception : action.exceptions) {
            std::cout << "  body types";
            for (const auto body_type : exception.body_types) {
                std::cout << ' ' << body_type;
            }
            print_plays(exception.plays);
            std::cout << '\n';
        }
    }
    return 0;
}

int cmd_animationsounds(std::span<const std::string> args) {
    if (args.size() != 1) {
        throw std::runtime_error("expected <animation_sounds.odl>");
    }
    using odl::data::AnimationSoundTable;
    const auto table = AnimationSoundTable::parse(read_file(args[0]));
    const auto print = [](const AnimationSoundTable::Track& track) {
        for (const auto& cue : track) {
            std::cout << "  " << cue.sound << " at " << cue.frame;
            if (cue.dust != 0) {
                std::cout << " dust " << int{cue.dust};
            }
        }
        std::cout << '\n';
    };
    for (std::size_t body_type = 0; body_type < table.body_types.size(); ++body_type) {
        for (std::size_t number = 0; number < AnimationSoundTable::track_count; ++number) {
            const auto& track = table.track(body_type, number, false);
            const auto& on_terrain = table.track(body_type, number, true);
            if (!track.empty()) {
                std::cout << body_type << " track " << number;
                print(track);
            }
            if (on_terrain != track) {
                std::cout << body_type << " track " << number << " on terrain";
                print(on_terrain);
            }
        }
    }
    return 0;
}

int cmd_skymodels(std::span<const std::string> args) {
    if (args.size() != 1) {
        throw std::runtime_error("expected <sky_models.odl>");
    }
    const auto table = odl::data::SkyModelTable::parse(read_file(args[0]));
    for (std::size_t sky = 0; sky < table.skies(); ++sky) {
        std::cout << sky;
        for (std::size_t weather = 0; weather < table.weathers; ++weather) {
            std::cout << '\t' << table.file(sky, weather);
        }
        std::cout << '\n';
    }
    return 0;
}

int cmd_fonts(std::span<const std::string> args) {
    if (args.size() != 1) {
        throw std::runtime_error("expected <fonts.odl>");
    }
    const auto table = odl::data::FontTable::parse(read_file(args[0]));
    for (const auto& font : table.atlas_fonts) {
        std::cout << int{font.number} << '\t' << font.file << "\tspacing " << int{font.spacing} << "\tspace "
                  << int{font.space_width} << (font.filtered ? "\tfiltered" : "") << '\n';
    }
    for (const auto& font : table.bitmap_fonts) {
        std::cout << "slot " << int{font.slot} << '\t' << font.file << '\t'
                  << (font.palette.empty() ? "DEEP6.PAL" : font.palette)
                  << (font.colours.empty() ? "" : "\twith colours of the program") << '\n';
    }
    return 0;
}

int cmd_icons(std::span<const std::string> args) {
    if (args.size() != 1) {
        throw std::runtime_error("expected <icons.odl>");
    }
    using odl::data::IconTable;
    const auto table = IconTable::parse(read_file(args[0]));
    for (std::size_t icon = 0; icon < table.item_icons.size(); ++icon) {
        std::cout << "item " << icon << '\t' << IconTable::item_icon_folder << '/' << table.item_icons[icon] << '\n';
    }
    const auto print = [](std::string_view what, std::size_t first, std::string_view folder,
                          const std::vector<std::string>& icons) {
        for (std::size_t icon = 0; icon < icons.size(); ++icon) {
            std::cout << what << ' ' << icon + first << '\t' << IconTable::bitmap_of(folder, icons[icon]) << '\n';
        }
    };
    print("class", 1, IconTable::class_icon_folder, table.class_icons);
    print("skill", 0, IconTable::skill_icon_folder, table.skill_icons);
    print("heraldry", 0, IconTable::heraldry_icon_folder, table.heraldry_icons);
    print("small", 0, IconTable::small_icon_folder, table.small_icons);
    print("small grey", 0, IconTable::small_icon_folder, table.grey_small_icons);
    return 0;
}

int cmd_bodies(std::span<const std::string> args) {
    if (args.size() != 1) {
        throw std::runtime_error("expected <bodies.odl>");
    }
    const auto table = odl::data::BodyTable::parse(read_file(args[0]));
    for (std::size_t number = 0; number < table.body_types.size(); ++number) {
        const auto& body_type = table.body_types[number];
        const auto& model = body_type.model;
        std::cout << number << '\t' << (model.file.empty() ? "-" : model.file) << "\tscale " << model.scale
                  << "\tstyles " << int{body_type.style_set};
        if (body_type.style) {
            std::cout << "\tstyle " << int{*body_type.style};
        }
        if (model.leaves) {
            std::cout << "\tleaves " << *model.leaves;
        }
        print_animations(model.animations);
        std::cout << '\n';
    }
    for (std::size_t set = 0; set < table.style_sets.size(); ++set) {
        for (std::size_t style = 0; style < table.style_sets[set].size(); ++style) {
            std::cout << "styles " << set << "\tstyle " << style;
            print_animations(table.style_sets[set][style]);
            std::cout << '\n';
        }
    }
    return 0;
}

int cmd_models(std::span<const std::string> args) {
    if (args.size() != 1) {
        throw std::runtime_error("expected <models.odl>");
    }
    const auto table = odl::data::ModelTable::parse(read_file(args[0]));
    for (std::size_t number = 0; number < table.models.size(); ++number) {
        const auto& model = table.models[number];
        std::cout << number << '\t' << (model.file.empty() ? "-" : model.file) << "\tscale " << model.scale
                  << "\tlight " << model.light.diffuse << ' ' << model.light.specular << ' ' << model.light.ambient;
        if (model.leaves) {
            std::cout << "\tleaves " << *model.leaves;
        }
        if (model.second_leaves) {
            std::cout << " and " << *model.second_leaves;
        }
        print_animations(model.animations);
        std::cout << '\n';
    }
    return 0;
}

int cmd_itemmodels(std::span<const std::string> args) {
    if (args.size() != 1) {
        throw std::runtime_error("expected <item_models.odl>");
    }
    const auto table = odl::data::ItemModelTable::parse(read_file(args[0]));
    for (std::size_t number = 0; number < table.models.size(); ++number) {
        const auto& model = table.models[number];
        std::cout << number << '\t' << (model.file.empty() ? "-" : model.file) << "\tscale " << model.scale << '\n';
    }
    return 0;
}

int cmd_attachments(std::span<const std::string> args) {
    if (args.size() != 1) {
        throw std::runtime_error("expected <attachments.odl>");
    }
    const auto table = odl::data::AttachmentTable::parse(read_file(args[0]));
    for (std::size_t number = 0; number < table.sockets.size(); ++number) {
        std::cout << "socket " << number << '\t' << table.sockets[number] << '\n';
    }
    const auto print = [](const odl::data::AttachmentTable::BodyTypeRules& rules) {
        std::cout << "\tshield " << (rules.shield ? std::to_string(*rules.shield) : "-") << "\tshoulders "
                  << int{rules.left_shoulder} << ' ' << int{rules.right_shoulder} << "\thair";
        for (const auto item : rules.hair) {
            std::cout << ' ' << item;
        }
        std::cout << (rules.is_odd_mirrored ? "\tmirrored when odd" : "") << '\n';
    };
    for (std::size_t number = 0; number < table.body_types.size(); ++number) {
        std::cout << "body type " << number;
        print(table.body_types[number]);
    }
    std::cout << "other body types";
    print(table.other_body_types);
    for (const auto& replacement : table.replacements) {
        std::cout << "body type " << replacement.body_type << "\tmodel " << replacement.model << "\tshown as "
                  << replacement.shown_model << '\n';
    }
    for (const auto& pair : table.shoulder_pairs) {
        std::cout << "body type " << pair.body_type << "\tpair " << pair.model << "\tright " << pair.right << "\tleft "
                  << pair.left << '\n';
    }
    // The hair of each look, except where it equals the previous hair style's for the same skin and colour.
    for (const auto& picked : table.picked_hair) {
        for (std::size_t number = 0; number < picked.hair_by_look.size(); ++number) {
            const auto look = odl::data::Look::numbered(number);
            if (look.hair_style > 0 &&
                picked.hair_by_look[number] == picked.hair_by_look[number - odl::data::Look::hair_colours]) {
                continue;
            }
            std::cout << "body type " << picked.body_type << "\tskin " << int{look.skin} << "\thair style "
                      << int{look.hair_style} << "\thair colour " << int{look.hair_colour} << "\thair";
            for (const auto item : picked.hair_by_look[number]) {
                std::cout << ' ' << item;
            }
            std::cout << '\n';
        }
    }
    // For each model, what the male and female players of each race show in its place.
    const auto list = [](const char* what, const std::vector<odl::data::AttachmentTable::PlayerItemModel>& models) {
        for (const auto& item_model : models) {
            std::cout << "player's " << what << ' ' << item_model.model << "\tshown as";
            for (const auto& [male, female] : item_model.shown_model) {
                std::cout << ' ' << male << '/' << female;
            }
            std::cout << '\n';
        }
    };
    list("helm", table.player_helms);
    list("right shoulder", table.player_right_shoulders);
    list("left shoulder", table.player_left_shoulders);
    return 0;
}

int cmd_bodytextures(std::span<const std::string> args) {
    if (args.size() != 1) {
        throw std::runtime_error("expected <body_textures.odl>");
    }
    const auto table = odl::data::BodyTextureTable::parse(read_file(args[0]));
    for (std::size_t set = 0; set < table.armour_sets.size(); ++set) {
        std::cout << "armour " << set << "\tbody types";
        for (std::size_t body_type = 0; body_type < table.armour_set_of.size(); ++body_type) {
            if (table.armour_set_of[body_type] == set) {
                std::cout << ' ' << body_type;
            }
        }
        std::cout << (table.armour_set_of_other_body_types == set ? " and the others" : "") << '\n';
        for (std::size_t kind = 0; kind < table.armour_sets[set].size(); ++kind) {
            for (std::size_t part = 0; part < table.armour_sets[set][kind].size(); ++part) {
                const auto& swap = table.armour_sets[set][kind][part];
                std::cout << "  kind " << kind + 1 << "\tpart " << part << '\t' << swap.original << "\t" << swap.folder
                          << swap.substitute << '\n';
            }
        }
    }
    for (const auto& variants : table.variants) {
        for (std::size_t slot = 0; slot < variants.slots.size(); ++slot) {
            std::cout << "variants of body type " << variants.body_type << "\tslot " << slot << '\t'
                      << (variants.slots[slot].original.empty() ? "-" : variants.slots[slot].original);
            for (const auto& substitute : variants.slots[slot].substitutes) {
                if (!substitute.empty()) {
                    std::cout << '\t' << table.variant_folder << substitute;
                }
            }
            std::cout << '\n';
        }
    }
    // A player's textures by skin. For armour, only kind 0 and the textures that differ from skin 0 are printed.
    for (const auto& player_body : table.player_bodies) {
        for (std::size_t skin = 0; skin < player_body.armour.size(); ++skin) {
            for (std::size_t kind = 0; kind < player_body.armour[skin].size(); ++kind) {
                for (std::size_t part = 0; part < player_body.armour[skin][kind].size(); ++part) {
                    const auto& swap = player_body.armour[skin][kind][part];
                    if (kind == 0 || swap != player_body.armour[0][kind][part]) {
                        std::cout << "player of body type " << player_body.body_type << "\tskin " << skin << "\tkind "
                                  << kind << "\tpart " << part << '\t' << swap.original << '\t' << swap.folder
                                  << swap.substitute << '\n';
                    }
                }
            }
            for (std::size_t colour = 0; colour < player_body.head[skin].size(); ++colour) {
                for (const auto& swap : player_body.head[skin][colour]) {
                    std::cout << "head of body type " << player_body.body_type << "\tskin " << skin << "\thair colour "
                              << colour << '\t' << swap.original << '\t' << swap.folder << swap.substitute << '\n';
                }
            }
        }
    }
    return 0;
}

int cmd_proplights(std::span<const std::string> args) {
    if (args.size() != 1) {
        throw std::runtime_error("expected <prop_lights.odl>");
    }
    const auto table = odl::data::PropLightTable::parse(read_file(args[0]));
    const auto colour = [](const std::array<std::uint8_t, 3>& rgb) {
        char text[8];
        std::snprintf(text, sizeof text, "%02x%02x%02x", rgb[0], rgb[1], rgb[2]);
        return std::string(text);
    };
    const auto print_place = [](const odl::data::PropAnchor& anchor) {
        std::cout << "\tat";
        if (!anchor.bone.empty()) {
            std::cout << ' ' << anchor.bone_share << " x bone " << anchor.bone << " +";
        }
        std::cout << ' ' << anchor.prop_share << " x prop + (" << anchor.offset.x << ", " << anchor.offset.y << ", "
                  << anchor.offset.z << ")";
        if (anchor.rise_by_height != 0.0F) {
            std::cout << " + " << anchor.rise_by_height << " x height up";
        }
        if (anchor.ahead != 0.0F) {
            std::cout << " + " << anchor.ahead << " ahead";
        }
        if (anchor.aside != 0.0F) {
            std::cout << " + " << anchor.aside << " aside";
        }
        std::cout << '\n';
    };
    for (const auto& light : table.lights) {
        std::cout << light.kind << '\t' << (light.with_emitter ? "with an emitter" : "always") << '\t'
                  << (light.on_walls ? "on walls" : "on things") << "\tcolour " << colour(light.colour) << "\trange "
                  << light.range;
        print_place(light);
    }
    for (const auto& anchor : table.emitter_anchors) {
        std::cout << anchor.kind << "\temitter";
        print_place(anchor);
    }
    for (std::size_t i = 0; i < table.emitter_setups.size(); ++i) {
        const auto& setup = table.emitter_setups[i];
        std::cout << "emitter " << i + 1 << "\tkind " << setup.kind << "\tscale " << setup.scale << "\ttextures";
        for (const auto& texture : setup.textures) {
            std::cout << ' ' << (texture ? std::to_string(*texture) : "-");
        }
        std::cout << '\n';
    }
    std::cout << "usual light factors\t" << table.usual.diffuse << ' ' << table.usual.specular << ' '
              << table.usual.ambient << '\n';
    const auto list = [](std::string_view what, const std::vector<std::uint16_t>& kinds) {
        std::cout << what;
        for (const auto kind : kinds) {
            std::cout << ' ' << kind;
        }
        std::cout << '\n';
    };
    list("lit by their models\t", table.model_lit_kinds);
    list("without highlight\t", table.without_specular);
    list("outdoors, lit by their models\t", table.outdoor_model_lit_kinds);
    list("outdoors, without highlight\t", table.outdoors_without_highlight);
    return 0;
}

int cmd_textures(std::span<const std::string> args) {
    if (args.empty()) {
        throw std::runtime_error("expected <textures.odl> [file-name...]");
    }
    const auto rules = odl::data::TextureRules::parse(read_file(args[0]));
    if (args.size() == 1) {
        for (const auto& named : rules.names) {
            std::cout << named.name << '\t' << description_of(rules.traits_of(named.name)) << '\n';
        }
    }
    for (const auto& file : args.subspan(1)) {
        std::cout << file << '\t' << description_of(rules.traits_of(file)) << '\n';
    }
    return 0;
}

int cmd_rawitems(std::span<const std::string> args) {
    if (args.size() != 2) {
        throw std::runtime_error("expected <game-dir> <out-file>");
    }
    const auto image = odl::importer::PeImage::parse(read_file(odl::importer::find_game_executable(args[0])));
    const auto table = odl::importer::extract_item_table(image);
    write_file(args[1], table.records);
    std::cout << table.count << " records of " << table.record_size << " bytes, starting with item 1\n";
    return 0;
}

int cmd_save(std::span<const std::string> args) {
    if (args.empty() || args.size() > 2) {
        throw std::runtime_error("expected <file.sav|file.svg> [screenshot.tga]");
    }
    const auto game = SavedGame::parse(read_file(args[0]));
    const bool steam = game.release == SavedGame::Release::Steam;
    std::cout << (steam ? "Steam" : "Collector's Edition") << ", version " << game.version
              << (game.network_game ? ", network game" : "") << '\n'
              << game.title << '\n'
              << game.date << "\nscreenshot " << game.screenshot.width << 'x' << game.screenshot.height
              << "\nin segment " << game.segment << " at " << game.position.x << ' ' << game.position.y << ' '
              << game.position.z << "\nday " << game.clock / 86400 << ", " << game.clock / 3600 % 24 << ':'
              << std::setw(2) << std::setfill('0') << game.clock / 60 % 60 << "\nplayer " << game.played
              << " is played\n";

    for (const auto& member : game.members) {
        std::cout << "player " << member.slot << ": " << member.name << "\trace " << member.race << ", gender "
                  << member.gender << ", classes";
        for (const auto number : member.classes) {
            std::cout << ' ' << int{number};
        }
        std::cout << "\n  level " << member.level << ", experience " << member.experience << ", points "
                  << member.skill_points;
        if (steam) {
            std::cout << " for skills and " << member.attribute_points << " for attributes";
        }
        std::cout << ", gold " << member.gold << "\n  hit points " << member.hit_points << " of "
                  << member.max_hit_points;
        if (steam) {
            std::cout << ", mana " << member.mana << " of " << member.max_mana;
        }
        std::cout << ", condition " << member.condition << "\n  attributes";
        for (const auto& attribute : member.attributes) {
            std::cout << ' ' << attribute.in_use << " (" << attribute.without_gear << ')';
        }
        std::cout << "\n  at " << member.position.x << ' ' << member.position.y << ' ' << member.position.z
                  << ", heading " << member.heading << '\n';
        for (const auto& item : member.items) {
            std::cout << "  item " << item.number << (item.flags & SavedGame::Item::worn ? ", worn" : "")
                      << (item.flags & SavedGame::Item::identified ? ", identified" : "") << ", condition "
                      << item.condition << ", count " << item.count;
            if (steam) {
                std::cout << ", quality " << item.quality << ", grade " << item.grade;
                for (const auto& bonus : item.bonuses) {
                    if (bonus.kind != 0) {
                        std::cout << ", bonus " << bonus.kind << ": " << bonus.amount;
                    }
                }
            }
            std::cout << '\n';
        }
    }

    for (const auto& segment : game.visited) {
        std::cout << "segment " << segment.number << ": " << segment.objects << " objects, " << segment.creatures
                  << " creatures, " << segment.scripts << " scripts, " << segment.doors << " doors, "
                  << segment.used_switches << " of " << segment.switches << " switches and " << segment.used_traps
                  << " of " << segment.traps << " traps used, " << segment.triggers << " triggers, " << segment.areas
                  << " areas, " << segment.specials << " specials, " << segment.queued_events << " events waiting\n";
    }
    for (const auto& map : game.fog_maps) {
        std::cout << "map " << map.name << ", " << map.size << " bytes\n";
    }
    std::cout << game.fountains << " fountains\n";

    std::cout << "flags set:";
    for (std::size_t flag = 0; flag < game.flags.size(); ++flag) {
        if (game.flags[flag] != std::byte{0}) {
            std::cout << ' ' << flag / SavedGame::flags_per_segment << '.' << flag % SavedGame::flags_per_segment;
        }
    }
    std::cout << "\nglobal flags:";
    for (std::size_t flag = 0; flag < game.global_flags.size(); ++flag) {
        if (game.global_flags[flag] != 0) {
            std::cout << ' ' << flag << '=' << game.global_flags[flag];
        }
    }
    std::cout << "\ntimers (ms):";
    for (std::size_t timer = 0; timer < game.timers_ms.size(); ++timer) {
        if (game.timers_ms[timer] != 0) {
            std::cout << ' ' << timer << '=' << game.timers_ms[timer];
        }
    }
    std::cout << "\ncharacters (condition, bits):";
    for (std::size_t character = 0; character < SavedGame::characters; ++character) {
        if (game.character_conditions[character] != 0 || game.character_bits[character] != 0) {
            std::cout << ' ' << character << " (" << game.character_conditions[character] << ", " << std::hex
                      << game.character_bits[character] << std::dec << ')';
        }
    }
    std::cout << '\n';
    if (args.size() > 1) {
        save_image(args[1], game.screenshot);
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
    {"npcscript", "<file> <number> [bytecode-out]",
     "Show one script's keywords and messages, optionally saving its bytecode", cmd_npcscript},
    {"npcdis", "<file> <number> [codefile]", "Disassemble one script, optionally interleaved with its source listing",
     cmd_npcdis},
    {"codefile", "<file>", "Print an npccode/CODEFILE.NNN listing with bytecode offsets", cmd_codefile},
    {"altex", "<file> [out-dir]", "Describe an .al8/.al4 texture, optionally exporting frames as TGA", cmd_altex},
    {"font", "<file.FNT> [out.tga]",
     "List the glyphs of a font, optionally writing them out: the atlas of a Fonts/DLII font, a sheet of 16 to a row "
     "otherwise",
     cmd_font},
    {"save", "<file.sav|file.svg> [screenshot.tga]",
     "Show the player, the segments and the flags of a saved game, optionally writing its screenshot out", cmd_save},
    {"config", "<file>", "List the options of gameopt.dat or config.dat, or what the lines of a .kbd file bind and run",
     cmd_config},
    {"import", "<game-dir> <out-dir>", "Import what the game keeps inside its executable into the engine's own files",
     cmd_import},
    {"items", "<items.odl> [iname.dat]", "List an imported item table", cmd_items},
    {"item", "<items.odl> <number>", "Print every field of one item", cmd_item},
    {"segments", "<segments.odl>", "List the segments, fog colours and daylight of an imported segment table",
     cmd_segments},
    {"encounters", "<encounters.odl> [mname.dat]",
     "List the boxes, the tables of the places and the tables of monsters of the random encounters", cmd_encounters},
    {"scenerules", "<scene_rules.odl>",
     "List the pools, fires, beams, sounds of doors and other tables that the events of a scene go by",
     cmd_scene_rules},
    {"characterrules", "<character_rules.odl> [D6STRING.DAT]",
     "List the races, the skills and the classes with what they ask for", cmd_character_rules},
    {"spells", "<spells.odl> [D6STRING.DAT]", "List the spells, and what each is made of", cmd_spells},
    {"sprites", "<sprites.odl>", "List the sprite kinds of an imported sprite table", cmd_sprites},
    {"actions", "<actions.odl>", "List what creatures play for each action of an imported table", cmd_actions},
    {"animationsounds", "<animation_sounds.odl>",
     "List the sounds and the dust of the animations of an imported table: each sound with its frame, by body type",
     cmd_animationsounds},
    {"skymodels", "<sky_models.odl>", "List the models of the sky of an imported table, a line for each sky",
     cmd_skymodels},
    {"fonts", "<fonts.odl>", "List what the game's program gives each font, of an imported table", cmd_fonts},
    {"icons", "<icons.odl>", "List the files of the icons of an imported table", cmd_icons},
    {"effects", "<effects.odl>",
     "List the textures, the kinds of particle emitter and the models of the effects of an imported table",
     cmd_effects},
    {"bodies", "<bodies.odl>",
     "List the body types of an imported body table with their animations, then the animations of each style",
     cmd_bodies},
    {"models", "<models.odl>",
     "List the models of an imported model table with their light factors, animations and leaves", cmd_models},
    {"itemmodels", "<item_models.odl>",
     "List the models of items of an imported table, with the scale each is drawn at", cmd_itemmodels},
    {"attachments", "<attachments.odl>",
     "List an imported table of attachments: the bone of each socket, the sockets, the hair and the mirroring "
     "of each body type, and the models shown in place of an item's",
     cmd_attachments},
    {"bodytextures", "<body_textures.odl>",
     "List an imported table of body textures: the textures of each kind of armour by the body types that "
     "show them, and the variants of the body types that have their own",
     cmd_bodytextures},
    {"proplights", "<prop_lights.odl>",
     "List the lights of an imported table of prop lights: the kind of prop, what a light falls on, its colour, "
     "range and place; then the usual light factors and the kinds of prop that are lit another way",
     cmd_proplights},
    {"textures", "<textures.odl> [file-name...]",
     "List the texture names an import holds with their traits, or say how the given texture files are drawn",
     cmd_textures},
    {"rawitems", "<game-dir> <out-file>",
     "Save the item table in the executable's own record layout, for studying a release", cmd_rawitems},
    {"table", "<npcs|lists|treasures|monsters|sounds|props> <file>",
     "List D6NPC.DAT, D6TRLIST.DAT, D6TREAS.DAT, D6MONS.DAT or D6MONSND.DAT", cmd_table},
    {"level", "<file.bsp>", "Summarise a level from its .bsp and the files beside it", cmd_level},
    {"levelobj", "<file.bsp> <out-dir>", "Export a level's geometry and textures as Wavefront OBJ, MTL and TGA",
     cmd_levelobj},
    {"levelents", "<file.bsp>",
     "List a level's entities, models, doors, textures, lights, waypoints and placed objects", cmd_levelents},
    {"events", "<folder> [event]",
     "List the event scripts of EVENTS.DCL and EVENTS.COD, or show one with its instructions", cmd_events},
    {"scene", "<folder> <segment>", "List the areas, specials, switches, traps and triggers of one segment", cmd_scene},
    {"gr2", "<file.gr2> [bones|tracks]", "Summarise the models and animations of a Granny file", cmd_gr2},
    {"gr2tree", "<file.gr2> [depth] [elements]", "Show every structure of a Granny file by its players' names",
     cmd_gr2tree},
    {"gr2texture", "<file.gr2> <texture> <out.tga>", "Decompress a texture of a Granny file into an image",
     cmd_gr2texture},
    {"gr2check", "<folder>", "Read every Granny file under a folder and say which cannot be read", cmd_gr2check},
    {"terrain", "<game-dir>", "Summarise the overworld's terrain and list what is placed on it", cmd_terrain},
    {"terrainmap", "<game-dir> <out.tga>", "Draw the overworld from above, one pixel for each tile of ground",
     cmd_terrainmap},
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
