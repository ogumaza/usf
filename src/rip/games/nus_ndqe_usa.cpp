// SPDX-License-Identifier: MIT

// Donald Duck: Goin' Quackers (USA): Ubi Soft's SND library on libultra's sequence player.
//
// The game runs with a controller, an EEPROM of 4 Kbit and Start pressed at field 600.
//
// - The library reads the game's standard MIDI files itself and sends their events to libultra's ALSeqPlayer at
//   0x80166350, once an audio frame, through its tick at 0x800A8F34.
// - A song is a list: a resource of type 0x0B whose items name the files of the sequence file at cartridge offset
//   0x1E6FAC, one after another. The game keeps the records of the 43 lists at 0x8016B71C to 0x80173084. The function
//   at 0x800A3BAC starts a list. It takes the list's record in a1 and a structure of settings in a2, whose byte at
//   offset 4 scales the list's volume byte, out of 128.
// - The attract mode calls it through the resource dispatcher at 0x800ACD94: at 22.14 s for the title's list, whose
//   settings give 127, and at 46.66 s for the next list, whose settings give 79. The game's code turns the title down
//   to 79 within a second (0x800A3DCC). Every list here plays at 79.
// - The callback at 0x800A395C moves a list on to its next item at the end of each file. At 0x800A3988 it stores the
//   index of the item that starts. Index 0 starts each pass of a list again.

#include <array>
#include <cstdint>

#include "rip/driver.h"
#include "rip/games/games.h"
#include "rip/games/tracks.h"
#include "rip/mips.h"

