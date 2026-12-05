// SPDX-License-Identifier: MIT

// South Park (USA): Iguana Entertainment's sound code on libultra's compressed sequence player.
//
// Addresses come from the game's code in runs in usf's core. The game runs its code at low addresses that it maps
// through the TLB: 0x00200000 to 0x003FFFFF map the first 2 MB of RDRAM.
//
// - The music code's sound file contains 22 songs, numbered 0x0A to 0x1F, and the game's speech. The song call at
//   0x00273F98 takes the song's number in a0. Unless the word at 0x800CD358 is set, it leaves a number below 0xFF in
//   the request word at 0x800E9404.
// - The audio thread runs the music code once an audio frame (0x0026E6E0, 0x0026FCF0). Through 0x002730F8 it fades out
//   the song that plays, then starts the requested song at 0x002731DC: alCSeqNew, then the bank, a send of 0 on each
//   channel, the volume and alCSPPlay on the player at 0x8031A020.
// - The game thread (0x800C2520, priority 13) calls the song call once a frame with the song of its scene. The ripper
//   stops that thread. The game then asks for no other song.
// - The audio thread (0x800E6FC0, priority 16) enters its frame at 0x0026E60C after each audio interrupt. No RSP task
//   or DMA is in flight there.
// - The compressed sequence reader at 0x00291400 handles a loop's end. A loop that repeats reaches 0x0029142C with its
//   repeat count in v1, the track in s3 and the place of the count in a2. The jump back to the loop's start follows at
//   0x00291478.
// - The game plays no sound for 90 s without a controller in the first socket. It plays the first song at about 20 s.

#include "rip/games/games.h"
#include "rip/games/tracks.h"
#include "rip/mips.h"

namespace usf::rip::games
{
namespace
{

constexpr uint32_t kAudioFrame = 0x0026E60C;
constexpr uint32_t kLoopRepeat = 0x0029142C;
constexpr uint32_t kGameThread = 0x800C2520;
constexpr uint32_t kSongRequest = 0x800E9404;

constexpr uint32_t kFirstSong = 0x0A;
constexpr uint32_t kLastSong = 0x1F;

} // namespace

GameProfile NusNdteUsa()
{
    GameProfile profile;
    profile.game = "South Park";
    profile.serial = "NUS-NDTE-USA";
    profile.sha1 = "42d7350d1f9040c5546f481c4d650b99a23aadbc";
    profile.cic = ultralib::machine::Cic::k6102;
    profile.sound_driver = kCompressedSequencePlayer;
    profile.controller = true;

    // The 400th audio frame comes on the screens before the title, while nothing plays. The ripper stops the game
    // thread there. Each mini writes its song's number into the request word. The audio thread starts the song in that
    // frame.
    profile.snapshot_address = kAudioFrame;
    profile.snapshot_hit = 400;
    profile.quiet_tries = 30;
    profile.boot_seconds = 20.0;
    profile.stop_threads = {kGameThread};
    profile.selector = {.kind = TrackSelector::Kind::kRdram, .address = kSongRequest};

    profile.loop_watches.push_back({.address = kLoopRepeat,
                                    .target_register = mips::kA2,
                                    .track_register = mips::kS3,
                                    .count_register = mips::kV1});

    for (uint32_t song = kFirstSong; song <= kLastSong; song++)
    {
        profile.tracks.push_back(NumberedTrack(song, NumberTitle("Sequence", song, TitleBase::kHex)));
    }

    return profile;
}

} // namespace usf::rip::games
