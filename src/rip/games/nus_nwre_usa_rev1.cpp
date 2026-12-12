// SPDX-License-Identifier: MIT

// Wave Race 64 (USA, Rev 1): the game's music, played through the sound engine that Super Mario 64 also uses. This is
// the revision that Mario Kart 64 uses, with a queue of commands from the game thread to the audio thread.
//
// Addresses come from the game's code in the image and from runs in usf's core, with a controller and a 4 Kbit EEPROM
// connected. The main segment is copied from cartridge offset 0x1000 to 0x80046800.
//
// - The sequence table at cartridge offset 0x7AE8B0 contains 33 sequences. The audio set-up at 0x800BA37C reads its
//   header and keeps the count at 0x80045514.
// - 0x800C5354 posts a command to the audio thread. 0x800C53B0 and 0x800C538C post one with a word or a float. The send
//   function at 0x800C5404 takes no arguments and sends the posted commands to the audio thread.
// - Each music function takes a sequence's number in a0 and a fade-in in a1. It posts command 0x82 with its sequence
//   player and the number. The command starts the sequence on that player. The function then sets the player's volume
//   (command 0x41). 0x800C1500 starts player 1 and 0x800C1588 player 2, both at 0.55. 0x800C15C8 starts player 3 at
//   0.7. 0x800C1540 is 0x800C1588 with a store of its third argument at 0x8003FF4F, sequence player 2's variation.
//   The race start passes 0. After 0x1A, the call at 0x800BF67C starts the course music again with 1 and a fade-in of
//   120 frames. The course music, 0x07 to 0x0E, plays one arrangement with 0 and another with 1 or the boot's -1.
// - The session set at 0x800C1714 takes a session in a0. It sends it to the audio thread and waits for the reset. The
//   audio thread resets the sound with that session's rate, reverbs and memory pools. The reset passes the rate to
//   osAiSetFrequency at 0x800CA5A0 (the call at 0x800B8720).
// - ultralib's `n64/wave_race_64_pieces.h` gives the session, the function, the fade-in and the variation that the game
//   starts each sequence with.
// - The function at 0x800C13AC starts sequence 0 on sequence player 0, for the sound effects. Sequence 1 (96 bytes)
//   makes no sound on sequence player 1. The other 31 sequences are the tracks.
// - The game first calls 0x800C13AC after the audio reset to session 0 and before any sound. Right after it, the game
//   calls the music function with sequence 3.
// - The sequence player's script reader handles its jumps (commands 0xF5 and 0xF9 to 0xFB) at 0x800BEBE0 to 0x800BEC34.
//   At 0x800BEC30 the new script address is in t3 and the sequence player in s1.
// - The reader handles the end of a counted loop (command 0xF7) at 0x800BEB98 and the relative jumps (commands 0xF2 to
//   0xF4) at 0x800BEC38. The watch below doesn't see them.

#include <algorithm>
#include <cstdint>
#include <iterator>

#include "ultralib/n64/wave_race_64_pieces.h"

#include "rip/driver.h"
#include "rip/games/games.h"
#include "rip/games/tracks.h"
#include "rip/mips.h"

