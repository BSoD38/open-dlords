#pragma once

#include "engine/ui/pointer_animation.h"
#include "engine/ui/pointer_file.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace odl::platform {

// An animated pointer of the game as the cursor of the window system. SDL has to outlive it. Where the window system
// takes no such cursor, the one that it had stays.
class Cursor {
public:
    explicit Cursor(ui::PointerFile file);

    void press() { animation_.press(); }
    // Shows the image for `seconds` later, in the size for `window`.
    void advance(float seconds, SDL_Window* window);

private:
    struct Destroy {
        void operator()(SDL_Cursor* cursor) const { SDL_DestroyCursor(cursor); }
    };

    void make_cursors();

    ui::PointerFile file_;
    ui::PointerAnimation animation_;
    std::uint32_t scale_ = 0;
    // How many pixels a unit of the window has. The window system takes the size of a cursor in those units.
    float density_ = 0;
    // One for each image.
    std::vector<std::unique_ptr<SDL_Cursor, Destroy>> cursors_;
};

} // namespace odl::platform
