// SPDX-License-Identifier: MIT

// Fushigi no Dungeon: Fuurai no Shiren 2 (Japan): the game's music and sound effects, through the N64 Music Tools.
// Songs and effects go by their numbers in the game's tables.
//
// Addresses come from the game's code in the image and from runs in usf's core. The boot code copies cartridge offset
// 0x1000 to 0x80025C00. The game then copies cartridge offset 0x14400 to 0x800413C0.
//
// - The function at 0x80051D14 plays song n. Songs under 0x54 go through the function at 0x80052944. It stops the song
//   that plays, reads the song's file into a buffer through the table of 8 bytes a song at 0x8014B5A4, and starts it
//   through the library. It then sets the song's volume from the table of a byte a song at 0x8014B894, through the
//   library's function at 0x8012A534. Songs 0x54 to 0x59 play in a second slot through the function at 0x80051D94, at
//   that volume and a pan of 0x80, over the first song. The slot plays only while the byte at 0x8016166C is 1. The
//   sound's set-up sets it (0x80051CAC). The title turns the slot off through the function at 0x80045A84, and the
//   function at 0x80045A60 turns it on again. The snapshot comes before the title, with the slot on.
// - Most songs start at their start (0x80129EE0). Songs 0x09, 0x31 and 0x39 start at marker 0 (0x80129F10). Songs
//   0x24, 0x26, 0x56 and 0x57 start at marker 0 or 1, by a random number below 2 (0x80052AD8, 0x80042498). Each of
//   them has a track for each marker: a patch makes the call at 0x80052AE8 return the marker.
// - Song 0x44 is song 0x43 again: the same file and the same volume. The set leaves it out.
// - The game's code fades a song only when the game asks for a fade (0x800535D0, a step a frame at 0x800536F0). No code
//   sets a song's tempo.
// - The function at 0x80052260 plays effect n at the default volume of 0xC0 and pan of 0x80 (0x8014BF98). It goes
//   through the function at 0x80051E9C and the table of 4 bytes an effect at 0x8014B8F0, with 0x1AA effects.
// - The library has two pointer banks, read from cartridge offsets 0x8CA860 and 0xAEAE00 at 0.52 s. Every song uses
//   the current bank. Only the effects from 0x182 on choose the second bank (0x8012A99C).
// - The game's code runs in the boot thread (0x80039368). It reads the title's data from the cartridge through
//   NuSystem (0x8006AAF0), and then plays song 0 through the function at 0x80051D14, at 4.1 s. The snapshot takes
//   over the boot thread as a chunk of one of those reads ends (0x8006ABA0), once the library's audio thread
//   (0x801CA780) has no second buffer waiting. NuSystem reads in chunks of at most 4 KB.
// - The driver makes a message queue and adds it to NuSystem's clients at 0x8006C350, for the retrace messages (type
//   1), as the game's wait at 0x8006C494 does. The driver then waits on the queue between frames. The idle thread
//   (0x8003D518) loops at 0x80025DC4. The loop branches to itself.
// - Each channel of a song loops separately. At 0x80129764 the library has reached the end of a loop, with its count in
//   v1, the channel in a0 and the loop's depth in a2. A count of 0xFF repeats for ever.
// - The game makes no sound without a controller.
// - The game plays in mono until it has found the cartridge's SRAM. The check at 0x80043768 writes and reads back 16
//   bytes at 0x08007FF0. usf's core has no SRAM. The check then fails, sets the word at 0x80138B00 and leaves the
//   settings unread. With the SRAM, the game calls the function at 0x800527A8 with 1, the stereo of its default
//   settings. That function sets the byte at 0x801397D8 and the library's flag at 0x80148D60 (0x8012EA50). The driver
//   makes the same call before the track's call.

#include <cstdint>

#include "rip/driver.h"
#include "rip/games/games.h"
#include "rip/games/tracks.h"
#include "rip/mips.h"

