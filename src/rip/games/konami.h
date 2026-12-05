// SPDX-License-Identifier: MIT

// What the profiles of the games with Konami's sequencer share. The sequencer runs as a client of libultra's standard
// synthesis driver, in the audio thread. The games start every sound through one function of the sequencer. A number
// below 0x10 is a command. The numbers from 0x10 to 0xBF take the path of a piece of music, and only those up to the
// game's last piece play. 0xC0 starts a sequence from a table whose entry is a null pointer in each game, and the
// numbers above it up to 0xFF do nothing. A number from 0x100 up starts a sound effect. Each image has a file of its
// own with a KonamiGame: the addresses of the game's functions and data, and the ranges of its songs and effects.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "rip/profile.h"

namespace usf::rip::games
{

// A range of sound numbers, from `first` to `last` inclusive.
struct SoundRange
{
    uint32_t first = 0;
    uint32_t last = 0;
};

// What differs between the images. The functions are the game's, at their KSEG0 addresses.
struct KonamiGame
{
    std::string game;
    std::string serial;
    std::string sha1;

    // The game's function that asks for a piece of music by its number. The game's sound update starts the piece.
    uint32_t play_music = 0;

    // The game's function that plays any sound by its number, at its default level and pan.
    uint32_t play_sound = 0;

    // The game's sound update. The main thread calls it once in each frame of the game, every second field. It passes
    // the sounds that the game asked for to the sequencer.
    uint32_t sound_update = 0;

    // The game's osRecvMesg, and the message queue on which the main thread waits for each retrace.
    uint32_t recv_mesg = 0;
    uint32_t frame_queue = 0;

    // The main loop's call of osRecvMesg. The snapshot takes over the main thread there, at the first quiet arrival
    // from the `snapshot_wait`th on. The arrivals that may follow all come before the title screen asks for its music.
    uint32_t frame_wait = 0;
    int snapshot_wait = 0;

    // The ends of the sequencer's three kinds of loop. Each is a `jr ra` whose delay slot writes the address where the
    // loop starts into the position of the track. `loop_end` and `inner_loop_end` end the two levels of counted loop,
    // with the count in v0, the start in t4 and the track in a0. A count of 0 repeats for ever. `segno_jump` jumps
    // back to the mark of the track for ever, with the mark in t7 and the track in t6.
    uint32_t loop_end = 0;
    uint32_t inner_loop_end = 0;
    uint32_t segno_jump = 0;

    // RDRAM that the game never uses, for the driver.
    uint32_t driver_address = 0;

    // The numbers of the pieces of music and of the sound effects that the sequencer's tables cover.
    SoundRange music;
    SoundRange effects[2];

    // The pieces that play a lower piece again: the same sequence data and the same entry in the sequencer's table of
    // pieces. The set leaves them out.
    std::vector<uint32_t> repeated_music;
};

// The sets of a game.
enum class KonamiSet
{
    kMusic,
    kSoundEffects,
};

// The profile of one set of the game: the snapshot, the driver, the loop watches and a track for each number of the
// set's ranges.
GameProfile KonamiProfile(const KonamiGame& game, KonamiSet set);

} // namespace usf::rip::games
