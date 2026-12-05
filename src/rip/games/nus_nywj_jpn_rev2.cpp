// SPDX-License-Identifier: MIT

// Bokujou Monogatari 2 (Japan, Rev 2): the game's music and sound effects, through the N64 Music Tools. Songs go by
// their numbers in the game's table of songs, and effects by the numbers of the game's sound call.
//
// Addresses come from the game's code in the image and from runs in usf's core. The main segment is copied from
// cartridge offset 0x1000 to 0x80025C00.
//
// - The game's sound code keeps four song slots of 0x2C bytes at 0x8020BCF8. The function at 0x800AC934 takes a song's
//   number in a0. For a number under 0x40, it puts the song's place on the cartridge into slot 0, from the table of 8
//   bytes a song at 0x801164FC, and sets the slot's volume to 0. Numbers 0x29 to 0x3F have no file. The function at
//   0x800ACA1C then fades the slot to the volume in a1, by 0x20 a frame. The game thread calls the function at
//   0x8003CE88 once a frame. It loads the file, starts the song and gives the library the slot's volume.
// - The place picks a song from the table of 8 bytes a place at 0x801146C0, through the function at 0x8006E884: four
//   songs for the day, one for each season, and four for the evening. Rain and storms have songs of their own. Every
//   song therefore has a number of its own. The title and the place songs fade in to 0x80 through the function at
//   0x800ACA1C. The boot's scene script starts song 0 at 0x80 at once: it calls the function at 0x8003D394 with the
//   slot, the volume 0x80 and a step of 0x80. A place indoors gets 0x40 in the evening and in the rain (0x8006EA80,
//   bit 4). The set keeps 0x80. No code sets a song's tempo or pan, and the library's master volume stays at 0x7FFF
//   (0x8003CE58).
// - The game thread (0x80124AA0, priority 10) runs a frame through the loop at 0x80026000. It waits for a flag that the
//   graphics thread sets at each retrace, and doesn't block. The snapshot takes over the game thread at a call of the
//   function at 0x8003CE88, a few frames before the boot starts its first song, song 0, through a scene's script
//   (0x8004C694, 9.8 s).
// - The driver makes a message queue and adds it to the clients of the scheduler at 0x800FB628, for the retrace
//   messages (type 1), as the game's wait at 0x800FC150 does. The driver then waits on the queue between frames.
// - Only the idle thread (0x801248F0, priority 0) has a lower priority. Its loop at 0x80025D38 loads the word at
//   0x8020DD48 until it isn't zero. Only the boot code stores to that word, zero (0x80025CD4). The legacy players skip
//   only a loop that branches to itself. The profile therefore makes the loop's branch at 0x80025D50 branch to itself.
// - The function at 0x800ACA80 plays the game's sound n. For n under 0x80, the byte at 0x80116AFC + n is 0xFF for an
//   effect of the library's effect bank: the function starts effect n + 1 through 0x8003D570 at volume 0x80. Any
//   other byte is a song slot: the function puts the song at the place in the table of 8 bytes at 0x801166FC into that
//   slot, at volume 0x80. Sounds 0x00 to 0x62 have an effect or a song. 19 of them are songs of the library. The rest
//   are effects of the bank: each plays a wave through a short list of the library's commands. The set of sound effects
//   starts each sound through that function.
// - Each channel of a song loops separately. The library's command "next" at 0x800F4094 reads a loop's count. At
//   0x800F40CC the count is in v0, the channel in a0, and the place of the count in the channel in v1. A count of 0xFF
//   repeats for ever.

#include <utility>
#include <vector>

#include "rip/driver.h"
#include "rip/games/games.h"
#include "rip/games/tracks.h"
#include "rip/mips.h"

