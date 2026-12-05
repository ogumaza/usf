// SPDX-License-Identifier: MIT

// Akumajou Dracula Mokushiroku Gaiden: Legend of Cornell (Japan): the game's music and sound effects, through Konami's
// sequencer (konami.h). Pieces and effects go by their numbers in the sequencer's tables.
//
// Addresses come from the game's code in the image and from runs in usf's core. The boot code copies cartridge offset
// 0x1000 to 0x80000400. The sequencer and the game's sound layer are those of Akumajou Dracula Mokushiroku
// (nus_nd3j_jpn.cpp) at other addresses. The tables are larger.
//
// - The function at 0x80092584 puts a sound's number in the sequencer's queue of 8 at 0x8013E790. The audio thread's
//   handler (0x8009227C) empties the queue at 0x80092A20. A number below 0x10 is a command (the table at 0x800BB2C4).
//   Pieces 0x10 to 0xB5 start at 0x80093968. Numbers 0xB6 to 0xBF and 0xC1 to 0xFF do nothing there. 0xC0 starts a
//   sequence from the table at 0x8027094C (0x800939F4 to 0x80093A48). Its entry there is a null pointer.
// - As a piece starts, the function at 0x80019B20 decompresses its sequence from the cartridge into 0x802912A0. The
//   tables at 0x800BAD88 and 0x800BB020 give the start and the end of each piece's data. The function at 0x80093A60
//   checks the sequence against the sum in its header. The table at 0x80270800 has two bytes for each piece. The first
//   is the number of the piece's tracks.
// - Seven pairs of pieces play the same music: 0x28 and 0x29, 0x35 and 0x36, 0x4F and 0x50, 0x6F and 0x74, 0x70 and
//   0x75, 0x99 and 0x9A, and 0xAD and 0xB3. Each pair has the same data in the cartridge and the same entry at
//   0x80270800. Otherwise the sequencer and the sound layer use a piece's number only in comparisons with the numbers
//   of other sounds. The set leaves out the higher number of each pair.
// - Effects 0x100 to 0x1F7, 0x200 to 0x3E4 and 0x3E5 to 0x420 start at 0x8009340C. Below 0x3E5, the high byte of the
//   number picks the table through the pointers at 0x800BAD50. Effects 0x100 to 0x1F7 use the table at 0x80278634,
//   0x200 to 0x2FF the one at 0x8027A06C and 0x300 to 0x3E4 the one at 0x8027C51C. Effects 0x3E5 to 0x420 go through
//   0x800936C4 to the table at 0x8027CE28 and play on channels 0x14 and 0x15. The comparison at 0x800936DC ends that
//   range at 0x420.
// - The function at 0x8001746C asks for a piece. The sound update (0x80014F14) starts it at 0x80015240 through the
//   game's play function (0x80016324). The play function reaches 0x80092584 with no level and no pan. The title screen
//   asks for piece 0x1F 9.20 s after boot.
// - No code sets a piece's level, pan or tempo. Commands 2 and 7 to 10 fade the music out when the game changes piece
//   (0x800176EC, 0x8001516C). Commands 3 and 4 pause the music and resume it (0x80017558), 0xB and 0xC slow its tempo
//   and restore it (0x80017674), and 0xD and 0xE lower its level and restore it (0x800175E4).
// - Sequence command 0xEF sets a track's effect send, plus 0 for a piece and plus the byte at 0x8013E739 for an effect
//   (0x8009746C). That byte is 0 from the sound's set-up. The function at 0x80015FB8 with 1 sets it to 5. The main
//   segment calls it only with 0, and so do the scenes of the attract mode. The code of the compressed overlays wasn't
//   read.
// - Command 6 centres every pan (the byte at 0x8013E710, read at 0x80094538), and command 5 undoes it. The sound's
//   set-up clears the byte (0x80092214), and no code in the main segment sends command 6. The game boots in stereo.
// - The main thread (0x800C5FD0) waits at 0x80017DE8 on the queue at 0x800C84D8 for the scheduler's messages: one at
//   each retrace, and one when the graphics of a frame are done. It calls the sound update every second retrace. Under
//   the legacy timing, arrival 922 at 8.561 s is quiet, and the game then loads the title screen. The title screen asks
//   for its music after arrival 964.
// - The idle thread loops at 0x80017A0C. The instruction there branches to itself.
// - Loops: 0x80097268 ends sequence command 0xE8, 0x80097360 ends 0xEA and 0x800973B4 ends 0xEC.
// - The game boots with no sound when no controller is connected.

#include "rip/games/games.h"
#include "rip/games/konami.h"

namespace usf::rip::games
{
namespace
{

const KonamiGame kGame = {
    .game = "Akumajou Dracula Mokushiroku Gaiden: Legend of Cornell",
    .serial = "NUS-ND4J-JPN",
    .sha1 = "50439acb5784bea3a4bbba5188c2aeaa1442099d",
    .play_music = 0x8001746C,
    .play_sound = 0x80016324,
    .sound_update = 0x80014F14,
    .recv_mesg = 0x800980D0,
    .frame_queue = 0x800C84D8,
    .frame_wait = 0x80017DE8,
    .snapshot_wait = 922,
    .loop_end = 0x80097268,
    .inner_loop_end = 0x80097360,
    .segno_jump = 0x800973B4,
    .driver_address = 0x803FF000,
    .music = {.first = 0x10, .last = 0xB5},
    .effects = {{.first = 0x100, .last = 0x1F7}, {.first = 0x200, .last = 0x420}},
    .repeated_music = {0x29, 0x36, 0x50, 0x74, 0x75, 0x9A, 0xB3},
};

} // namespace

GameProfile NusNd4jJpn()
{
    return KonamiProfile(kGame, KonamiSet::kMusic);
}

GameProfile NusNd4jJpnEffects()
{
    return KonamiProfile(kGame, KonamiSet::kSoundEffects);
}

} // namespace usf::rip::games
