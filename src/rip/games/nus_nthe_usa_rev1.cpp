// SPDX-License-Identifier: MIT

// Toy Story 2: Buzz Lightyear to the Rescue! (USA, Rev 1): the game's music, through Software Creations' music library.
// The game shows no titles for its songs. They go by their numbers in the game's table of songs.
//
// Addresses come from the game's code in the image and from runs in usf's core. The game's code runs from 0x80006000,
// from cartridge offset 0x1000.
//
// - The function at 0x80019530 starts song n. Its jump table at 0x800A12E0 has 23 cases: each loads a song's file by
//   name and starts it through the library's call at 0x8008D934. Case 0x16 is the case of song 0. Song 0 itself starts
//   song 0x13 (0x80019590). The set therefore starts song 0 through 0x16.
// - At its start, the function sets the library's master volume through 0x800191CC: 223 times the byte at 0x801E22B2.
//   The code at 0x80019FD0 to 0x8001A014 sets that byte to the game's music setting times 64 / 10. The setting starts
//   at 8, which gives 51 and a master volume of 0x2C6D. 0x80019080 scales the volume down while the fade counter at
//   0x800A33CC is under 16. The counter stands at 16 from the 16th frame after boot until reset is pressed. The song
//   keeps the library's volume, pan scale and tempo scale of 0x80.
// - The game thread runs a frame through the function at 0x80008D04, which calls the game's sound update. The game
//   needs a 4 Kbit EEPROM, and Start pressed every 300 fields, to reach its first song. With the legacy timing, the
//   title's Start sets the music setting to 8 at about 55 s, in the 1624th frame (0x8002E540). The game thread asks for
//   song 0x13 at about 71 s, in the 2056th. Nothing plays before it. The audio thread and the video fields meet in a
//   quiet moment every 2.4 s or so. The snapshot takes over the game thread at the first quiet start of a frame from
//   the 1800th on: the 1863rd, at about 63.5 s.
// - Once a frame, the game thread waits for the scheduler's messages on the queue at 0x801CB850, through osRecvMesg at
//   0x80091FC0 (0x80008FD4).
// - Each channel of a song loops separately. At 0x8008D180 the library has reached the end of a loop, with its count in
//   v1, the channel in a0 and the loop's depth in a2. A count of 0xFF repeats for ever.
// - Only the idle thread runs while the game thread waits. Its loop at 0x800080DC jumps to itself.

#include <cstdint>

#include "rip/driver.h"
#include "rip/games/games.h"
#include "rip/games/tracks.h"
#include "rip/mips.h"

namespace usf::rip::games
{
namespace
{

constexpr uint32_t kFrame = 0x80008D04;
constexpr uint32_t kPlaySong = 0x80019530;
constexpr uint32_t kLoopEnd = 0x8008D180;
constexpr uint32_t kRecvMesg = 0x80091FC0;
constexpr uint32_t kRetraceQueue = 0x801CB850;

constexpr uint32_t kSongs = 22;

// The case of the jump table that starts song 0.
constexpr uint32_t kFirstSongCase = 0x16;

// The fields between two presses of Start, the fields that each press lasts, and the field of the last press, just
// before the snapshot.
constexpr uint64_t kPressEvery = 300;
constexpr uint64_t kPressFields = 10;
constexpr uint64_t kLastPress = 3600;

// The frame from which the snapshot looks for a quiet moment, and how many frames it tries.
constexpr int kFrameAfterSetting = 1800;
constexpr int kQuietTries = 120;

// RDRAM from 0x803995A0 to 0x803F7F60 stays clear while the game runs to its first song and past it.
constexpr uint32_t kDriverAddress = 0x803A0000;

} // namespace

GameProfile NusNtheUsaRev1()
{
    GameProfile profile;
    profile.game = "Toy Story 2: Buzz Lightyear to the Rescue!";
    profile.serial = "NUS-NTHE-USA-rev1";
    profile.sha1 = "486dbb2e6068065a7b354a21089e889de0970ec8";
    profile.cic = ultralib::machine::Cic::k6102;
    profile.sound_driver = kSoftwareCreationsLibrary;
    profile.controller = true;
    profile.eeprom = ultralib::machine::EepromType::k4Kbit;
    for (uint64_t field = kPressEvery; field <= kLastPress; field += kPressEvery)
    {
        ultralib::machine::InputEvent press;
        press.at = field;
        press.state.buttons = ultralib::machine::button::kStart;
        ultralib::machine::InputEvent release;
        release.at = field + kPressFields;
        profile.input.push_back(press);
        profile.input.push_back(release);
    }

    profile.snapshot_address = kFrame;
    profile.snapshot_hit = kFrameAfterSetting;
    profile.quiet_tries = kQuietTries;
    profile.boot_seconds = 70.0;

    // The driver takes over the game thread, starts the song and then waits on the game thread's queue.
    // The idle thread runs meanwhile, and the audio thread plays the song.
    CallDriverOptions driver;
    driver.address = kDriverAddress;
    driver.start_calls = {{.function = kPlaySong, .arguments = {{.track = true}}}};
    driver.wait_call = MessageWait(kRecvMesg, kRetraceQueue);
    profile.driver = BuildCallDriver(driver);

    profile.loop_watches.push_back(
        {.address = kLoopEnd, .target_register = mips::kA2, .track_register = mips::kA0, .count_register = mips::kV1});

    for (uint32_t number = 0; number < kSongs; number++)
    {
        Track track = NumberedTrack(number, NumberTitle("Song", number, TitleBase::kHex));
        if (number == 0)
        {
            track.number = kFirstSongCase;
        }
        profile.tracks.push_back(track);
    }

    return profile;
}

} // namespace usf::rip::games
