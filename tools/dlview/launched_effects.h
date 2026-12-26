#pragma once

#include "effect_library.h"

#include "engine/effects/billboard.h"
#include "engine/effects/effect_system.h"
#include "engine/effects/light.h"
#include "engine/effects/lightning.h"
#include "engine/effects/effect_lives.h"
#include "engine/formats/vec3.h"
#include "engine/level/lighting.h"
#include "engine/render/billboard_renderer.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <random>
#include <set>
#include <string_view>
#include <vector>

// The lit effects that the viewer launches from the camera, by the names the command line takes
// and in the order of the keys 1 to 5.
struct Launch {
    std::string_view name;
    odl::effects::LitKind kind;
};

inline constexpr std::array<Launch, 5> launches{{{"fire", odl::effects::LitKind::FireMissile},
                                                 {"bolt", odl::effects::LitKind::Bolt},
                                                 {"shadow", odl::effects::LitKind::ShadowMissile},
                                                 {"orb", odl::effects::LitKind::Orb},
                                                 {"swirl", odl::effects::LitKind::Swirl}}};

// One of those names, or the game's number of a kind of effect that the code runs.
std::optional<odl::effects::EffectKind> launch_named(std::string_view name);

// The effects launched and what they have left, with the light of each for a frame and what is
// drawn of them, and the emitters that props carry. Positions are in world units.
class LaunchedEffects {
public:
    struct Lit {
        odl::formats::Vec3 position;
        odl::effects::Light light;
    };

    // `import_dir` as `EffectLibrary` takes it. An effect texture is given to `renderer` when
    // something is first drawn with it.
    LaunchedEffects(const std::filesystem::path& game_dir, const std::filesystem::path& import_dir,
                    odl::render::BillboardRenderer& renderer);

    // `ahead` is a unit vector. A kind that flies starts at the camera; one that stays is put
    // ahead of it, no farther than `obstacle` lets it.
    void launch(odl::effects::EffectKind kind, const odl::formats::Vec3& camera, const odl::formats::Vec3& ahead,
                const odl::effects::Obstacle& obstacle);
    // `lighting_at` says what lights the particles of a lit kind.
    void advance(float seconds, const odl::effects::Obstacle& obstacle, const odl::formats::Vec3& camera,
                 const odl::effects::LightingAt& lighting_at = {});
    // An emitter of a kind, put ahead of the camera as an effect that stays, which emits for as
    // long as its kind does. One drawn as rings sends them to the right of the camera.
    void emit(std::size_t kind, const odl::formats::Vec3& camera, const odl::formats::Vec3& ahead,
              const odl::effects::Obstacle& obstacle);
    // The emitter of a prop, which emits until it is removed.
    std::optional<odl::effects::Emitters::Id> add_emitter(const odl::level::CarriedEmitter& emitter);
    // Its particles stay until they end.
    void remove_emitter(odl::effects::Emitters::Id id);
    void clear();

    const std::vector<Lit>& lights() const { return lights_; }
    std::size_t alive() const { return effects_.alive().size(); }
    std::size_t particles() const { return effects_.emitters().particle_count(); }
    // To be called inside the render pass, after what the effects are drawn over.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const odl::render::BillboardRenderer::View& view);

private:
    void light_the_frame(bool flicker_anew);
    void show_the_frame(const odl::formats::Vec3& camera, const odl::effects::LightingAt& lighting_at);
    void load_texture(std::uint16_t number);
    odl::formats::Vec3 staying(const odl::formats::Vec3& camera, const odl::formats::Vec3& ahead,
                               const odl::effects::Obstacle& obstacle) const;

    EffectLibrary library_;
    odl::effects::EffectSystem effects_;
    odl::render::BillboardRenderer& renderer_;
    std::vector<odl::effects::Billboard> billboards_;
    std::vector<odl::effects::Lightning> lightning_;
    std::set<std::uint16_t> unreadable_;
    std::minstd_rand flickering_;
    std::vector<odl::effects::Flicker> flickers_;
    std::vector<Lit> lights_;
    double seconds_ = 0.0;
};
