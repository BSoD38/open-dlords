#include "installs.h"
#include "temporary_directory.h"
#include "wav_file.h"

#include "engine/assets/install.h"
#include "engine/assets/speech_files.h"
#include "engine/audio/sound.h"
#include "engine/formats/io.h"
#include "engine/formats/npc_pak.h"
#include "engine/formats/npc_script.h"
#include "engine/simulation/spoken_lines.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

using namespace odl;
using simulation::SpokenLines;
using doctest::Approx;
using Files = std::vector<std::filesystem::path>;
using Speakers = std::vector<std::size_t>;

namespace {

// `speaker` is also the number of its script.
SpokenLines::Line line(std::size_t speaker, const std::string& file, float seconds, bool overhead = false) {
    return {speaker, static_cast<std::int32_t>(speaker), "", overhead, SpokenLines::Recording{file, seconds}};
}

Files started_after(SpokenLines& lines, float seconds, bool in_a_conversation = false) {
    lines.advance(seconds, in_a_conversation);
    Files files;
    std::ranges::transform(lines.started(), std::back_inserter(files), &SpokenLines::Started::file);
    return files;
}

Speakers cut_off(const SpokenLines& lines) { return {lines.cut_off().begin(), lines.cut_off().end()}; }

} // namespace

TEST_CASE("speech: a speaker's lines are heard one after the other, and different speakers at once") {
    SpokenLines lines;
    lines.say(line(1, "first", 2.0F));
    lines.say(line(1, "second", 1.0F));
    lines.say(line(2, "other", 5.0F));
    CHECK(started_after(lines, 0.1F) == Files{"first", "other"});
    CHECK(started_after(lines, 1.5F).empty());
    CHECK(started_after(lines, 0.5F) == Files{"second"});
    lines.say(line(1, "third", 1.0F));
    CHECK(started_after(lines, 0.5F).empty());
    CHECK(started_after(lines, 0.5F) == Files{"third"});

    // The NPC of script 55 lets that of 54 finish.
    lines.say(line(55, "late", 1.0F));
    CHECK(started_after(lines, 0.1F) == Files{"late"});
    CHECK(cut_off(lines).empty());
    lines.silence();
    lines.say(line(54, "before", 1.0F));
    lines.say(line(55, "after", 1.0F));
    CHECK(started_after(lines, 0.5F) == Files{"before"});
    CHECK(cut_off(lines) == Speakers{2, 1, 55});
    CHECK(started_after(lines, 0.5F) == Files{"after"});
}

TEST_CASE("speech: a conversation that the player clicks through is cut off, and holds up nothing that follows") {
    SpokenLines lines;
    lines.say(line(1, "of a passer-by", 20.0F, true));
    lines.say(line(87, "long", 20.0F));
    lines.say(line(87, "waits", 20.0F));
    CHECK(started_after(lines, 0.1F, true) == Files{"long", "of a passer-by"});

    lines.cut_off_conversation(87);
    CHECK(started_after(lines, 0.1F, true).empty());
    CHECK(cut_off(lines) == Speakers{87});
    lines.say(line(87, "answer", 20.0F));
    CHECK(started_after(lines, 0.1F, true) == Files{"answer"});
    CHECK(cut_off(lines).empty());

    lines.cut_off_conversation(87);
    lines.say(line(87, "be off", 1.0F, true));
    lines.say(line(88, "goblin", 1.0F, true));
    CHECK(started_after(lines, 0.1F) == Files{"be off"});
    CHECK(cut_off(lines) == Speakers{87});
    CHECK(started_after(lines, 1.0F) == Files{"goblin"});
    CHECK(cut_off(lines).empty());
}

TEST_CASE("speech: a remark and a message of the same speaker cut each other off") {
    SpokenLines lines;
    lines.say(line(1, "greeting", 20.0F, true));
    CHECK(started_after(lines, 0.1F) == Files{"greeting"});
    lines.say(line(1, "message", 20.0F));
    CHECK(started_after(lines, 0.1F, true) == Files{"message"});
    CHECK(cut_off(lines) == Speakers{1});
    lines.say(line(1, "remark", 20.0F, true));
    CHECK(started_after(lines, 0.1F) == Files{"remark"});
    CHECK(cut_off(lines) == Speakers{1});
}

TEST_CASE("speech: at most 32 lines are heard or wait") {
    SpokenLines lines;
    for (int i = 0; i < 40; ++i) {
        lines.say(line(1, std::to_string(i), 1.0F));
    }
    Files all;
    for (int i = 0; i < 50; ++i) {
        for (const auto& file : started_after(lines, 1.0F)) {
            all.push_back(file);
        }
    }
    CHECK(all.size() == 32);
    CHECK(all.back() == "31");
}

