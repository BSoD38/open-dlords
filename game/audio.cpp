#include "audio.h"

#include "engine/formats/io.h"

#include <algorithm>
#include <exception>
#include <stdexcept>
#include <string>
#include <utility>

using namespace odl;

namespace {

std::unique_ptr<audio::Mixer> open_mixer(const assets::Install& install) {
    try {
        return std::make_unique<audio::Mixer>(audio::Output::Device);
    } catch (const std::exception& error) {
        install.report(std::string("the game is silent: ") + error.what());
        return std::make_unique<audio::Mixer>(audio::Output::Null);
    }
}

} // namespace

GameAudio::GameAudio(const Game& game)
    : game_(game),
      reading_(std::async(std::launch::async, [&game] { return assets::SoundLibrary(game.install); })),
      mixer_(open_mixer(game.install)), music_{rules::Music(game.install.is_steam_version())} {}

void GameAudio::set_volumes(const formats::GameOptions& options) {
    const auto share = [](std::uint32_t percent) { return static_cast<float>(percent) / 100.0F; };
    const audio::Volumes volumes{share(options.master_volume), share(options.music_volume),
                                 share(options.speech_volume), share(options.sound_volume),
                                 share(options.ambient_volume)};
    mixer_->set_volumes(volumes);
    music_.gain = audio::gain_of(audio::Bus::Music, volumes);
}

void GameAudio::advance(float seconds, Play& play, bool in_the_menu) {
    const bool enters_the_menu = !std::exchange(in_the_menu_, in_the_menu) && in_the_menu;
    const bool is_another_game = std::exchange(loads_, play.loads()) != play.loads();
    if (enters_the_menu || is_another_game) {
        silence_the_play();
    }
    if (!in_the_menu) {
        mixer_->set_listener({play.camera().position(), play.camera().ahead()});
        for (const auto& started : play.take_sounds()) {
            start(started);
        }
        follow(play);
        speak(play.spoken_lines());
        surrounding_sounds_.advance(seconds, play, [this](std::int32_t number) { return sound(number); }, *mixer_);
    }
    play_music(seconds, play, in_the_menu);
}

void GameAudio::silence_the_play() {
    for (const auto bus : {audio::Bus::Speech, audio::Bus::Effects, audio::Bus::Ambient}) {
        mixer_->stop(bus);
    }
    followers_.clear();
    door_voices_.clear();
    speech_.clear();
    surrounding_sounds_ = {};
}

void GameAudio::fall_silent() {
    silence_the_play();
    mixer_->stop(audio::Bus::Music);
    music_.heard = music_.interrupted = {};
    music_.music.stopped();
}

void GameAudio::start(const simulation::Simulation::SoundStart& started) {
    if (started.door && started.ends_the_movement) {
        if (const auto moving = door_voices_.find(*started.door); moving != door_voices_.end()) {
            mixer_->stop(moving->second);
        }
    }
    const auto* found = sound(started.number);
    if (found == nullptr) {
        return;
    }
    std::optional<audio::Place> place;
    if (started.from) {
        place = {*started.from, started.full_within, started.silent_beyond};
    }
    const auto voice = mixer_->play(*found, audio::Bus::Effects, place);
    if (voice && started.creature) {
        followers_.push_back({*voice, *started.creature});
    }
    if (voice && started.door) {
        door_voices_.insert_or_assign(*started.door, *voice);
    }
}

void GameAudio::follow(const Play& play) {
    const auto actors = play.simulation().actors();
    const auto position_of = [&](std::uint32_t creature) -> std::optional<formats::Vec3> {
        if (creature == level::player_number) {
            return play.player().movement.feet();
        }
        const auto found = std::ranges::find(actors, creature,
                                             [](const simulation::Actor& actor) { return actor.creature.number; });
        return found == actors.end() ? std::nullopt : std::optional(found->life.position());
    };
    std::erase_if(followers_, [&](const Follower& follower) {
        const auto position = position_of(follower.creature);
        if (position) {
            mixer_->move(follower.voice, *position);
        }
        return !position || !mixer_->is_playing(follower.voice);
    });
}