namespace usf::rip::games
{
namespace
{

constexpr uint32_t kPlaySong = 0x800AC934;
constexpr uint32_t kFadeSong = 0x800ACA1C;
constexpr uint32_t kSetVolume = 0x8003D394;
constexpr uint32_t kPlaySound = 0x800ACA80;
constexpr uint32_t kSoundFrame = 0x8003CE88;
constexpr uint32_t kLoopNext = 0x800F40CC;
constexpr uint32_t kIdleBranch = 0x80025D50;

constexpr uint32_t kRecvMesg = 0x800FF900;
constexpr int kFieldsPerFrame = 2;

// The volume of a song outdoors, and of the title.
constexpr uint32_t kSongVolume = 0x80;

// The boot's song, and the step that takes its volume to 0x80 at once.
constexpr uint32_t kBootSong = 0;
constexpr uint32_t kAtOnce = 0x80;

// The game thread reaches the sound frame 221 times before the boot's first song. The snapshot starts looking a few
// frames earlier.
constexpr int kFrameBeforeSong = 200;
constexpr int kTriesBeforeSong = 15;

// The last page of RAM. Runs of the game leave it zero. The driver's queue follows the driver.
constexpr uint32_t kDriverAddress = 0x803FF000;
constexpr uint32_t kQueue = 0x803FFF00;

// The queue, added to the clients of the scheduler for its retrace messages (type 1).
constexpr RetraceClient kRetraceClient = {
    .address = kQueue, .create_queue = 0x800FF800, .add_client = 0x800FB628, .message_type = 1};

constexpr uint32_t kSongs = 0x29;
constexpr uint32_t kSounds = 0x63;

// The set's snapshot, driver and loop watch. The driver makes `calls` with the track's number, adds its queue to the
// scheduler's clients, and then runs the sound frame once a frame.
GameProfile SetProfile(const char* set, std::vector<GameCall> calls)
{
    GameProfile profile;
    profile.game = "Bokujou Monogatari 2";
    profile.serial = "NUS-NYWJ-JPN-rev2";
    profile.sha1 = "74c5fd9647b702e889a5f2094d4bc4001bd6f68b";
    profile.set = set;
    profile.cic = ultralib::machine::Cic::k6102;
    profile.sound_driver = kSoftwareCreationsLibrary;

    profile.snapshot_address = kSoundFrame;
    profile.snapshot_hit = kFrameBeforeSong;
    profile.quiet_tries = kTriesBeforeSong;
    profile.boot_seconds = 10.0;

    // The idle loop's branch, made to branch to itself. The delay slot is a nop already.
    profile.rdram_patches = {BeqToItself(kIdleBranch, mips::kV0, mips::kZero)};

    CallDriverOptions driver;
    driver.address = kDriverAddress;
    driver.start_calls = std::move(calls);
    WaitOnRetraceClient(driver, kRetraceClient, kRecvMesg);
    driver.frame_calls = {{.function = kSoundFrame}};
    // The game runs a frame every two retraces.
    driver.fields = kFieldsPerFrame;
    profile.driver = BuildCallDriver(driver);

    profile.loop_watches.push_back(
        {.address = kLoopNext, .target_register = mips::kV1, .track_register = mips::kA0, .count_register = mips::kV0});
    return profile;
}

} // namespace

GameProfile NusNywjJpnRev2()
{
    GameProfile profile =
        SetProfile("music", {
                                {.function = kPlaySong, .arguments = {{.track = true}}},
                                {.function = kFadeSong, .arguments = {{.track = true}, {.value = kSongVolume}}},
                                {.function = kSetVolume,
                                 .arguments = {{.value = 0}, {.value = kSongVolume}, {.value = kAtOnce}},
                                 .track_mask = 0xFFFFFFFF,
                                 .track_value = kBootSong},
                            });
    for (uint32_t number = 0; number < kSongs; number++)
    {
        profile.tracks.push_back(NumberedTrack(number, NumberTitle("Song", number, TitleBase::kHex)));
    }

    return profile;
}

GameProfile NusNywjJpnRev2Effects()
{
    GameProfile profile = SetProfile("sound effects", {{.function = kPlaySound, .arguments = {{.track = true}}}});
    profile.sound_effects = true;
    for (uint32_t number = 0; number < kSounds; number++)
    {
        profile.tracks.push_back(NumberedTrack(number, NumberTitle("Effect", number, TitleBase::kHex)));
    }

    return profile;
}

} // namespace usf::rip::games
