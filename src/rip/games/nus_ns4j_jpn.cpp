// SPDX-License-Identifier: MIT

// Super Robot Taisen 64 (Japan): the game's music, through libultra's compressed sequence player. Songs go by the
// numbers of the sequences, in decimal, as the debug menu's sound test shows them.
//
// Addresses come from the game's code in the image and from runs in usf's core. The main segment is copied from
// cartridge offset 0x1000 to 0x80076610.
//
// - The game's sound library starts at 0x80076660. The set-up at 0x8007F820 gives it the sequence file at cartridge
//   offset 0x22F800 and the table of sound effects at 0x6D6B50. The sequence file has the header "S2" and 50 sequences.
//   A table of 16 bytes a song follows the sequences' offsets: the song's bank in the bank file at file offset 0x4B8,
//   and its volume. The synthesizer runs 24 voices at 44100 Hz (44095 Hz on the console) with the custom effect of the
//   parameters at 0x800C57C0.
// - The library has one sequence player, at the address in 0x800D1344. A sound player plays the sound effects. The
//   function at 0x8007E810 takes a song in a0. It ignores the song that already plays, and -1 stops the music. The
//   audio thread then reads the sequence and the bank from the cartridge, and sets the player's volume to the song's
//   volume byte times 0x100 plus 0xFF. No code changes that volume, the library's master volume (0x7FFF) or the tempo.
// - The intro's code calls the function with song 30 about 28.1 s after boot, in the game thread (0x80178858, priority
//   1). Under the legacy timing, a second audio buffer waits at that call. The snapshot therefore takes over the game
//   thread a few frames earlier, at the first quiet arrival at the main loop's call of osRecvMesg (0x8007FA64). That is
//   arrival 2411, at 27.981 s: arrival 2410 isn't quiet. Only the idle thread has a lower priority, and the audio
//   thread runs the library's update. The driver ends in an idle loop.
// - Song 0 has the volume 0 and a sequence of 0x120 bytes. It makes no sound, and the set leaves it out.
// - A save's setting of mono (0x8010B8E0, read at 0x8009181C) centres every pan. The game boots in stereo, and the rips
//   keep it.
// - The compressed sequence reader at 0x800AF420 reaches 0x800AF57C only for a loop's jump back. The pointer to the
//   loop's count in the sequence is in a2, the track in s2 and the count in v1.

#include "rip/driver.h"
#include "rip/games/games.h"
#include "rip/games/tracks.h"
#include "rip/mips.h"

namespace usf::rip::games
{
namespace
{

constexpr uint32_t kPlaySong = 0x8007E810;
constexpr uint32_t kMainLoopWait = 0x8007FA64;
constexpr uint32_t kLoopJump = 0x800AF57C;

// The main loop reaches its wait 2422 times before the intro's call. The snapshot starts looking a few frames earlier,
// and stops at arrival 2421. A later snapshot would come after the call: song 30 would be current, the song call would
// skip track 30, and every other track would start with song 30 queued.
constexpr int kWaitBeforeSong = 2410;
constexpr int kTriesBeforeSongCall = 11;

// The last page of RAM. Runs of the game leave it zero.
constexpr uint32_t kDriverAddress = 0x803FF000;

constexpr uint32_t kSongs = 50;
constexpr uint32_t kSilentSong = 0;

} // namespace

GameProfile NusNs4jJpn()
{
    GameProfile profile;
    profile.game = "Super Robot Taisen 64";
    profile.serial = "NUS-NS4J-JPN";
    profile.sha1 = "9883aef6e20a46e110560c505999f3e21a1897de";
    profile.cic = ultralib::machine::Cic::k6102;
    profile.sound_driver = kCompressedSequencePlayer;

    profile.snapshot_address = kMainLoopWait;
    profile.snapshot_hit = kWaitBeforeSong;
    profile.quiet_tries = kTriesBeforeSongCall;
    profile.boot_seconds = 40.0;

    CallDriverOptions driver;
    driver.address = kDriverAddress;
    driver.start_calls = {{.function = kPlaySong, .arguments = {{.track = true}}}};
    profile.driver = BuildCallDriver(driver);

    // The tracks of a sequence jump back separately. The track's number in s2 distinguishes them.
    profile.loop_watches.push_back(
        {.address = kLoopJump, .target_register = mips::kA2, .track_register = mips::kS2, .count_register = mips::kV1});

    for (uint32_t number = 0; number < kSongs; number++)
    {
        if (number == kSilentSong)
        {
            continue;
        }

        profile.tracks.push_back(NumberedTrack(number, NumberTitle("Song", number, TitleBase::kDecimal)));
    }

    return profile;
}

} // namespace usf::rip::games
