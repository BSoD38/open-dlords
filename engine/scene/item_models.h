#pragma once

#include "engine/assets/install.h"
#include "engine/model/drawable.h"

#include <cstddef>
#include <functional>
#include <future>
#include <map>
#include <optional>

namespace odl::scene {

// The models of items that a scene has added to its renderer, by their numbers in the item model table.
class ItemModels {
public:
    // Reads a model. Called on any thread. Empty when the game has no file for the model.
    using Read = std::function<std::optional<model::Drawable>(std::size_t number)>;
    // Adds a model to the renderer and returns the renderer's number of it.
    using AddToRenderer = std::function<std::size_t(std::size_t number, model::Drawable drawable)>;

    // `install` has to outlive this object, and gets a report of each model that cannot be read or added.
    ItemModels(const assets::Install& install, Read read, AddToRenderer add_to_renderer);

    bool contains(std::size_t number) const { return added_.contains(number); }
    // Returns the renderer's number of a model, which is read and added first if the renderer lacks it. Empty for a
    // model that cannot be shown.
    std::optional<std::size_t> load(std::size_t number);
    // The same without a pause of play: another thread reads a model that the renderer lacks, and the result is empty
    // until `add_one_read` has added the model.
    std::optional<std::size_t> find_or_request(std::size_t number);
    // Adds one of the requested models that have been read. False when there is none. To be called once per frame.
    bool add_one_read();
    // Adds the model that `drawable` returns, unless the renderer has it.
    void add(std::size_t number, const std::function<std::optional<model::Drawable>()>& drawable);
    void clear();

private:
    const assets::Install& install_;
    const Read read_;
    const AddToRenderer add_to_renderer_;
    std::map<std::size_t, std::optional<std::size_t>> added_;
    std::map<std::size_t, std::future<std::optional<model::Drawable>>> requested_;
};

} // namespace odl::scene
