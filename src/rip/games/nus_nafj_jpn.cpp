// SPDX-License-Identifier: MIT

// Doubutsu no Mori (Japan): the game's music. The game has no sound test.
//
// Addresses come from the game's code in the image and from runs in usf's core. The game requires the answers of the
// CIC-NUS-6102. It has a clock on the cartridge. The core emulates none, and the snapshot comes before the game first
// reads it.
//
// - The game numbers each piece of music. The table at 0x80113964 gives the sequence of each number, 0 to 255. The
//   sequence table at 0x80115090 contains 206 sequences. Sequences 64, 69, 170, 171 and 172 point to sequences 63, 61
//   and 169. Sequence 204 contains no notes. Numbers 0, 88 to 127, 183 to 191 and 250 to 255 play it. Piece 0 stops
//   the music.
// - The function at 0x800F8D08 takes a piece's number in a0 and keeps it at 0x8011392C with a request to start it. The
//   function at 0x800F8CE0 takes the weather in a0 and keeps it at 0x80113918: 0 is fine, 1 rain, 2 snow, 3 cherry
//   blossom and 4 falling leaves. The game's code gives 3 for falling leaves.
// - The game thread (0x80145630, priority 8) calls the frame function at 0x800D199C once a frame. That function calls
//   the sound front end's frame function at 0x800F89C0. The first call starts sequence 0xC7, the effects, on sequence
//   player 0. A later call starts the piece that was requested. It stops sequence players 1 and 3 and starts the piece
//   on one of them. They take turns, by the byte at 0x80113848. Gameplay has a frame of two video fields.
// - Before it starts piece 1 to 24, the function at 0x800F6644 sets a mask of the channels that the piece mutes. The
//   weather picks the table of masks: 0x801137B0 for fine, 0x801137E0 for snow and 0x80113810 for cherry blossom. Each
//   table contains a 16-bit mask for each of the 24 pieces. The code at 0x800F6694 adds twice the piece's number to
//   the address 2 bytes before the table. In the rain the game plays piece 0x45 instead. The function sends the mask
//   with commands 0x90PP0000 and 0x08PPFF00.
//   ntdlib's hour_music.h lists the pieces and the weathers.
// - Pieces 128 to 182 are K.K. Slider's airchecks. The game starts each at volume 0 on sequence players 1 and 3,
//   through the function at 0x800F67AC. Every frame, the stereo that plays it calls the function at 0x800FAA14 with
//   the angle and the distance to the player in a0 and a1, and the kind of stereo in a3. Kinds 0x357, 0x358, 0x363,
//   0x364, 0x369, 0x36B, 0x79 and 0x388 set no low-pass filter and a scale of 1.0. The function then sets the volume
//   of players 1 and 3 from the distance, at its highest for distance 0. The airchecks play from kind 0x357 at angle
//   0 and distance 0.
// - Piece 0x2B plays in two forms. The game's code at 0x8005D890 checks the scene at 0x80126EB4 when the piece starts.
//   In scene 0x1B, the player select of a saved game, the game then calls the function at 0x800FB128 with 1 in a0 on
//   every frame. The function sends commands 0x08PP0000, 0x08PP0100 and 0x08PP0200 with value 1. They mute channels 0
//   to 2 of the piece's sequence player. In every other scene the game calls the function once with 0, and the
//   channels play. The first track plays all the channels. Its second version, with kMuted in the track's number,
//   calls the function with 1 on every frame.
// - The snapshot takes over the game thread at the frame function's first call, at about 0.5 s. That moment is quiet.
//   The game's first piece, 0x53 for the logo, starts at the next call. Piece 0x46, the title music, follows about
//   2.4 s later.
// - The game's interrupt manager sends a message to each of its clients at every retrace. Each of its four client
//   queues has a thread of its own that waits on it, and none is the game thread. The driver therefore makes a queue
//   and adds it to the manager's clients, through osCreateMesgQueue at 0x80034D60 and the manager's function at
//   0x800D4710. That function reads the manager from the global at 0x80145610, and takes the client's record in a0
//   and the queue in a1. The driver waits on the queue through osRecvMesg at 0x8002DFA0. Only the idle thread
//   (0x8003ED80, priority 0) has a lower priority than the game thread. The idle loop at 0x80026084 is a branch to
//   itself.
// - The function at 0x800F2998 runs the jumps of all scripts. At 0x800F2B18 a jump that is taken has its command in
//   a2, its new script address in t9, the sequence player in a0 and the script's state in a1. Command 0xFB jumps
//   always. Commands 0xFA, 0xF9 and 0xF5 jump by a value. The airchecks' sequences take 0xFA forward on every tick
//   while they wait for their channel. The effects' sequence on player 0 loops in each of its channels without a
//   sound. The watch therefore counts only 0xFB on sequence player 3, at 0x8014CFB0, where the first piece plays.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

#include "ntdlib/hour_music.h"
#include "rip/driver.h"
#include "rip/games/games.h"
#include "rip/games/tracks.h"
#include "rip/mips.h"

