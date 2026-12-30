#include "engine/effects/stream.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace odl::effects {

namespace {

using formats::Vec3;

constexpr float frames_per_second = 18.0F;
// The point a stream is aimed at sways from side to side of its target.
constexpr float sway_reach = 512.0F;
constexpr float sway_speed = 1024.0F;
constexpr float grown_at_share_of_the_way = 0.75F;
constexpr float lifted_past_share_of_reach = 0.75F;
constexpr float slowing = 0.25F;
// A cloud starts at the effect, moves to its target and stays there once it is within this distance.
constexpr float cloud_speed = 2048.0F;
constexpr float cloud_arrives_within = 1024.0F;
constexpr int cloud_radius = 3072;
constexpr int cloud_thickness = 200;
// The game moves a cloud and the sway only in frames that emit a part. This is the length of such a frame at 60
// frames a second.
constexpr float frame_seconds = 1.0F / 60.0F;
// A part touches creatures within this distance of the stream, or as far as the stream's target is.
constexpr float least_range = 8191.0F;
constexpr float radius_for_a_part = 0.75F;
// In 1,024ths of a turn, to either side of where the creature faces.
constexpr float guards_within = 280.0F;

// A stream of small sprites that grow, fast and with a long reach.
Stream spray_of(std::uint16_t texture, Blend blend, float speed, float seconds, float reach, float touches_within) {
    return {.textures = {texture},
            .blend = blend,
            .interval = 0.025F,
            .first_half_size = 128.0F,
            .last_half_size = 640.0F,
            .speed = speed,
            .seconds = seconds,
            .reach = reach,
            .fading_seconds = 0.5F,
            .touches_within = touches_within};
}

// A spray of three textures, with a separate part size for each.
Stream mixed_spray_of(std::array<std::uint16_t, 3> textures, std::array<float, 3> scales, float speed, float reach,
                      float touches_within) {
    Stream stream = spray_of(textures[0], Blend::Alpha, speed, 2.5F, reach, touches_within);
    stream.textures = textures;
    stream.scales = scales;
    return stream;
}

// Large, half transparent sprites with a short reach that sink near its end.
Stream mist_of(std::uint16_t texture, float seconds, float reach) {
    return {.textures = {texture},
            .interval = 0.05F,
            .first_half_size = 96.0F,
            .last_half_size = 1024.0F,
            .speed = 2048.0F,
            .opacity = 128.0F,
            .seconds = seconds,
            .lift = -128.0F,
            .reach = reach,
            .fading_seconds = 1.5F,
            .touches_within = 1024.0F};
}

Stream cloud_of(std::uint16_t texture) {
    return {.textures = {texture},
            .interval = 0.035F,
            .first_half_size = 96.0F,
            .last_half_size = 1024.0F,
            .speed = 2048.0F,
            .opacity = 80.0F,
            .seconds = 20.0F,
            .fading_seconds = 1.5F,
            .cloud = true};
}

Vec3 along_the_ground(float turned) {
    const float angle = turned * (2.0F * std::numbers::pi_v<float> / 1024.0F);
    return {std::sin(angle), 0.0F, std::cos(angle)};
}

using Creatures = std::vector<std::pair<std::uint32_t, Body>>;

// The first creature that a part touches on a step (1.5C `00527190` and `004d2830`, Steam `00549550`): by a cylinder
// about its body, and once it is within the step of being as deep in it as it will get.
std::optional<std::uint32_t> touched_by(const StreamPart& part, const Vec3& from, const Stream& stream,
                                        const Creatures& creatures) {
    const Vec3 step = part.position - from;
    const float flat = std::hypot(step.x, step.z);
    std::optional<std::uint32_t> first;
    float nearest = length(step);
    for (const auto& [number, body] : creatures) {
        const float radius = radius_for_a_part * body.radius;
        const float wide = radius + stream.touches_within;
        const bool over_the_part =
            body.position.y - radius > std::max(from.y, part.position.y) + stream.touches_within;
        const bool under_the_part = body.position.y + body.height + radius <
                                    std::min(from.y, part.position.y) - stream.touches_within;
        if (number == part.source || over_the_part || under_the_part) {
            continue;
        }
        const Vec3 to_it{body.position.x - from.x, 0.0F, body.position.z - from.z};
        const float apart = length(to_it);
        const float ahead = flat > 0.0F ? (to_it.x * step.x + to_it.z * step.z) / flat : 0.0F;
        if (ahead <= 0.0F) {
            if (stream.upwards && apart < wide) {
                return number;
            }
            continue;
        }
        const float beside = std::sqrt(std::max(apart * apart - ahead * ahead, 0.0F));
        const bool past_the_step = ahead > flat;
        const float from_the_end =
            std::hypot(body.position.x - part.position.x, body.position.z - part.position.z);
        const float touches_after = std::abs(apart - radius + beside);
        if (beside < wide && (!past_the_step || from_the_end < wide) && touches_after < nearest) {
            first = number;
            nearest = touches_after;
        }
    }
    return first;
}

} // namespace

