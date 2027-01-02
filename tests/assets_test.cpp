#include "byte_builder.h"
#include "level_files.h"
#include "temporary_directory.h"
#include "wav_file.h"

#include "engine/assets/effect_textures.h"
#include "engine/assets/install.h"
#include "engine/assets/level_library.h"
#include "engine/assets/model_library.h"
#include "engine/assets/overworld.h"
#include "engine/assets/scene_logic.h"
#include "engine/assets/sound_library.h"
#include "engine/assets/tables.h"
#include "engine/assets/textures.h"
#include "engine/formats/al_texture.h"
#include "engine/formats/io.h"
#include "engine/sky/sky.h"
#include "engine/terrain/rules.h"

#include <doctest/doctest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <future>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

using namespace odl;
using namespace odl::assets;
namespace fs = std::filesystem;

namespace {

// A game folder whose files the tests write, and the messages that an install of it reports.
struct GameFolder {
    TemporaryDirectory folder;
    std::vector<std::string> reports;

    void add(const fs::path& name, std::span<const std::byte> bytes = {}) const {
        fs::create_directories((folder.path / name).parent_path());
        formats::write_file(folder.path / name, bytes);
    }
    Install install() {
        return Install(folder.path, [this](const std::string& message) { reports.push_back(message); });
    }
};

std::vector<std::byte> bytes_of(std::string_view text) { return ByteBuilder().text(text).bytes; }

// An image file of `frames` frames of one pixel each, no two alike.
std::vector<std::byte> image_file(std::uint32_t frames) {
    constexpr std::uint32_t header_size = 16;
    ByteBuilder file;
    file.text(" 8LA").u32(frames).u32(1).u32(1);
    for (std::uint32_t frame = 0; frame < frames; ++frame) {
        file.u32(header_size + 4 * frames + 4 * frame);
    }
    for (std::uint32_t frame = 0; frame < frames; ++frame) {
        file.u32(0xFF000010 + frame);
    }
    return file.bytes;
}

} // namespace

TEST_CASE("an install finds and reads files whatever the case of their paths") {
    GameFolder game;
    game.add("Some.Dat", bytes_of("some"));
    game.add("Folder/Inner/DEEP.bin", bytes_of("deep"));
    const auto install = game.install();
    CHECK(install.find("sOME.dAT") == game.folder.path / "Some.Dat");
    CHECK(install.find("folder/INNER/deep.BIN") == game.folder.path / "Folder/Inner/DEEP.bin");
    CHECK(install.find("FOLDER") == game.folder.path / "Folder");
    CHECK(install.find("") == game.folder.path);
    CHECK(install.read("folder/inner/deep.bin") == bytes_of("deep"));
    CHECK(game.reports.empty());

    for (const char* missing : {"other.dat", "folder/other/deep.bin", "some.dat/deep.bin", "folder/", "folder//inner",
                                "/some.dat", "../some.dat", "folder/../some.dat"}) {
        CAPTURE(missing);
        CHECK(!install.find(missing));
        CHECK_THROWS_WITH_AS(install.read(missing),
                             ("no " + std::string(missing) + " in " + game.folder.path.string()).c_str(),
                             std::runtime_error);
    }
}

TEST_CASE("an install tells which release it is by its executable, and needs a folder") {
    GameFolder game;
    CHECK(!game.install().is_steam_version());
    game.add("dlsteamedition.EXE");
    CHECK(game.install().is_steam_version());
    CHECK_THROWS_AS(Install(game.folder.path / "nowhere", nullptr), std::runtime_error);
}

TEST_CASE("an install lists the files of a folder by their names in lower case") {
    GameFolder game;
    for (const char* name : {"things/b.GR2", "things/C.gr2", "things/A.gr2", "things/a.txt", "things/d.gr2/inside"}) {
        game.add(name);
    }
    const auto install = game.install();
    const auto things = game.folder.path / "things";
    CHECK(install.files_in("Things", ".Gr2") == std::vector{things / "A.gr2", things / "b.GR2", things / "C.gr2"});
    CHECK(install.files_in("nothing", ".gr2").empty());
}

TEST_CASE("an install answers several threads at once") {
    GameFolder game;
    for (int i = 0; i < 40; ++i) {
        game.add("folder" + std::to_string(i % 4) + "/file" + std::to_string(i));
    }
    const auto install = game.install();
    std::vector<std::future<int>> searches;
    for (int thread = 0; thread < 8; ++thread) {
        searches.push_back(std::async(std::launch::async, [&install] {
            int found = 0;
            for (int i = 0; i < 40; ++i) {
                found += install.find("FOLDER" + std::to_string(i % 4) + "/FILE" + std::to_string(i)) ? 1 : 0;
            }
            return found;
        }));
    }
    for (auto& search : searches) {
        CHECK(search.get() == 40);
    }
}

