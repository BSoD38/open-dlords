#include "engine/platform/film.h"

#include "engine/platform/film_file.h"
#include "engine/render/sprite_renderer.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace odl::platform {

namespace {

// After a longer pause between two frames, as when the window is dragged, the film goes on from where it was.
constexpr double max_step_seconds = 0.1;

// Silent when there is no audio device.
class FilmSound {
public:
    FilmSound(const FilmFile::Sound& sound, float volume)
        : bytes_per_second_(static_cast<double>(sound.channels) * sound.rate * sizeof(std::int16_t)) {
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            return;
        }
        has_audio_ = true;
        const SDL_AudioSpec spec{SDL_AUDIO_S16, sound.channels, sound.rate};
        stream_.reset(SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr));
        SDL_SetAudioStreamGain(stream_.get(), volume);
    }
    ~FilmSound() {
        stream_.reset();
        if (has_audio_) {
            SDL_QuitSubSystem(SDL_INIT_AUDIO);
        }
    }
    FilmSound(const FilmSound&) = delete;
    FilmSound& operator=(const FilmSound&) = delete;

    void add(const std::vector<std::int16_t>& samples) {
        const auto bytes = samples.size() * sizeof(std::int16_t);
        if (SDL_PutAudioStreamData(stream_.get(), samples.data(), static_cast<int>(bytes))) {
            bytes_added_ += bytes;
        }
    }
    void pause(bool paused) {
        paused ? SDL_PauseAudioStreamDevice(stream_.get()) : SDL_ResumeAudioStreamDevice(stream_.get());
    }
    // Empty when all that was added has been played.
    std::optional<double> seconds_heard() const {
        const int waiting = SDL_GetAudioStreamQueued(stream_.get());
        if (waiting <= 0) {
            return std::nullopt;
        }
        return (static_cast<double>(bytes_added_) - waiting) / bytes_per_second_;
    }

private:
    struct Destroy {
        void operator()(SDL_AudioStream* stream) const { SDL_DestroyAudioStream(stream); }
    };

    double bytes_per_second_;
    bool has_audio_ = false;
    std::unique_ptr<SDL_AudioStream, Destroy> stream_;
    std::size_t bytes_added_ = 0;
};

class HiddenCursor {
public:
    HiddenCursor() { SDL_HideCursor(); }
    ~HiddenCursor() {
        if (was_visible_) {
            SDL_ShowCursor();
        }
    }
    HiddenCursor(const HiddenCursor&) = delete;
    HiddenCursor& operator=(const HiddenCursor&) = delete;

private:
    bool was_visible_ = SDL_CursorVisible();
};

} // namespace

ui::Rect place_of_film(VkExtent2D film, VkExtent2D extent) {
    const auto width = static_cast<float>(film.width);
    const auto height = static_cast<float>(film.height);
    const auto screen_width = static_cast<float>(extent.width);
    const auto screen_height = static_cast<float>(extent.height);
    const float scale = std::min(screen_width / std::max(width, 800.0F), screen_height / std::max(height, 600.0F));
    return {(screen_width - width * scale) / 2.0F, (screen_height - height * scale) / 2.0F, width * scale,
            height * scale};
}

double time_in_film(double seconds, double passed, std::optional<double> heard) {
    // The device takes the sound in pieces, so the picture follows it smoothly and not at once.
    constexpr double share_per_call = 0.1;
    const double now = seconds + passed;
    return heard ? now + (*heard - now) * share_per_call : now;
}

bool play_film(const std::filesystem::path& file, const FilmScreen& screen, float volume) {
    FilmFile film(file);
    const auto* frame = film.next_frame();
    if (frame == nullptr) {
        return true;
    }
    constexpr std::uint32_t texture = 0;
    render::SpriteRenderer renderer(screen.device, screen.target.render_pass());
    const HiddenCursor hidden_cursor;
    std::optional<FilmSound> sound;
    if (const auto format = film.sound()) {
        sound.emplace(*format, volume);
        sound->add(film.take_samples());
        sound->pause(false);
    }
    bool is_new_frame = true;
    bool is_paused = false;
    double seconds = 0;
    double frame_ends = film.seconds_per_frame();
    Uint64 last = SDL_GetTicksNS();
    while (true) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED: SDL_PushEvent(&event); return false;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: screen.target.resize(screen.window.pixels()); break;
            case SDL_EVENT_KEY_UP:
            case SDL_EVENT_MOUSE_BUTTON_UP: screen.overlay.handle(event); break;
            case SDL_EVENT_KEY_DOWN:
                if (event.key.repeat) {
                    break;
                }
                if (event.key.scancode == SDL_SCANCODE_ESCAPE) {
                    return false;
                }
                if (event.key.scancode == SDL_SCANCODE_SPACE) {
                    is_paused = !is_paused;
                    if (sound) {
                        sound->pause(is_paused);
                    }
                }
                break;
            default: break;
            }
        }
        const Uint64 now = SDL_GetTicksNS();
        const double passed = std::min(static_cast<double>(now - std::exchange(last, now)) * 1e-9, max_step_seconds);
        if (!is_paused) {
            seconds = time_in_film(seconds, passed, sound ? sound->seconds_heard() : std::nullopt);
        }
        for (; seconds >= frame_ends; frame_ends += film.seconds_per_frame()) {
            frame = film.next_frame();
            if (frame == nullptr) {
                return true;
            }
            if (sound) {
                sound->add(film.take_samples());
            }
            is_new_frame = true;
        }
        if (std::exchange(is_new_frame, false)) {
            renderer.set_texture(texture, *frame);
        }
        const bool is_drawn = screen.target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                const ui::Sprite sprite{
                    .texture = texture,
                    .source = {0, 0, static_cast<float>(frame->width), static_cast<float>(frame->height)},
                    .target = place_of_film({frame->width, frame->height}, extent),
                    .filter = ui::Filter::Linear};
                renderer.draw(commands, extent, std::array{sprite});
            },
            {0.0F, 0.0F, 0.0F, 1.0F});
        if (!is_drawn) {
            SDL_Delay(20);
        }
    }
}

} // namespace odl::platform