std::optional<Stream> stream_of(EffectKind kind) {
    switch (kind.number) {
    case 22: return cloud_of(128);
    case 33: return cloud_of(127);
    case 24: return mist_of(124, 2.1F, 4096.0F);
    case 67: return mist_of(127, 1.2F, 2048.0F);
    case 134: {
        Stream stream = mist_of(127, 1.75F, 5120.0F);
        stream.last_half_size = 1280.0F;
        stream.speed = 2560.0F;
        stream.fading_seconds = 1.25F;
        stream.touches_within = 1536.0F;
        stream.slows = true;
        return stream;
    }
    case 135:
        return Stream{.textures = {110},
                      .blend = Blend::Additive,
                      .interval = 0.05F,
                      .first_half_size = 128.0F,
                      .last_half_size = 1024.0F,
                      .speed = 3072.0F,
                      .seconds = 1.0F,
                      .lift = -1024.0F,
                      .reach = 3072.0F,
                      .fading_seconds = 0.35F,
                      .speed_once_landed = 3072.0F,
                      .touches_within = 1024.0F,
                      .slows = true,
                      .upwards = true};
    case 25: return spray_of(110, Blend::Additive, 4096.0F, 3.0F, 3072.0F, 512.0F);
    case 35: return spray_of(128, Blend::Alpha, 4096.0F, 3.0F, 3072.0F, 1024.0F);
    case 69: return spray_of(110, Blend::Additive, 4096.0F, 2.5F, 8192.0F, 1024.0F);
    case 90: return spray_of(109, Blend::Alpha, 12840.0F, 2.5F, 12288.0F, 768.0F);
    case 94: return spray_of(128, Blend::Alpha, 4096.0F, 3.0F, 7168.0F, 1536.0F);
    case 124: return spray_of(110, Blend::Additive, 4096.0F, 2.0F, 5120.0F, 512.0F);
    case 136: return spray_of(110, Blend::Additive, 4096.0F, 3.0F, 8192.0F, 1024.0F);
    case 31: {
        Stream stream = mixed_spray_of({11, 8, 10}, {0.2F, 0.35F, 1.0F}, 8192.0F, 8192.0F, 512.0F);
        stream.second_stays = true;
        return stream;
    }
    case 91: {
        Stream stream = mixed_spray_of({24, 23, 124}, {0.2F, 0.35F, 1.0F}, 8192.0F, 6144.0F, 512.0F);
        stream.second_stays = true;
        return stream;
    }
    case 41: {
        Stream stream = mixed_spray_of({31, 31, 31}, {0.6F, 0.5F, 0.4F}, 6048.0F, 6144.0F, 768.0F);
        stream.interval = 0.015F;
        return stream;
    }
    default: return std::nullopt;
    }
}

