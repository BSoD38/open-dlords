#include "engine/scene/item_models.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <string>
#include <utility>

namespace odl::scene {

ItemModels::ItemModels(const assets::Install& install, Read read, AddToRenderer add_to_renderer)
    : install_(install), read_(std::move(read)), add_to_renderer_(std::move(add_to_renderer)) {}

std::optional<std::size_t> ItemModels::load(std::size_t number) {
    if (!contains(number)) {
        auto request = requested_.extract(number);
        add(number, [&] { return request ? request.mapped().get() : read_(number); });
    }
    return added_.at(number);
}

std::optional<std::size_t> ItemModels::find_or_request(std::size_t number) {
    if (const auto added = added_.find(number); added != added_.end()) {
        return added->second;
    }
    if (!requested_.contains(number)) {
        requested_.emplace(number, std::async(std::launch::async, read_, number));
    }
    return std::nullopt;
}

bool ItemModels::add_one_read() {
    const auto read = std::ranges::find_if(requested_, [](const auto& request) {
        return request.second.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    });
    if (read == requested_.end()) {
        return false;
    }
    auto request = requested_.extract(read);
    add(request.key(), [&] { return request.mapped().get(); });
    return true;
}

void ItemModels::add(std::size_t number, const std::function<std::optional<model::Drawable>()>& drawable) {
    const auto [added, is_new] = added_.try_emplace(number);
    if (!is_new) {
        return;
    }
    try {
        if (auto made = drawable()) {
            added->second = add_to_renderer_(number, std::move(*made));
        }
    } catch (const std::exception& error) {
        install_.report("item model " + std::to_string(number) + ": " + error.what());
    }
}

void ItemModels::clear() {
    added_.clear();
    requested_.clear();
}

} // namespace odl::scene