namespace usf::rip::games
{
namespace
{

constexpr uint32_t kFrame = 0x800D199C;
constexpr uint32_t kSoundFrame = 0x800F89C0;
constexpr uint32_t kSetWeather = 0x800F8CE0;
constexpr uint32_t kStartPiece = 0x800F8D08;
constexpr uint32_t kStereoPosition = 0x800FAA14;
constexpr uint32_t kMuteChannels0To2 = 0x800FB128;
constexpr uint32_t kSequenceJump = 0x800F2B18;
constexpr uint32_t kJumpCommand = 0xFB;
constexpr uint32_t kPlayer3 = 0x8014CFB0;

// The last lines of RDRAM. A run of 90 s of the game's title and its demo left them zero. The game draws nothing
// after the snapshot.
constexpr uint32_t kDriverAddress = 0x803FF000;

// The driver's retrace client, 3 KB after the driver's start. `manager` 0 selects the form of 0x800D4710.
constexpr RetraceClient kRetraceClient = {
    .address = kDriverAddress + 0xC00, .create_queue = 0x80034D60, .add_client = 0x800D4710};
constexpr uint32_t kRecvMesg = 0x8002DFA0;

// A track's number: the piece in bits 0 to 7, the weather in bits 8 to 15, kStereo for an aircheck and kMuted for the
// form of piece 0x2B with channels 0 to 2 muted.
constexpr uint32_t kPieceMask = 0xFF;
constexpr int kWeatherShift = 8;
constexpr uint16_t kWeatherMask = 0xFF;
constexpr uint32_t kStereo = 0x10000;
constexpr uint32_t kMuted = 0x20000;
constexpr uint32_t kMutedPiece = 0x2B;

// The stereo without a filter (see the header).
constexpr uint32_t kStereoKind = 0x357;

// The pieces with tracks. Pieces 89 to 127, 183 to 191 and 250 to 255 play sequence 204, as piece 88 does, and piece
// 88's sequence contains no notes. The table gives the other pieces that play a lower piece's sequence: 50 (piece
// 49), 63 (piece 47), 80, 81 and 82 (piece 79), and 249 (piece 58).
constexpr uint32_t kFirstPiece = 1;
constexpr uint32_t kLastPiece = 249;
constexpr uint32_t kNoMusicFirst[] = {88, 183, 250};
constexpr uint32_t kNoMusicLast[] = {127, 191, 255};
constexpr uint32_t kSameAsLower[] = {50, 63, 80, 81, 82, 249};
constexpr uint32_t kFirstAircheck = 128;
constexpr uint32_t kLastAircheck = 182;

bool HasTrack(uint32_t piece)
{
    for (std::size_t i = 0; i < std::size(kNoMusicFirst); i++)
    {
        if (piece >= kNoMusicFirst[i] && piece <= kNoMusicLast[i])
        {
            return false;
        }
    }

    return std::ranges::find(kSameAsLower, piece) == std::end(kSameAsLower);
}

} // namespace

GameProfile NusNafjJpn()
{
    GameProfile profile;
    profile.game = "Doubutsu no Mori";
    profile.serial = "NUS-NAFJ-JPN";
    profile.sha1 = "e106dff7146f72415337c96deb14f630e1580efb";
    profile.cic = ultralib::machine::Cic::k6102;
    profile.sound_driver = "Nintendo EAD sound engine";

    profile.snapshot_address = kFrame;
    profile.snapshot_hit = 1;
    profile.quiet_tries = 1;
    profile.boot_seconds = 5.0;

    CallDriverOptions driver;
    driver.address = kDriverAddress;
    driver.start_calls = {
        {.function = kSetWeather, .arguments = {{.track = true, .right_shift = kWeatherShift, .mask = kWeatherMask}}},
        {.function = kStartPiece, .arguments = {{.track = true, .mask = kPieceMask}}}};
    // Between frames the driver waits for two retrace messages on a queue of its own. The idle thread runs meanwhile.
    WaitOnRetraceClient(driver, kRetraceClient, kRecvMesg);
    // The mute call comes last. Its test of the track then ends before the wait, and the frames of the other tracks
    // keep their timing. The sound front end's frame function first runs after a mute call in the next frame.
    driver.frame_calls = {{.function = kStereoPosition,
                           .arguments = {{.value = 0}, {.value = 0}, {.value = 0}, {.value = kStereoKind}},
                           .track_mask = kStereo,
                           .track_value = kStereo},
                          {.function = kSoundFrame},
                          {.function = kMuteChannels0To2,
                           .arguments = {{.value = 1}},
                           .track_mask = kMuted,
                           .track_value = kMuted}};
    driver.fields = 2;
    profile.driver = BuildCallDriver(driver);

    profile.loop_watches.push_back({.address = kSequenceJump,
                                    .target_register = mips::kT9,
                                    .track_register = mips::kA1,
                                    .match_register = mips::kA2,
                                    .match_value = kJumpCommand,
                                    .second_match_register = mips::kA0,
                                    .second_match_value = kPlayer3});

    for (uint32_t piece = kFirstPiece; piece <= kLastPiece; piece++)
    {
        if (!HasTrack(piece))
        {
            continue;
        }

        const std::string name = NumberTitle("Music", piece, TitleBase::kHex);
        if (ntdlib::IsHourPiece(piece))
        {
            for (const ntdlib::HourWeather& weather : ntdlib::kHourWeathers)
            {
                profile.tracks.push_back({.number = piece | (uint32_t{weather.number} << kWeatherShift), .name = name});
            }
            continue;
        }

        const bool aircheck = piece >= kFirstAircheck && piece <= kLastAircheck;
        profile.tracks.push_back({.number = aircheck ? piece | kStereo : piece, .name = name});
        if (piece == kMutedPiece)
        {
            profile.tracks.push_back({.number = piece | kMuted, .name = name});
        }
    }
    AddVersionTitles(profile.tracks);

    return profile;
}

} // namespace usf::rip::games