// 1.5C `00526410` and `00526dd0` send the parts, `00527480` and `00527a80` move them.
std::vector<StreamTouch> Flow::advance(const Stream& stream, const Effect& effect, float seconds_gone_by,
                                       Random& random, const Obstacle& obstacle, const Surroundings& around) {
    const float before = seconds;
    seconds += seconds_gone_by;
    const auto frames_by = [](float at) { return static_cast<int>(at * frames_per_second); };
    const auto parts_by = [&](float at) { return static_cast<int>(at / stream.interval); };
    const auto offset = [&](int range) { return static_cast<float>(random.below(range) - range / 2); };
    const bool mixed = stream.textures[1] != 0;
    const float share_of_frames = std::min(frame_seconds / stream.interval, 1.0F);
    const Vec3 aim = effect.end - effect.position;
    const float away = length(aim);
    if (stream.cloud && !cloud_at) {
        cloud_at = effect.position;
    }

    if (const int due = parts_by(seconds) - parts_by(before); due > 0 && before < stream.seconds) {
        Vec3 origin = effect.position;
        Vec3 heading{0.0F, 1.0F, 0.0F};
        float grown_at = 0.0F;
        if (stream.cloud) {
            origin = arrived || length(effect.end - *cloud_at) < cloud_arrives_within ? effect.end : *cloud_at;
        } else if (away > 0.0F) {
            const Vec3 ahead = aim * (1.0F / away);
            const Vec3 across =
                std::abs(ahead.y) < 0.96875F ? Vec3{ahead.z, 0.0F, -ahead.x} : Vec3{1.0F, 0.0F, 0.0F};
            const float swayed_by =
                std::fmod(sway_speed * before * share_of_frames + sway_reach, 4.0F * sway_reach);
            const float sway = sway_reach - std::abs(swayed_by - 2.0F * sway_reach);
            const Vec3 swayed = aim + across * sway;
            grown_at = length(swayed) * grown_at_share_of_the_way;
            if (!stream.upwards) {
                heading = swayed * (1.0F / length(swayed));
            }
        }
        for (int sent = 0; sent < due && (stream.cloud || away > 0.0F); ++sent) {
            StreamPart part;
            part.direction = heading;
            part.speed = stream.speed;
            part.grown_at = grown_at;
            part.source = effect.bound.source;
            // Parts emitted in the same time slice are spaced by the distance that one flies between two of
            // them.
            part.position = origin + heading * (static_cast<float>(sent) * stream.interval * stream.speed);
            if (stream.cloud) {
                const Vec3 out = along_the_ground(static_cast<float>(random.below(1024)));
                part.position = part.position + out * static_cast<float>(random.below(cloud_radius));
                part.position.y += static_cast<float>(cloud_thickness - random.below(cloud_thickness));
            } else {
                const int jitter = mixed ? 320 : 128;
                part.position = part.position + Vec3{offset(jitter), offset(jitter), offset(jitter)};
            }
            part.variant = static_cast<std::uint8_t>(mixed ? random.below(4) : 0);
            part.first_frame = static_cast<std::uint16_t>(random.below(65536));
            parts.push_back(part);
        }
    }
    if (stream.cloud && !arrived) {
        const Vec3 way = effect.end - *cloud_at;
        const float left = length(way);
        arrived = left < cloud_arrives_within;
        cloud_at = arrived ? effect.end
                           : *cloud_at + way * (cloud_speed * seconds_gone_by * share_of_frames / left);
    }

    Creatures creatures;
    if (!stream.cloud && !parts.empty() && around.creatures) {
        creatures = around.creatures();
        const float range = std::max(away, least_range);
        std::erase_if(creatures, [&](const auto& creature) {
            return length(creature.second.position - effect.position) > range + creature.second.radius;
        });
    }
    std::vector<StreamTouch> touches;
    const int frames_gone_by = frames_by(seconds) - frames_by(before);
    for (auto& part : parts) {
        if (!stream.cloud && !(stream.second_stays && part.variant == 2)) {
            part.frames_gone_by = static_cast<std::uint16_t>(part.frames_gone_by + frames_gone_by);
        }
        if (part.fading) {
            part.seconds_fading += seconds_gone_by;
            part.position = part.position + part.direction * (seconds_gone_by * stream.speed_once_landed);
            continue;
        }
        if (stream.cloud) {
            part.flown += seconds_gone_by;
            part.fading = part.flown >= cloud_appearing_seconds;
            continue;
        }
        const Vec3 from = part.position;
        const float step = seconds_gone_by * part.speed;
        if (stream.slows) {
            part.speed -= step * slowing;
        }
        part.position = from + part.direction * step;
        if (stream.lift != 0.0F && part.flown > stream.reach * lifted_past_share_of_reach) {
            part.position.y += seconds_gone_by * stream.lift;
        }
        part.flown += seconds_gone_by * stream.speed;
        const auto touched = touched_by(part, from, stream, creatures);
        bool lands = touched.has_value();
        if (touched) {
            switch (around.guard_of ? around.guard_of(*touched, effect.position, guards_within) : Guard::None) {
            case Guard::None:
                touches.push_back({*touched, part.source, part.position});
                break;
            case Guard::Stops:
                part.position = from;
                break;
            case Guard::SendsBack:
                part.position = from;
                part.direction = way_back(from, part.direction, part.source, random, around);
                part.source = touched;
                part.flown = 0.0F;
                lands = false;
                break;
            }
        } else if (const auto stopped_at = obstacle ? obstacle(from, part.position) : std::nullopt) {
            part.position = *stopped_at;
            lands = true;
        } else {
            lands = part.flown > stream.reach;
        }
        if (lands) {
            // It drifts back the way it came, scattered sideways and upwards.
            const Vec3 scattered =
                part.direction * -1.0F + Vec3{offset(1024), static_cast<float>(random.below(512)), offset(1024)};
            const float size = length(scattered);
            part.direction = size > 0.0F ? scattered * (1.0F / size) : Vec3{0.0F, 1.0F, 0.0F};
            part.fading = true;
        }
    }
    std::erase_if(parts, [&](const StreamPart& part) {
        return part.fading && part.seconds_fading >= stream.fading_seconds;
    });
    return touches;
}

} // namespace odl::effects