namespace usf::rip::games
{
namespace
{

namespace wave_race_64 = ultralib::n64::wave_race_64;

constexpr uint32_t kStartEffects = 0x800C13AC;
constexpr uint32_t kSetSession = 0x800C1714;
constexpr uint32_t kSetAiFrequency = 0x800CA5A0;
constexpr uint32_t kSendCommands = 0x800C5404;
constexpr uint32_t kSequenceJump = 0x800BEC30;

// The top of RDRAM. Runs of the game leave zeros from 0x803AC400 to 0x80400000.
constexpr uint32_t kDriverAddress = 0x803FF000;

// A track's number: the sequence in bits 0 to 7, the session in bits 8 to 15, the fade-in in bits 16 to 23 and the
// function that starts it in bits 24 and 25, as its index in kStarts. Bits 26 to 29 give the variation that the course
// music's function stores. Bit 31 asks for the session set, and bit 30 for the courses' rate. The game is already in
// the menus' session at the snapshot.
constexpr int kSessionShift = 8;
constexpr int kFadeShift = 16;
constexpr int kStartShift = 24;
constexpr uint32_t kStartMask = 3U << kStartShift;
constexpr int kVariationShift = 26;
constexpr uint32_t kVariationMask = 0xF;
constexpr uint32_t kSetsSession = 0x80000000;
constexpr uint32_t kSetsCourseRate = 0x40000000;

// The rate of every course's session.
constexpr uint32_t kCourseRate = wave_race_64::SessionRate(wave_race_64::CourseSession(0));

constexpr bool CoursesShareRate()
{
    for (uint32_t course = 0; course < wave_race_64::kCourses; course++)
    {
        if (wave_race_64::SessionRate(wave_race_64::CourseSession(course)) != kCourseRate)
        {
            return false;
        }
    }

    return true;
}

static_assert(CoursesShareRate(), "one call of osAiSetFrequency serves every course's session");

// Sequence 0x02 never repeats exactly, and the length analysis gave it the limit of 600 s. Its script jumps back every
// 99.72 s, four of its channels repeat figures of 0.05 s and 0.4 s, and the rest of its music drifts. In a run of
// 600 s, the music matches itself best 76.3 to 78.5 s later, and less closely each time. The measured length covers two
// of those cycles from the first sound at 0.72 s.
constexpr SongLength kSequenceLengths[] = {{.number = 0x02, .seconds = 157.0}};

// The functions that start a sequence.
constexpr uint32_t kStarts[] = {wave_race_64::kStartOnPlayer1, wave_race_64::kStartCourseMusic,
                                wave_race_64::kStartOnPlayer2, wave_race_64::kStartOnPlayer3};

// The index of `start` in kStarts, or the count of kStarts for another function.
constexpr uint32_t StartIndex(uint32_t start)
{
    return static_cast<uint32_t>(std::ranges::find(kStarts, start) - std::begin(kStarts));
}

// The largest value of the track number's 8-bit fields: the sequence, the session and the fade-in.
constexpr uint32_t kFieldMask = 0xFF;

// Whether each piece's sequence, session, fade-in, function (as its index in kStarts) and course-music variation fit in
// their fields of the track number. A value too large for its field would spill into the next.
constexpr bool PiecesFit()
{
    if (wave_race_64::CourseSession(wave_race_64::kCourses - 1) > kFieldMask)
    {
        return false;
    }

    for (const wave_race_64::Piece& piece : wave_race_64::kPieces)
    {
        if (piece.sequence > kFieldMask || piece.session > kFieldMask || piece.fade > kFieldMask)
        {
            return false;
        }

        if (StartIndex(piece.start) == std::size(kStarts))
        {
            return false;
        }

        const bool stores = piece.start == wave_race_64::kStartCourseMusic;
        if (stores && (piece.variation < 0 || static_cast<uint32_t>(piece.variation) > kVariationMask))
        {
            return false;
        }
    }

    return true;
}

static_assert(PiecesFit(), "each piece's fields fit in the track number");

uint32_t TrackNumber(const wave_race_64::Piece& piece, uint32_t session)
{
    const uint32_t sets_session = session == wave_race_64::kMenuSession ? 0 : kSetsSession;
    const bool course_rate = wave_race_64::SessionRate(session) == kCourseRate;
    const uint32_t sets_rate = course_rate ? kSetsCourseRate : 0;

    const bool stores = piece.start == wave_race_64::kStartCourseMusic;
    const uint32_t variation = stores ? static_cast<uint32_t>(piece.variation) << kVariationShift : 0;

    return sets_session | sets_rate | variation | StartIndex(piece.start) << kStartShift | piece.fade << kFadeShift |
           session << kSessionShift | piece.sequence;
}

// The start call of the function at kStarts[index], with the sequence and the fade-in from the track's number. The
// course music's function also takes the variation from it.
GameCall StartCall(uint32_t index)
{
    GameCall call = {
        .function = kStarts[index],
        .arguments = {{.track = true, .mask = 0xFF}, {.track = true, .right_shift = kFadeShift, .mask = 0xFF}},
        .track_mask = kStartMask,
        .track_value = index << kStartShift};
    if (kStarts[index] == wave_race_64::kStartCourseMusic)
    {
        call.arguments.push_back({.track = true, .right_shift = kVariationShift, .mask = kVariationMask});
    }

    return call;
}

} // namespace

GameProfile NusNwreUsaRev1()
{
    GameProfile profile;
    profile.game = "Wave Race 64";
    profile.serial = "NUS-NWRE-USA-rev1";
    profile.sha1 = "508dfc2d4caa42b6f6de5263d0aed5e44ac7966a";
    profile.cic = ultralib::machine::Cic::k6102;
    profile.sound_driver = kSuperMario64SoundEngine;
    profile.controller = true;
    profile.eeprom = ultralib::machine::EepromType::k4Kbit;

    // The driver takes over the game thread at the first call of the function that starts the sound effects. It sets
    // the track's session where that isn't the menus', starts the track's sequence through the game's function with the
    // game's fade-in, sends the commands, and then waits.
    //
    // The patch: before a course's session, the driver calls osAiSetFrequency with the courses' rate. The session's
    // reset sets the same rate again. The game sets the rate only in the reset, frames later. The silent buffers before
    // it would play at the menus' rate, and a player that takes a track's rate from its first buffer would then
    // convert the whole track. With the call, a track keeps one rate from its first buffer.
    profile.snapshot_address = kStartEffects;
    profile.snapshot_hit = 1;
    profile.quiet_tries = 1;
    profile.boot_seconds = 8.0;

    CallDriverOptions driver;
    driver.address = kDriverAddress;
    driver.start_calls = {
        {.function = kSetAiFrequency,
         .arguments = {{.value = kCourseRate}},
         .track_mask = kSetsCourseRate,
         .track_value = kSetsCourseRate},
        {.function = kSetSession,
         .arguments = {{.track = true, .right_shift = kSessionShift, .mask = 0xFF}},
         .track_mask = kSetsSession,
         .track_value = kSetsSession},
        StartCall(0),
        StartCall(1),
        StartCall(2),
        StartCall(3),
        {.function = kSendCommands},
    };
    profile.driver = BuildCallDriver(driver);

    // The sequence players run separate scripts. The player's address in s1 distinguishes their jumps.
    profile.loop_watches.push_back(
        {.address = kSequenceJump, .target_register = mips::kT3, .track_register = mips::kS1});

    // Each piece in the session where the game plays it first. A piece that plays in every course's session gets a
    // version for each other course. The race's music plays first in session 2: its version 2 is session 1 (course 0),
    // and version N is session N (course N - 1) for N of 3 or more. 0x19 plays first in session 1, and its version N is
    // session N. Version 2 of the course music 0x07 to 0x0E is the restart after 0x1A, with variation 1 and a fade-in
    // of 120 frames.
    for (const wave_race_64::Piece& piece : wave_race_64::kPieces)
    {
        Track first =
            NumberedTrack(piece.sequence, NumberTitle("Sequence", piece.sequence, TitleBase::kHex), kSequenceLengths);
        first.number = TrackNumber(piece, piece.session);
        profile.tracks.push_back(first);
        if (!piece.in_every_course_session)
        {
            continue;
        }

        for (uint32_t course = 0; course < wave_race_64::kCourses; course++)
        {
            const uint32_t session = wave_race_64::CourseSession(course);
            if (session != piece.session)
            {
                Track version = first;
                version.number = TrackNumber(piece, session);
                profile.tracks.push_back(version);
            }
        }
    }

    return profile;
}

} // namespace usf::rip::games