void GameAudio::speak(const simulation::SpokenLines& lines) {
    const bool cut_off = std::exchange(times_silenced_, lines.times_silenced()) != lines.times_silenced();
    std::erase_if(speech_, [&](audio::Mixer::VoiceId voice) {
        if (cut_off) {
            mixer_->stop(voice);
        }
        return !mixer_->is_playing(voice);
    });
    for (const auto& file : lines.started()) {
        try {
            speech_.push_back(mixer_->stream(file, audio::Bus::Speech));
        } catch (const std::exception& error) {
            game_.install.report("a line is not heard: " + formats::text_of(file) + ": " + error.what());
        }
    }
}

void GameAudio::play_music(float seconds, const Play& play, bool in_the_menu) {
    using What = rules::Music::Order::What;
    if (const bool steam = play.goes_by_steam(data::RuleGroup::Music); steam != music_.music.is_steam_version()) {
        mixer_->stop(music_.heard);
        mixer_->stop(music_.interrupted);
        music_.heard = music_.interrupted = {};
        music_.music = rules::Music(steam);
    }
    const auto& simulation = play.simulation();
    const auto& player = play.player();
    const auto is_foe_in_sight = [&](const simulation::Actor& actor) {
        // Steam `0044b450`.
        constexpr float reach = 32768;
        constexpr float all_around = 512;
        return actor.life
            .away_as_a_foe(player.as_a_target(), player.movement.heading(), reach, all_around, simulation.paths())
            .has_value();
    };
    // A level that belongs to no segment has the music of most segments.
    constexpr std::size_t any_segment = 1;
    const auto* level = play.level();
    rules::Music::Moment now{
        .in_the_menu = in_the_menu,
        .segment = level == nullptr ? 0 : level->place ? level->place->segment : any_segment,
        .loads = play.loads(),
        .attacked = simulation.fighting().at_the_player,
        .kill = simulation.fighting().death,
        .player_is_dead = player.dead(),
        .foe_in_sight = false,
        .playing = mixer_->is_playing(music_.heard),
    };
    if (music_.music.in_a_fight() && !now.player_is_dead) {
        now.foe_in_sight = std::ranges::any_of(simulation.actors(), is_foe_in_sight);
    }
    const float fade = rules::Music::full_fade_seconds * music_.gain;
    for (const auto& order : music_.music.advance(seconds, now, music_.random)) {
        switch (order.what) {
        case What::Play:
            mixer_->stop(music_.heard);
            music_.heard = start_track(order.file);
            break;
        case What::Interrupt:
            mixer_->pause(music_.heard);
            music_.interrupted = music_.heard;
            music_.heard = start_track(order.file);
            break;
        case What::GoBack:
            mixer_->stop(music_.heard);
            music_.heard = music_.interrupted;
            mixer_->resume(music_.heard, fade);
            break;
        case What::FadeOut:
            mixer_->pause(music_.heard, fade);
            break;
        case What::Silence:
            mixer_->stop(music_.heard);
            mixer_->stop(music_.interrupted);
            break;
        }
    }
}

audio::Mixer::VoiceId GameAudio::start_track(std::string_view file) {
    if (music_.unplayable.contains(file)) {
        return {};
    }
    try {
        const auto name = "music/" + std::string(file);
        auto path = game_.install.find(name);
        if (!path && game_.other_version) {
            path = game_.other_version->install.find(name);
        }
        if (!path) {
            throw std::runtime_error("not found");
        }
        return mixer_->stream(*path, audio::Bus::Music);
    } catch (const std::exception& error) {
        music_.unplayable.insert(file);
        game_.install.report("music/" + std::string(file) + ": " + error.what());
        return {};
    }
}

void GameAudio::play_sound(std::int32_t number, audio::Bus bus) {
    if (const auto* found = sound(number)) {
        mixer_->play(*found, bus);
    }
}

const audio::Sound* GameAudio::sound(std::int32_t number) {
    if (reading_.valid()) {
        sounds_ = reading_.get();
    }
    return sounds_->find(number);
}
