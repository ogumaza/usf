// SPDX-License-Identifier: MIT

// Super Robot Spirits (Japan): the game's music, through libultra's compressed sequence player. Songs go by the numbers
// of the sequences.
//
// Addresses come from the game's code in the image and from runs in usf's core. The main segment is copied from
// cartridge offset 0x1000 to 0x80000400.
//
// - The sound set-up at 0x80004564 reads the sequence file's header from cartridge offset 0x1F7460. The file contains
//   22 sequences. The synthesizer runs 36 voices at 22050 Hz (22047 Hz on the console) with the custom effect that
//   0x800036A0 sets up from the parameters at 0x80034034.
// - The game has two sequence players, in records of 0x19C bytes from 0x80068E00. All the music plays on player 0.
//   The function at 0x800046FC takes the player in a0 and a song in a1. It reads the sequence from the cartridge,
//   waiting for the DMA, and sets the player's volume from the song's entry in the table at 0x800341C4 (18 bytes a
//   song). The function at 0x8000486C takes the player in a0 and starts the sequence. The game calls both from the
//   main thread (0x80042750, priority 9).
// - The title screen's code calls the function with song 0x0C at 0x800DD128, about 41.4 s after boot. The snapshot
//   takes over the main thread at that call. Under the legacy timing, the boot hangs a few frames later: the title's
//   code takes a message from the queue of the RSP's task ends (0x800469C4) that the scheduler waits for. The driver
//   never draws, and the rips play.
// - Only the idle thread has a lower priority than the main thread. The driver therefore ends in an idle loop.
// - After 31 frames of a song, the audio thread (0x80003C90) sets the pan of each channel of player 0 from the song's
//   entry when the byte at 0x800341C0 is set. Every entry gives the centre. The options screen copies its first
//   setting (0x800F8314) to the byte, and its reset clears it. The rips keep the value that the game boots with, 0.
// - The compressed sequence reader at 0x800174A4 stores a loop's jump at 0x8001768C. The new read pointer is in t9, the
//   track in t3 and the loop's count in a0.

#include "rip/driver.h"
#include "rip/games/games.h"
#include "rip/games/tracks.h"
#include "rip/mips.h"

namespace usf::rip::games
{
namespace
{

constexpr uint32_t kLoadSong = 0x800046FC;
constexpr uint32_t kStartSong = 0x8000486C;
constexpr uint32_t kLoopJump = 0x8001768C;

// The last page of RAM. Runs of the game to the title screen leave it zero.
constexpr uint32_t kDriverAddress = 0x803FF000;

constexpr uint32_t kSequences = 22;

} // namespace

GameProfile NusNssjJpn()
{
    GameProfile profile;
    profile.game = "Super Robot Spirits";
    profile.serial = "NUS-NSSJ-JPN";
    profile.sha1 = "3bf62a1a48716708a5831ce47fb8c1a41dc365e6";
    profile.cic = ultralib::machine::Cic::k6102;
    profile.sound_driver = kCompressedSequencePlayer;

    profile.snapshot_address = kLoadSong;
    profile.snapshot_hit = 1;
    profile.boot_seconds = 50.0;

    CallDriverOptions driver;
    driver.address = kDriverAddress;
    driver.start_calls = {
        {.function = kLoadSong, .arguments = {{.value = 0}, {.track = true}}},
        {.function = kStartSong, .arguments = {{.value = 0}}},
    };
    profile.driver = BuildCallDriver(driver);

    // The tracks of a sequence jump back separately. The track's number in t3 distinguishes them.
    profile.loop_watches.push_back(
        {.address = kLoopJump, .target_register = mips::kT9, .track_register = mips::kT3, .count_register = mips::kA0});

    for (uint32_t number = 0; number < kSequences; number++)
    {
        profile.tracks.push_back(NumberedTrack(number, NumberTitle("Sequence", number, TitleBase::kHex)));
    }

    return profile;
}

} // namespace usf::rip::games
