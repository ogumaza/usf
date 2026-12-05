// SPDX-License-Identifier: MIT

// Akumajou Dracula Mokushiroku (Japan): the game's music and sound effects, through Konami's sequencer (konami.h).
// Pieces and effects go by their numbers in the sequencer's tables.
//
// Addresses come from the game's code in the image and from runs in usf's core. The boot code copies cartridge offset
// 0x1000 to 0x80000400.
//
// - The function at 0x8007B394 puts a sound's number in the sequencer's queue of 8 at 0x80124850. The audio thread's
//   handler (0x8007B08C) empties the queue at 0x8007B830. A number below 0x10 is a command (the table at 0x800A1CE0).
//   Pieces 0x10 to 0x79 start at 0x8007C758. Numbers 0x7A to 0xBF and 0xC1 to 0xFF do nothing there. 0xC0 starts a
//   sequence from the table at 0x80389FE4 (0x8007C7E4 to 0x8007C838), and its entry is a null pointer. Each piece's
//   sequence is read from the cartridge into 0x803A4BE0 as it starts, through the tables of starts and ends at
//   0x800A1984 and 0x800A1B2C. Effects 0x100 to 0x1AB, 0x200 to 0x2E9 and 0x2EA to 0x30B start at 0x8007C21C, through
//   the tables at 0x8038E9DC, 0x8039001C and 0x80390840.
// - The function at 0x80014AF0 asks for a piece. The sound update (0x800125F4) starts it at 0x80012920 through the
//   game's play function (0x800139A8). The play function reaches 0x8007B394 with no level and no pan. The title screen
//   asks for piece 0x6A 9.3 s after boot.
// - No code sets a piece's level, pan or tempo. Commands 2 and 7 to 10 fade the music out when the game changes piece
//   (0x80014D70, 0x8001284C). Commands 3 and 4 pause the music and resume it (0x80014BDC), 0xB and 0xC slow its tempo
//   and restore it (0x80014CF8), and 0xD and 0xE lower its level and restore it (0x80014C68).
// - Sequence command 0xEF sets a track's effect send, plus 0 for a piece and plus the byte at 0x801247F9 for an effect
//   (0x8008015C). That byte is 0 from the sound's set-up. The function at 0x8001363C with 1 sets it to 5. The scenes
//   of one overlay make that call.
// - Command 6 centres every pan (the byte at 0x801247D0, read at 0x8007D22C), and command 5 undoes it. The sound's
//   set-up clears the byte (0x8007B024), and no code in the main segment sends command 6. The game boots in stereo.
// - The main thread (0x800ABD38) waits at 0x800152D8 on the queue at 0x800AE240 for the scheduler's messages: one at
//   each retrace, and one when the graphics of a frame are done. It calls the sound update every second retrace. Under
//   the legacy timing, the arrivals from the 960th to the 1007th aren't quiet. The title screen asks for its music
//   after the 1007th, at 9.33 s.
// - The idle thread loops at 0x8001508C. The instruction there branches to itself.
// - Loops: 0x8007FF58 ends sequence command 0xE8, 0x80080050 ends 0xEA and 0x800800A4 ends 0xEC.
// - The game boots with no sound when no controller is connected.

#include "rip/games/games.h"
#include "rip/games/konami.h"

namespace usf::rip::games
{
namespace
{

const KonamiGame kGame = {
    .game = "Akumajou Dracula Mokushiroku",
    .serial = "NUS-ND3J-JPN",
    .sha1 = "aa70348968589e6ba6e7091ca115fb505099cd97",
    .play_music = 0x80014AF0,
    .play_sound = 0x800139A8,
    .sound_update = 0x800125F4,
    .recv_mesg = 0x80080DC0,
    .frame_queue = 0x800AE240,
    .frame_wait = 0x800152D8,
    .snapshot_wait = 940,
    .loop_end = 0x8007FF58,
    .inner_loop_end = 0x80080050,
    .segno_jump = 0x800800A4,
    .driver_address = 0x803FF000,
    .music = {.first = 0x10, .last = 0x79},
    .effects = {{.first = 0x100, .last = 0x1AB}, {.first = 0x200, .last = 0x30B}},
};

} // namespace

GameProfile NusNd3jJpn()
{
    return KonamiProfile(kGame, KonamiSet::kMusic);
}

GameProfile NusNd3jJpnEffects()
{
    return KonamiProfile(kGame, KonamiSet::kSoundEffects);
}

} // namespace usf::rip::games