namespace usf::rip::games
{
namespace
{

// The field at which the run presses Start, for six fields.
constexpr uint64_t kStartField = 600;

constexpr uint32_t kStartList = 0x800A3BAC;
constexpr uint32_t kListPass = 0x800A3988;

// The snapshot comes at the title's start, in the game thread, inside Ubi's play function at 0x800A5780. Left to run,
// the title screen plays sound effects every few seconds and leaves for the attract mode, whose scenes stop the audio.
// A driver takes over the game thread at the snapshot instead. It starts the track's list once, with the arguments of
// the title's start: -1 in a0, the settings at 0x80025DE8 in a2, 0 in a3, and 0, 1 and the list's slot at 0x800DBE54
// on the stack. It then releases the library's lock at 0x800AA510 once: the play function took it at 0x800A57C0, and
// the audio thread waits for it at 0x800ABE48. Then, once a field, it makes the library's two calls of the game's
// frame at 0x80028D58.
//
// The VI manager sends each retrace to one queue only, at 0x800CB1E8, and the audio thread waits on it (0x80084718).
// The manager keeps no list of clients. A retrace tap therefore takes the place of the manager's call of osSendMesg at
// 0x8000800C. It sends the retrace to the audio thread's queue and to the driver's, and the driver waits on its queue
// in osRecvMesg. The game's idle thread then runs a branch to itself.
constexpr uint32_t kUnlock = 0x800AA510;
constexpr uint32_t kSoundFrame = 0x800A55FC;
constexpr uint32_t kSoundFrameEnd = 0x800B23C0;
constexpr uint32_t kSettings = 0x80025DE8;
constexpr uint32_t kListSlot = 0x800DBE54;

// The start's arguments on the stack: 16 bytes into the driver's frame, which begins 32 bytes below the dispatcher's
// frame at 0x80025D80.
constexpr uint32_t kStackArguments = 0x80025D70;

// RDRAM that the game leaves at zero: the driver, then the retrace tap.
constexpr uint32_t kDriverAddress = 0x80358000;
constexpr uint32_t kTapAddress = 0x80358400;

constexpr uint32_t kCreateMesgQueue = 0x80003E60;
constexpr uint32_t kRecvMesg = 0x80004190;
constexpr uint32_t kSendMesg = 0x8000D360;
constexpr uint32_t kRetraceSend = 0x8000800C;

// The settings' byte at offset 4: the volume, 79.
constexpr uint32_t kSettingsVolume = kSettings + 4;
constexpr uint32_t kVolume79 = 79u << 24;
constexpr uint32_t kVolumeByte = 0xFF000000;

// A list's record, and the ID of its resource.
struct List
{
    uint32_t record = 0;
    uint32_t id = 0;
};

constexpr std::array<List, 43> kLists = {{
    {.record = 0x8016B71C, .id = 0x003F0008}, {.record = 0x8016B7FC, .id = 0x004B0002},
    {.record = 0x8016B8A4, .id = 0x00400025}, {.record = 0x8016B984, .id = 0x003F0017},
    {.record = 0x8016B9F4, .id = 0x00400012}, {.record = 0x8016BA64, .id = 0x00420011},
    {.record = 0x8016BB0C, .id = 0x00410016}, {.record = 0x8016DE7C, .id = 0x00400019},
    {.record = 0x8016E234, .id = 0x00400020}, {.record = 0x8016ED94, .id = 0x00400026},
    {.record = 0x8016EE3C, .id = 0x00400015}, {.record = 0x8016F034, .id = 0x004B000A},
    {.record = 0x8016F5E4, .id = 0x004B0007}, {.record = 0x8016F654, .id = 0x00450002},
    {.record = 0x8016F964, .id = 0x003F0012}, {.record = 0x8016F9D4, .id = 0x003F0013},
    {.record = 0x8016FA44, .id = 0x003F0014}, {.record = 0x8016FEA4, .id = 0x00420027},
    {.record = 0x8016FF4C, .id = 0x003F000D}, {.record = 0x801706BC, .id = 0x00420002},
    {.record = 0x80170B1C, .id = 0x00420013}, {.record = 0x80170DF4, .id = 0x0042001D},
    {.record = 0x80170E64, .id = 0x0042001C}, {.record = 0x801712FC, .id = 0x00410003},
    {.record = 0x801716B4, .id = 0x00410007}, {.record = 0x8017191C, .id = 0x0041000E},
    {.record = 0x80171B14, .id = 0x0041001E}, {.record = 0x80171B84, .id = 0x00410013},
    {.record = 0x80171CD4, .id = 0x0041001B}, {.record = 0x80171D44, .id = 0x0041001C},
    {.record = 0x80171DB4, .id = 0x0041001D}, {.record = 0x8017216C, .id = 0x003F0015},
    {.record = 0x801721DC, .id = 0x00400023}, {.record = 0x80172214, .id = 0x00420018},
    {.record = 0x80172284, .id = 0x00410017}, {.record = 0x801722BC, .id = 0x004B0004},
    {.record = 0x8017232C, .id = 0x00430002}, {.record = 0x80172914, .id = 0x0040000F},
    {.record = 0x801729F4, .id = 0x0040000B}, {.record = 0x80172B0C, .id = 0x003F0001},
    {.record = 0x80172C94, .id = 0x00420016}, {.record = 0x80172FA4, .id = 0x00420023},
    {.record = 0x80173084, .id = 0x00420025},
}};

} // namespace

GameProfile NusNdqeUsa()
{
    GameProfile profile;
    profile.game = "Donald Duck: Goin' Quackers";
    profile.serial = "NUS-NDQE-USA";
    profile.sha1 = "f992a60c6e28ba818900e008faab01739715ae74";
    profile.sound_driver = "Ubi Soft's SND library on libultra sequence player";
    profile.controller = true;
    profile.eeprom = ultralib::machine::EepromType::k4Kbit;
    profile.input = {{.at = kStartField, .state = {.buttons = ultralib::machine::button::kStart}},
                     {.at = kStartField + 6}};

    profile.snapshot_address = kStartList;
    profile.boot_seconds = 30.0;

    const RetraceTap tap = {
        .address = kTapAddress, .create_queue = kCreateMesgQueue, .send_mesg = kSendMesg, .send_call = kRetraceSend};

    CallDriverOptions driver;
    driver.address = kDriverAddress;
    driver.end = kTapAddress;
    driver.start_calls = {MakeRetraceTapQueue(tap),
                          {.function = kStartList,
                           .arguments = {{.value = 0xFFFFFFFF}, {.track = true}, {.value = kSettings}, {.value = 0}}},
                          {.function = kUnlock}};
    driver.frame_calls = {{.function = kSoundFrame}, {.function = kSoundFrameEnd}};
    driver.wait_call = MessageWait(kRecvMesg, kTapAddress);
    profile.driver = BuildCallDriver(driver);
    profile.rdram_patches = RetraceTapPatches(tap);
    profile.rdram_patches.push_back({.address = kSettingsVolume, .words = {kVolume79}, .mask = kVolumeByte});
    profile.rdram_patches.push_back({.address = kStackArguments, .words = {0, 1, kListSlot}});

    profile.loop_watches.push_back({.address = kListPass, .match_register = mips::kV0, .match_value = 0});

    for (const List& list : kLists)
    {
        profile.tracks.push_back(NumberedTrack(list.record, NumberTitle("List", list.id, TitleBase::kHex)));
    }

    return profile;
}

} // namespace usf::rip::games
