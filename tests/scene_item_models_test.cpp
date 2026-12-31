#include "temporary_directory.h"

#include "engine/scene/item_models.h"

#include <doctest/doctest.h>

#include <chrono>
#include <future>
#include <map>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace odl;

namespace {

constexpr std::size_t good = 3;
constexpr std::size_t without_a_file = 4;
constexpr std::size_t broken = 5;
constexpr std::size_t refused = 6;

// Item models whose files another thread can read only once `files_open` is set.
struct Fixture {
    TemporaryDirectory folder;
    std::vector<std::string> reports;
    assets::Install install{folder.path, [this](const std::string& message) { reports.push_back(message); }};
    std::promise<void> files_open;
    std::shared_future<void> opened = files_open.get_future().share();
    std::vector<std::size_t> added;
    scene::ItemModels models{install,
                             [opened = opened](std::size_t number) -> std::optional<model::Drawable> {
                                 opened.wait();
                                 if (number == broken) {
                                     throw std::runtime_error("no Granny file");
                                 }
                                 return number == without_a_file ? std::nullopt
                                                                 : std::optional<model::Drawable>(std::in_place);
                             },
                             [this](std::size_t number, const model::Drawable&) {
                                 if (number == refused) {
                                     throw std::runtime_error("too many bones");
                                 }
                                 added.push_back(number);
                                 return 100 + number;
                             }};

    void add_one() {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!models.add_one_read()) {
            REQUIRE(std::chrono::steady_clock::now() < deadline);
            std::this_thread::yield();
        }
    }
};

} // namespace

TEST_CASE("an item model that play asks for is read on another thread and added once it is there") {
    Fixture game;
    CHECK(!game.models.find_or_request(good));
    CHECK(!game.models.add_one_read());
    CHECK(!game.models.find_or_request(good));
    CHECK(!game.models.contains(good));

    game.files_open.set_value();
    game.add_one();
    CHECK(game.models.find_or_request(good) == 100 + good);
    CHECK(game.models.load(good) == 100 + good);
    CHECK(!game.models.add_one_read());
    CHECK(game.added == std::vector{good});
}

TEST_CASE("an item model that cannot be shown is reported once and not read again") {
    Fixture game;
    game.files_open.set_value();
    for (const auto number : {without_a_file, broken, refused}) {
        CAPTURE(number);
        CHECK(!game.models.find_or_request(number));
        game.add_one();
        CHECK(!game.models.find_or_request(number));
        CHECK(!game.models.add_one_read());
        CHECK(!game.models.load(number));
    }
    CHECK(game.reports == std::vector<std::string>{"item model 5: no Granny file", "item model 6: too many bones"});
    CHECK(game.added.empty());
}

TEST_CASE("an item model that is needed at once is added once, also while another thread reads it") {
    Fixture game;
    CHECK(!game.models.find_or_request(good));
    game.files_open.set_value();
    CHECK(game.models.load(good) == 100 + good);
    CHECK(!game.models.add_one_read());

    CHECK(!game.models.find_or_request(7));
    game.models.add(7, [] { return std::optional<model::Drawable>(std::in_place); });
    game.add_one();
    CHECK(!game.models.add_one_read());
    CHECK(game.added == std::vector<std::size_t>{good, 7});

    game.models.clear();
    CHECK(!game.models.contains(good));
    CHECK(game.models.load(good) == 100 + good);
}