TEST_CASE("the sound library plays each file at the rate of the table") {
    GameFolder game;
    CHECK(SoundLibrary(game.install()).find(0) == nullptr);
    CHECK(game.reports.size() == 1);
    game.reports.clear();

    game.add("monsound.dat", bytes_of("6 * at most\r\n0,\"\",11025,\r\n1,\"Horn.WAV\",11025,R,\r\n2,\"horn.wav\",22050,\r\n"
                                      "3,\"gone.wav\",11025,\r\n4,\"broken.wav\",11025,\r\n-1,\"\"\r\n"));
    game.add("Sounds/horn.wav", wav_file({1, 2, 3}, 44100));
    game.add("Sounds/broken.wav", bytes_of("nothing like it"));
    const SoundLibrary sounds(game.install());
    REQUIRE(sounds.find(1) != nullptr);
    CHECK(sounds.find(1)->samples == std::vector<std::int16_t>{1, 2, 3});
    CHECK(sounds.find(1)->rate == 11025);
    REQUIRE(sounds.find(2) != nullptr);
    CHECK(sounds.find(2)->rate == 22050);
    for (const int silent : {-1, 0, 3, 4, 5, 6}) {
        CAPTURE(silent);
        CHECK(sounds.find(silent) == nullptr);
    }
    CHECK(game.reports == std::vector<std::string>{"sound 3 cannot be read: sounds/gone.wav",
                                                   "sound 4 cannot be read: sounds/broken.wav"});
}

TEST_CASE("the textures of effects") {
    GameFolder game;
    game.add("art/two.al8", image_file(2));
    game.add("art/broken.al8", bytes_of("nothing like it"));
    data::EffectTable table;
    table.textures = {"", "ART/TWO.AL8", "art/missing.al8", "art/broken.al8"};
    const auto install = game.install();
    const EffectTextures textures(install, table);
    CHECK(textures.frame_counts() == std::vector<std::uint16_t>{0, 2, 0, 0});
    REQUIRE(game.reports.size() == 1);
    CHECK(game.reports.front().starts_with("effect texture 3: "));

    const auto frames = textures.load(1);
    REQUIRE(frames.size() == 2);
    CHECK(frames[0].width == 1);
    CHECK(frames[0].rgba != frames[1].rgba);
    for (const std::size_t none : {0U, 2U, 3U, 4U}) {
        CHECK_THROWS_AS(textures.load(none), std::runtime_error);
    }
}

TEST_CASE("the resident textures of effects need their files no more, and copies share them") {
    GameFolder game;
    game.add("art/two.al8", image_file(2));
    game.add("art/broken.al8", image_file(1));
    data::EffectTable table;
    table.textures = {"", "art/two.al8", "art/broken.al8"};
    const auto install = game.install();
    EffectTextures textures(install, table);
    game.add("art/broken.al8", bytes_of("nothing like it"));
    CHECK(!textures.is_resident(1));
    textures.load_resident();
    const auto copy = textures;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!textures.is_resident(1)) {
        REQUIRE(std::chrono::steady_clock::now() < deadline);
        std::this_thread::yield();
    }
    fs::remove(game.folder.path / "art/two.al8");
    CHECK(textures.load(1).size() == 2);
    CHECK(copy.load(1).size() == 2);
    CHECK(!textures.is_resident(2));
    CHECK_THROWS(textures.load(2));
}

TEST_CASE("the textures of the sky, with nothing for those that cannot be read") {
    GameFolder game;
    game.add("sky/Cloud-LG.al8", image_file(1));
    game.add("sky/firecloud-sm.al8", image_file(1));
    game.add("sky/moon.al4", image_file(3));
    const auto textures = sky_textures(game.install());
    CHECK(textures.clouds[0].width == 1);
    CHECK(textures.clouds[1].rgba.empty());
    CHECK(textures.red_sky_clouds[0].rgba.empty());
    CHECK(textures.red_sky_clouds[1].width == 1);
    CHECK(textures.moon.rgba == formats::AlTexture::parse(image_file(3)).frame_as_image(sky::moon_phase % 3).rgba);
    CHECK(game.reports.size() == 2);
}

