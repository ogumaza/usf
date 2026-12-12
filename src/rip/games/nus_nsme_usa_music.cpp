// SPDX-License-Identifier: MIT

// Super Mario 64 (USA): the game's music, sequences 0x01 to 0x22 of the sequence table at cartridge offset 0x7B0860.
// Sequence 0 is the sound-effect player. nus_nsme_usa.cpp has the sound effects, in a set of their own.
//
// Addresses come from the game's code in the image and from runs in usf's core.
//
// - The play-music function at 0x803219AC takes a sequence player in a0, the sequence in the low byte of a1 and a
//   priority in its high byte, and a fade-in in a2. For player 0, the level's music, it keeps a queue by priority and
//   starts the sequence at the volume that the table at 0x80333188 gives it (through 0x80320F68). The credits, sequence
//   0x1A, are the exception: 0x80320F68 returns at 0x80320F94 for them before it reads the table, and they play at the
//   85 that their script sets. For another player it starts the sequence through 0x80320544 at the volume that the
//   sequence's script sets. Bit 7 of the sequence is its variation. The sequence's script reads it.
// - The sound reset at 0x80322230 takes an audio set-up in a0, 0 to 7, from the table at 0x803332A0. The set-ups differ
//   in their reverb and their number of voices. The levels' scripts start their music through 0x80249178. That function
//   resets the sound with the area's set-up and calls the play-music function for player 0. Set-up 7 is the credits'.
// - The game's code starts the jingles on player 1, through the functions at 0x80322078 to 0x803221F4 and through the
//   play-music function at 0x80258250. It starts the piranha plants' lullaby, the endless stairs and the merry-go-round
//   on player 1 too, through 0x80321E48. That function can also set player 1's volume through 0x8031E710. Near the
//   merry-go-round the volume is 78 (the call at 0x802C5C10).
// - The game-loop tick at 0x8031FD84 takes no arguments. The sound thread then runs 0x803208EC once. That function
//   fades the channels of player 0 by the level and by where Mario is. The table of the levels' rules is at 0x80332FC4,
//   by the level at 0x8032DDF8. A level's rules read Mario's position at 0x8033B1AC, the area at 0x8033BACA and the
//   room at 0x80361250. They pick an entry of the table at 0x80333060. The entry fades sets of channels in or out. The
//   first entry after a sequence starts takes effect at once. Only Dire, Dire Docks, Jolly Roger Bay, Big Boo's Haunt,
//   Hazy Maze Cave and Wet-Dry World have rules. A track that requires them gets its level and Mario's place in its
//   mini.
// - The sound reset at 0x80322230 returns to 0x802491D8 in the game thread. The first return comes before any music.
// - The sequence player's script reader handles its jumps (commands 0xF5 and 0xF9 to 0xFB) at 0x8031DDD0 to 0x8031DE2C.
//   At 0x8031DE28 the new script address is in t7 and the sequence player in s1. Players 0 and 1 are at 0x80222618 and
//   0x80222758.
// - The game thread waits for two retrace messages in each frame through osRecvMesg at 0x80322800, on the queue at
//   0x8033B010. The sound effects' profile has the details.
//
// A track's number contains what the driver passes to the game's functions: the sequence in bits 0 to 7, the audio
// set-up in bits 8 to 10, a sound reset in bit 11, player 1 in bit 12, a volume for player 1 in bit 13 with the volume
// in bits 16 to 23, and a number that distinguishes the tracks of one sequence in bits 24 to 27.

#include <vector>

#include "ultralib/n64/super_mario_64_pieces.h"

#include "rip/driver.h"
#include "rip/games/games.h"
#include "rip/games/tracks.h"
#include "rip/mips.h"

