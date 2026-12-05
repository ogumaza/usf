// SPDX-License-Identifier: MIT

#include "rip/games/konami.h"

#include <algorithm>

#include "rip/driver.h"
#include "rip/games/tracks.h"
#include "rip/mips.h"

namespace usf::rip::games
{
namespace
{

constexpr const char* kKonamiSequencer = "Konami sequencer";

// The game asks for the title's music within 10 s of boot.
constexpr double kBootSeconds = 15.0;

// The arrivals after the snapshot's first in which a quiet one may come.
constexpr int kQuietTries = 16;

// The main thread's frame lasts two retraces.
constexpr int kFieldsPerFrame = 2;

} // namespace

GameProfile KonamiProfile(const KonamiGame& game, KonamiSet set)
{
    GameProfile profile;
    profile.game = game.game;
    profile.serial = game.serial;
    profile.sha1 = game.sha1;
    profile.cic = ultralib::machine::Cic::k6102;
    profile.sound_driver = kKonamiSequencer;
    profile.controller = true;

    profile.snapshot_address = game.frame_wait;
    profile.snapshot_hit = game.snapshot_wait;
    profile.quiet_tries = kQuietTries;
    profile.boot_seconds = kBootSeconds;

    const bool music = set == KonamiSet::kMusic;
    CallDriverOptions driver;
    driver.address = game.driver_address;
    driver.start_calls = {{.function = music ? game.play_music : game.play_sound, .arguments = {{.track = true}}}};
    driver.frame_calls = {{.function = game.sound_update}};
    driver.wait_call = MessageWait(game.recv_mesg, game.frame_queue);
    driver.fields = kFieldsPerFrame;
    profile.driver = BuildCallDriver(driver);

    profile.loop_watches = {
        {.address = game.loop_end,
         .target_register = mips::kT4,
         .track_register = mips::kA0,
         .match_register = mips::kV0},
        {.address = game.inner_loop_end,
         .target_register = mips::kT4,
         .track_register = mips::kA0,
         .match_register = mips::kV0},
        {.address = game.segno_jump, .target_register = mips::kT7, .track_register = mips::kT6},
    };

    if (music)
    {
        profile.set = "music";
        for (uint32_t number = game.music.first; number <= game.music.last; number++)
        {
            if (std::ranges::find(game.repeated_music, number) != game.repeated_music.end())
            {
                continue;
            }

            profile.tracks.push_back(NumberedTrack(number, NumberTitle("Music", number, TitleBase::kHex)));
        }

        return profile;
    }

    profile.set = "sound effects";
    profile.sound_effects = true;
    for (const SoundRange& range : game.effects)
    {
        for (uint32_t number = range.first; number <= range.last; number++)
        {
            profile.tracks.push_back(NumberedTrack(number, NumberTitle("Effect", number, TitleBase::kHex)));
        }
    }

    return profile;
}

} // namespace usf::rip::games