TEST_CASE("water goes without a texture that the game lacks, and says so") {
    GameFolder game;
    CHECK(!water_textures(game.install(), "map.bmp"));
    REQUIRE(game.reports.size() == 1);
    CHECK(game.reports.front().starts_with("no water, no waterart/map.bmp in "));
    CHECK(!water_textures(game.install(), ""));
    CHECK(game.reports.back().starts_with("no water, no waterart/skywrapE.bmp in "));
}

TEST_CASE("a segment without its scene tables has no logic") {
    GameFolder game;
    CHECK(!scene_logic(game.install(), 7));
    REQUIRE(game.reports.size() == 1);
    CHECK(game.reports.front().starts_with("nothing happens in segment 7, no D6BOUN07.DAT in "));
    CHECK(!scene_logic(game.install(), 12));
    CHECK(game.reports.back().starts_with("nothing happens in segment 12, no D6BOUN12.DAT in "));
}

TEST_CASE("a game without an overworld or models says so") {
    GameFolder game;
    const auto install = game.install();
    const Tables tables;
    CHECK_THROWS_WITH_AS(overworld_files(install), ("no overworld in " + game.folder.path.string()).c_str(),
                         std::runtime_error);
    CHECK_THROWS_WITH_AS(ModelLibrary(install, tables),
                         ("no grn_model folder in " + game.folder.path.string()).c_str(), std::runtime_error);
}

TEST_CASE("models are found by the names of the tables") {
    GameFolder game;
    game.add("GRN_model/Chair.GR2", bytes_of("no Granny file"));
    game.add("sprites/leaf.al8", image_file(2));
    const auto install = game.install();
    Tables tables;
    tables.models.models.resize(2);
    tables.models.models[1].file = "table.gr2";
    const ModelLibrary library(install, tables);

    CHECK(library.file_of("chair.gr2") == game.folder.path / "GRN_model/Chair.GR2");
    CHECK(library.file_of("chair.grn") == library.file_of("chair.gr2"));
    CHECK(!library.file_of("table.gr2"));
    CHECK(!library.file_of(""));
    CHECK(!library.load_model(0));
    CHECK(!library.load_model(1));
    CHECK(!library.load_model(2));
    CHECK(!library.load_item_model(0));
    CHECK_THROWS(library.load(*library.file_of("chair.gr2")));

    CHECK(library.sprite("LEAF.al8").rgba == formats::AlTexture::parse(image_file(2)).frame_as_image(0).rgba);
    CHECK_THROWS_AS(library.sprite("twig.al8"), std::runtime_error);
}

TEST_CASE("the models of the sky are read once each, and one that cannot be read is gone without") {
    GameFolder game;
    game.add("grn_model/broken.gr2", bytes_of("no Granny file"));
    const auto install = game.install();
    Tables tables;
    tables.sky_models.files = {"missing.gr2", "broken.gr2", "missing.gr2", "broken.gr2"};
    const auto sky = ModelLibrary(install, tables).load_sky_models();
    CHECK(sky.models.empty());
    CHECK(sky.model_by_file == std::vector<std::optional<std::size_t>>(4));
    CHECK(game.reports.size() == 2);
}

TEST_CASE("the scenery of the overworld needs kinds of props, and its inhabitants kinds of monsters") {
    GameFolder game;
    game.add("grn_model/chair.gr2", bytes_of("no Granny file"));
    const auto install = game.install();
    Tables tables;
    tables.models.models.resize(1);
    tables.models.models[0].file = "chair.gr2";
    const ModelLibrary models(install, tables);
    CHECK(!scenery_source(install, tables, models, terrain::collectors_rules));

    tables.prop_kinds.emplace();
    const auto props_alone = scenery_source(install, tables, models, terrain::collectors_rules);
    REQUIRE(props_alone);
    CHECK(!props_alone->inhabitants);
    CHECK(!props_alone->model(0));
    CHECK(!props_alone->model(1));
    REQUIRE(game.reports.size() == 2);
    CHECK(game.reports[0].starts_with("model 0: "));
    CHECK(game.reports[1] == "model 1: the game has no file for it");

    tables.monsters.emplace();
    CHECK(scenery_source(install, tables, models, terrain::collectors_rules)->inhabitants);
}

namespace {

// Two levels with the same geometry. Two segments use the first.
struct LevelFolder : GameFolder {
    Tables tables;