namespace usf::rip::games
{
namespace
{

constexpr uint32_t kPlayMusic = 0x803219AC;
constexpr uint32_t kSoundReset = 0x80322230;
constexpr uint32_t kSetPlayerVolume = 0x8031E710;
constexpr uint32_t kGameLoopTick = 0x8031FD84;
constexpr uint32_t kAfterSoundReset = 0x802491D8;
constexpr uint32_t kRecvMesg = 0x80322800;
constexpr uint32_t kRetraceQueue = 0x8033B010;
constexpr uint32_t kSequenceJump = 0x8031DE28;
constexpr uint32_t kPlayer0 = 0x80222618;
constexpr uint32_t kPlayer1 = 0x80222758;

// The words that the levels' rules read. The level and the room are the upper halves of their words, and the area the
// lower half of its word. At the snapshot the other halves are 0.
constexpr uint32_t kLevelWord = 0x8032DDF8;
constexpr uint32_t kAreaWord = 0x8033BAC8;
constexpr uint32_t kRoomWord = 0x80361250;
constexpr uint32_t kMarioY = 0x8033B1B0;

// The last lines of the third frame buffer, as in the sound effects' profile. Only the RDP writes there, and it draws
// nothing after the snapshot.
constexpr uint32_t kDriverAddress = 0x803FF000;

constexpr uint16_t kSequenceMask = 0xFF;
constexpr int kSetupShift = 8;
constexpr uint16_t kSetupMask = 0x7;
constexpr uint32_t kReset = 1u << 11;
constexpr uint32_t kPlayer1Flag = 1u << 12;
constexpr uint32_t kVolumeFlag = 1u << 13;
constexpr int kVolumeShift = 16;
constexpr uint16_t kVolumeMask = 0xFF;
constexpr int kVariantShift = 24;

// The pieces and the places of the levels with rules are in ultralib, which the conversion of the music shares.
using ultralib::n64::super_mario_64::kPieces;
using ultralib::n64::super_mario_64::kVariation;
using ultralib::n64::super_mario_64::Piece;
using ultralib::n64::super_mario_64::Place;

uint32_t TrackNumber(const Piece& piece)
{
    uint32_t number = piece.sequence | (piece.setup << kSetupShift) | (piece.variant << kVariantShift);
    if (piece.setup != 0)
    {
        number |= kReset;
    }
    if (piece.player1)
    {
        number |= kPlayer1Flag;
    }
    if (piece.volume != 0)
    {
        number |= kVolumeFlag | (piece.volume << kVolumeShift);
    }

    return number;
}

std::vector<RdramPatch> PlacePatches(const Place& place)
{
    std::vector<RdramPatch> patches;
    if (place.level != 0)
    {
        patches.push_back({.address = kLevelWord, .words = {place.level << 16}});
    }
    if (place.area != 0)
    {
        patches.push_back({.address = kAreaWord, .words = {place.area}});
    }
    if (place.room != 0)
    {
        patches.push_back({.address = kRoomWord, .words = {place.room << 16}});
    }
    if (place.height != 0)
    {
        patches.push_back({.address = kMarioY, .words = {place.height}});
    }

    return patches;
}

} // namespace

GameProfile NusNsmeUsaMusic()
{
    GameProfile profile;
    profile.game = "Super Mario 64";
    profile.serial = "NUS-NSME-USA";
    profile.sha1 = "9bef1128717f958171a4afac3ed78ee2bb4e86ce";
    profile.set = "music";
    profile.cic = ultralib::machine::Cic::k6102;
    profile.sound_driver = kSuperMario64SoundEngine;

    // The driver takes over the game thread at the first return from the sound reset, as in the sound effects' profile.
    // It resets the sound with the track's set-up, unless the track uses the snapshot's set-up 0. It then starts the
    // sequence on its player, and sets player 1's volume where the game does. Each frame ends with the game-loop tick.
    // A frame is two retraces, as in the game. As in the sound effects' profile, the driver drops the message that
    // waits at the snapshot and then waits for the retrace messages.
    profile.snapshot_address = kAfterSoundReset;
    profile.snapshot_hit = 1;
    profile.quiet_tries = 30;
    profile.boot_seconds = 5.0;

    constexpr CallArgument kSequenceArgument = {.track = true, .mask = kSequenceMask};
    CallDriverOptions driver;
    driver.address = kDriverAddress;
    driver.start_calls = {
        {.function = kSoundReset,
         .arguments = {{.track = true, .right_shift = kSetupShift, .mask = kSetupMask}},
         .track_mask = kReset,
         .track_value = kReset},
        {.function = kPlayMusic,
         .arguments = {{.value = 0}, kSequenceArgument, {.value = 0}},
         .track_mask = kPlayer1Flag,
         .track_value = 0},
        {.function = kPlayMusic,
         .arguments = {{.value = 1}, kSequenceArgument, {.value = 0}},
         .track_mask = kPlayer1Flag,
         .track_value = kPlayer1Flag},
        // a1 is the number of the player's updates that the change takes. The game's call at 0x80321E30 passes 1 too.
        {.function = kSetPlayerVolume,
         .arguments = {{.value = 1}, {.value = 1}, {.track = true, .right_shift = kVolumeShift, .mask = kVolumeMask}},
         .track_mask = kVolumeFlag,
         .track_value = kVolumeFlag},
        MessageDrop(kRecvMesg, kRetraceQueue),
    };
    driver.frame_calls = {{.function = kGameLoopTick}};
    driver.wait_call = MessageWait(kRecvMesg, kRetraceQueue);
    driver.fields = 2;
    profile.driver = BuildCallDriver(driver);

    // Players 0 and 1 run the music. Player 2 runs the sound effects' script, whose jumps don't mark the music's loops.
    profile.loop_watches.push_back({.address = kSequenceJump,
                                    .target_register = mips::kT7,
                                    .track_register = mips::kS1,
                                    .match_register = mips::kS1,
                                    .match_value = kPlayer0});
    profile.loop_watches.push_back({.address = kSequenceJump,
                                    .target_register = mips::kT7,
                                    .track_register = mips::kS1,
                                    .match_register = mips::kS1,
                                    .match_value = kPlayer1});

    for (const Piece& piece : kPieces)
    {
        Track track;
        track.number = TrackNumber(piece);
        const uint32_t sequence = piece.sequence & ~kVariation;
        track.name = NumberTitle("Sequence", sequence, TitleBase::kHex);
        track.rdram_patches = PlacePatches(piece.place);
        profile.tracks.push_back(track);
    }

    return profile;
}

} // namespace usf::rip::games