namespace usf::rip::games
{
namespace
{

constexpr uint32_t kPlayMusic = 0x80051D14;
constexpr uint32_t kPlayEffect = 0x80052260;
constexpr uint32_t kReadDone = 0x8006ABA0;
constexpr uint32_t kLoopEnd = 0x80129764;
constexpr uint32_t kRecvMesg = 0x8002FEA0;

// The game's choice of stereo (1) or mono (0).
constexpr uint32_t kSetStereo = 0x800527A8;
constexpr uint32_t kStereo = 1;

// The call of the random number that picks the marker of songs 0x24, 0x26, 0x56 and 0x57.
constexpr uint32_t kMarkerCall = 0x80052AE8;

// The boot thread's reads from the cartridge go in chunks of at most 4 KB, and 781 chunks end before it plays song 0.
// The 661st, at 0.62 s, comes just before the call that stops the music, once the sound is set up. The snapshot starts
// looking at the 680th, at 0.63 s, during the loads of the title's data. Runs find it quiet at the 690th, at 0.66 s.
constexpr int kReadBeforeSong = 680;
constexpr int kReadsBeforeSong = 96;

// The last page of RAM, zero in runs of the game at 8 s and at 90 s. The queue takes the last 256 bytes of it.
constexpr uint32_t kDriverAddress = 0x803FF000;
constexpr uint32_t kQueue = 0x803FFF00;

// The queue, added to NuSystem's clients for its retrace messages (type 1).
constexpr RetraceClient kRetraceClient = {
    .address = kQueue, .create_queue = 0x80027EA0, .add_client = 0x8006C350, .message_type = 1};

constexpr uint32_t kSongs = 0x5A;
constexpr uint32_t kRepeatedSong = 0x44;
constexpr uint32_t kMarkerSongs[] = {0x24, 0x26, 0x56, 0x57};
constexpr uint32_t kMarkers = 2;

// The entries of the table of effects at 0x8014B8F0. The table ends at the default volume, at 0x8014BF98.
constexpr uint32_t kEffects = 0x1AA;

bool HasMarkers(uint32_t number)
{
    for (const uint32_t song : kMarkerSongs)
    {
        if (song == number)
        {
            return true;
        }
    }

    return false;
}

// The set's snapshot, driver and loop watch. The driver chooses stereo, makes `call` with the track's number, adds
// its queue to NuSystem's clients, and then waits for the retraces.
GameProfile SetProfile(const char* set, uint32_t call)
{
    GameProfile profile;
    profile.game = "Fushigi no Dungeon: Fuurai no Shiren 2";
    profile.serial = "NUS-NSIJ-JPN";
    profile.sha1 = "f97b070a1fa6ab3d190b36d6b68a2ef182d35233";
    profile.set = set;
    profile.cic = ultralib::machine::Cic::k6102;
    profile.sound_driver = kSoftwareCreationsLibrary;
    profile.controller = true;

    profile.snapshot_address = kReadDone;
    profile.snapshot_hit = kReadBeforeSong;
    profile.quiet_tries = kReadsBeforeSong;
    profile.boot_seconds = 8.0;

    CallDriverOptions driver;
    driver.address = kDriverAddress;
    driver.start_calls = {{.function = kSetStereo, .arguments = {{.value = kStereo}}},
                          {.function = call, .arguments = {{.track = true}}}};
    WaitOnRetraceClient(driver, kRetraceClient, kRecvMesg);
    profile.driver = BuildCallDriver(driver);

    profile.loop_watches.push_back(
        {.address = kLoopEnd, .target_register = mips::kA2, .track_register = mips::kA0, .count_register = mips::kV1});
    return profile;
}

} // namespace

GameProfile NusNsijJpn()
{
    GameProfile profile = SetProfile("music", kPlayMusic);
    for (uint32_t number = 0; number < kSongs; number++)
    {
        if (number == kRepeatedSong)
        {
            continue;
        }

        const Track track = NumberedTrack(number, NumberTitle("Song", number, TitleBase::kHex));
        if (!HasMarkers(number))
        {
            profile.tracks.push_back(track);
            continue;
        }

        for (uint32_t marker = 0; marker < kMarkers; marker++)
        {
            Track version = track;
            version.rdram_patches = {{.address = kMarkerCall, .words = {mips::Addiu(mips::kV0, mips::kZero, marker)}}};
            profile.tracks.push_back(version);
        }
    }

    AddVersionTitles(profile.tracks);
    return profile;
}

GameProfile NusNsijJpnEffects()
{
    GameProfile profile = SetProfile("sound effects", kPlayEffect);
    profile.sound_effects = true;
    for (uint32_t number = 0; number < kEffects; number++)
    {
        profile.tracks.push_back(NumberedTrack(number, NumberTitle("Effect", number, TitleBase::kHex)));
    }

    return profile;
}

} // namespace usf::rip::games