    LevelFolder() {
        const auto textures = ByteBuilder().u32(1).append(texture_record("a", "bmp", 128, 128)).fill(128 * 128 * 2, 0);
        for (const char* name : {"Hall", "cave"}) {
            add(std::string(name) + ".bsp", quad_level().bytes());
            add(std::string(name) + ".TWD", textures.bytes);
        }
        const auto prop = object_record("P001", {});
        add("hall.bol", object_file(2, {prop}).bytes);
        add("hall_two.bol", object_file(3, {prop, prop}).bytes);
        add("cave_two.bol", object_file(3, {prop, prop}).bytes);

        // No kind of prop is known, so that every prop of an object file is refused and counted.
        tables.prop_kinds.emplace();
        tables.segments.segments.resize(4);
        auto& segments = tables.segments.segments;
        segments[1].levels = {place_of("HALL", "HALL_TWO", 3, -2)};
        segments[1].settings.emplace().water_texture = "map.bmp";
        segments[2].levels = {place_of("CAVE", "CAVE_TWO", 0, 0), place_of("HALL", "HALL", 5, 1),
                              place_of("GONE", "GONE", 0, 0)};
        segments[2].settings.emplace();
        segments[2].levels[1].settings.emplace().water_texture = "own.bmp";
        segments[3].levels = {place_of("HALL", "HALL", 9, 9), place_of("CAVE", "HALL_TWO", 0, 0)};
    }

    static data::SegmentLevel place_of(const char* name, const char* objects, std::int32_t x, std::int32_t z) {
        data::SegmentLevel level;
        level.name = name;
        level.objects = objects;
        level.x = x;
        level.z = z;
        return level;
    }
};

} // namespace

TEST_CASE("a level is loaded as a segment has it") {
    LevelFolder game;
    const auto install = game.install();
    const LevelLibrary levels(install, &game.tables);
    CHECK(levels.names() == std::vector<std::string>{"cave", "Hall"});
    CHECK(levels.find("HALL") == 1);
    CHECK(levels.find("hall.BSP") == 1);
    CHECK_THROWS_AS(levels.find("gone"), std::runtime_error);

    const auto first = levels.load({1, 1});
    CHECK(first.name == "Hall");
    CHECK(first.props.refused == 2);
    CHECK(first.place == LevelPlace{1, 1});
    CHECK(first.x == 3 * 1024.0);
    CHECK(first.z == -2 * 1024.0);
    REQUIRE(first.settings);
    CHECK(first.settings->water_texture == "map.bmp");
    CHECK(first.bsp.models.size() == 1);
    CHECK(first.textures.size() == 1);
    CHECK(!first.has_lightmaps);
    CHECK(!first.water);

    const auto second = levels.load({2, 2});
    CHECK(second.name == "Hall");
    CHECK(second.props.refused == 1);
    CHECK(second.x == 5 * 1024.0);
    REQUIRE(second.settings);
    CHECK(second.settings->water_texture == "own.bmp");
    CHECK(!levels.load({3, 1}).settings);

    CHECK(levels.load({2, 1}).props.refused == 2);
    for (const LevelPlace nowhere : {LevelPlace{2, 0}, {2, 4}, {0, 1}, {4, 1}}) {
        CAPTURE(nowhere.segment);
        CAPTURE(nowhere.number);
        CHECK_THROWS_WITH_AS(levels.load(nowhere),
                             ("no level " + std::to_string(nowhere.number) + " in segment " +
                              std::to_string(nowhere.segment)).c_str(),
                             std::runtime_error);
    }
    CHECK_THROWS_WITH_AS(levels.load({2, 3}), ("no level named GONE in " + game.folder.path.string()).c_str(),
                         std::runtime_error);
}

TEST_CASE("a level by its name alone is that of the first segment with the objects of the same name") {
    LevelFolder game;
    const auto install = game.install();
    const LevelLibrary levels(install, &game.tables);
    const auto hall = levels.load(levels.find("hall"));
    CHECK(hall.place == LevelPlace{2, 2});
    CHECK(hall.props.refused == 1);
    const auto cave = levels.load(levels.find("cave"));
    CHECK(cave.place == LevelPlace{2, 1});
    CHECK(cave.props.refused == 2);

    game.tables.segments.segments.clear();
    const auto unplaced = levels.load(levels.find("hall"));
    CHECK(!unplaced.place);
    CHECK(!unplaced.settings);
    CHECK(unplaced.props.refused == 1);
}

TEST_CASE("without tables a level has its walls alone") {
    LevelFolder game;
    const auto install = game.install();
    const LevelLibrary levels(install);
    const auto hall = levels.load(levels.find("hall"));
    CHECK(!hall.place);
    CHECK(hall.props.refused == 0);
    CHECK(hall.bsp.models.size() == 1);
    CHECK_THROWS_AS(levels.load({1, 1}), std::runtime_error);
}