TEST_CASE("speech: the lines over heads take turns, for as long as they are spoken or take to read") {
    SpokenLines lines;
    lines.say(line(1, "one", 2.0F, true));
    lines.say({2, 2, std::string(19, 'a'), true, std::nullopt});
    lines.say(line(1, "three", 1.0F, true));
    CHECK(lines.overhead() == nullptr);
    CHECK(lines.overhead_of(1) == 2);
    CHECK(started_after(lines, 0.1F) == Files{"one"});
    REQUIRE(lines.overhead() != nullptr);
    CHECK(lines.overhead()->speaker == 1);
    CHECK(started_after(lines, 2.0F).empty());
    REQUIRE(lines.overhead() != nullptr);
    CHECK(lines.overhead()->speaker == 2);
    CHECK(lines.overhead_of(1) == 1);
    CHECK(started_after(lines, 2.9F).empty());
    CHECK(started_after(lines, 0.2F) == Files{"three"});
    // The last one is over, and is shown for 2 seconds more.
    CHECK(started_after(lines, 1.0F).empty());
    CHECK(lines.overhead_of(1) == 0);
    CHECK(started_after(lines, 1.9F).empty());
    REQUIRE(lines.overhead() != nullptr);
    CHECK(lines.overhead()->speaker == 1);
    CHECK(started_after(lines, 0.2F).empty());
    CHECK(lines.overhead() == nullptr);

    SUBCASE("a line that is taken back is heard until the next one of its speaker") {
        lines.say(line(1, "taken back", 2.0F, true));
        CHECK(started_after(lines, 0.1F) == Files{"taken back"});
        lines.say(line(1, "kept", 2.0F, true));
        lines.keep_overhead(1, 1);
        CHECK(lines.overhead_of(1) == 1);
        CHECK(started_after(lines, 0.1F) == Files{"kept"});
        CHECK(cut_off(lines) == Speakers{1});
        REQUIRE(lines.overhead() != nullptr);
    }
    SUBCASE("during a conversation they are only heard") {
        lines.say(line(1, "a", 2.0F, true));
        lines.say(line(2, "b", 2.0F, true));
        CHECK(started_after(lines, 0.1F, true) == Files{"a", "b"});
        CHECK(lines.overhead() == nullptr);
        CHECK(lines.overhead_of(1) == 0);
    }
}

TEST_CASE("speech: the recording of a message is found by its number, and a broken one is reported once") {
    CHECK(assets::SpeechFiles::name_of(3, 45) == "speech/003-1622wav/EC004500_003.wav");
    const TemporaryDirectory folder;
    const auto place = folder.path / "Speech" / "003-1622WAV";
    std::filesystem::create_directories(place);
    formats::write_file(place / "EC004500_003.WAV", wav_file(std::vector<std::int16_t>(11025), 22050));
    formats::write_file(place / "FC004600_003.WAV", wav_file(std::vector<std::int16_t>(11025), 22050));
    formats::write_file(place / "EC004700_003.WAV", std::vector<std::byte>(100));
    std::vector<std::string> reports;
    const assets::Install install(folder.path, [&](const std::string& message) { reports.push_back(message); });
    assets::SpeechFiles files(install);
    const auto found = files.find(3, 45);
    REQUIRE(found);
    CHECK(std::filesystem::exists(found->file));
    CHECK(found->seconds == Approx(0.5F));
    CHECK(!files.find(3, 46));
    CHECK(!files.find(4, 45));
    CHECK(reports.empty());
    CHECK(!files.find(3, 47));
    CHECK(!files.find(3, 47));
    CHECK(reports.size() == 1);
    CHECK_THROWS_AS(audio::seconds_of(place / "gone.wav"), std::runtime_error);
}

RELEASE_TEST_CASE("game data: the recordings of what the NPCs say are found by the numbers of the messages") {
    for (const auto& root : install_dirs<Release>()) {
        const assets::Install install(root, [](const std::string&) {});
        const auto scripts = formats::NpcPak::parse(formats::read_file(root / "NPCDATA.PAK"));
        std::size_t lines = 0;
        std::size_t recorded = 0;
        for (std::size_t script = 0; script < scripts.script_capacity(); ++script) {
            std::set<std::int32_t> said;
            for (const auto& instruction : formats::disassemble_npc_script(scripts.bytecode(script))) {
                const auto name = formats::npc_opcode_name(instruction.opcode);
                if (name == "msg" || name == "qa" || name == "priorityqa" || name == "blurbmsg") {
                    said.insert(instruction.operands.at(0).value);
                }
            }
            lines += said.size();
            for (const auto message : said) {
                const auto name = assets::SpeechFiles::name_of(static_cast<std::int32_t>(script), message);
                recorded += install.find(name) ? 1U : 0U;
            }
        }
        // Of the 1204 files in English. The rest of the lines were never recorded.
        CAPTURE(lines);
        CHECK(recorded == 1180);
    }
}
