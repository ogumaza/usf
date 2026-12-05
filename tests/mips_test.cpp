// SPDX-License-Identifier: MIT

// The MIPS encoder against the instruction formats of the MIPS architecture's manuals, and the generic driver run on
// the core: its calls must reach the game's functions with the arguments that its options give.

#include "rip/mips.h"

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "ultralib/machine/system.h"
#include "ultralib/testing/test_programs.h"
#include "xsflib/testing/check.h"

#include "rip/driver.h"

namespace
{

namespace mips = usf::rip::mips;

using ultralib::machine::kKseg0;

void Encodings()
{
    // Each value is the instruction's fields packed by hand from the manuals' formats: opcode, rs, rt, immediate for
    // the I-type, and SPECIAL, rs, rt, rd, sa, function for the R-type.
    XSFLIB_CHECK(mips::Lui(mips::kT0, 0xA440) == 0x3C08A440);                // 001111 00000 01000 0xA440
    XSFLIB_CHECK(mips::Ori(mips::kA0, mips::kA0, 0x1234) == 0x34841234);     // 001101 00100 00100
    XSFLIB_CHECK(mips::Addiu(mips::kSp, mips::kSp, 0xFFE0) == 0x27BDFFE0);   // 001001 11101 11101
    XSFLIB_CHECK(mips::Andi(mips::kT5, mips::kT5, 3) == 0x31AD0003);         // 001100 01101 01101
    XSFLIB_CHECK(mips::Lw(mips::kS0, mips::kS1, 0x10) == 0x8E300010);        // 100011 10001 10000
    XSFLIB_CHECK(mips::Lbu(mips::kT8, mips::kT7, 0) == 0x91F80000);          // 100100 01111 11000
    XSFLIB_CHECK(mips::Sw(mips::kT1, mips::kT0, 4) == 0xAD090004);           // 101011 01000 01001
    XSFLIB_CHECK(mips::Sll(mips::kA0, mips::kS0, 2) == 0x00102080);          // rt 10000, rd 00100, sa 00010, 000000
    XSFLIB_CHECK(mips::Srl(mips::kT1, mips::kT1, 31) == 0x00094FC2);         // rt 01001, rd 01001, sa 11111, 000010
    XSFLIB_CHECK(mips::Or(mips::kT3, mips::kT1, mips::kZero) == 0x01205825); // rs 01001, rd 01011, 100101
    XSFLIB_CHECK(mips::Addu(mips::kV0, mips::kA0, mips::kA1) == 0x00851021); // rs 00100, rt 00101, rd 00010
    XSFLIB_CHECK(mips::Sltu(mips::kT2, mips::kT1, mips::kT3) == 0x012B502B); // rs 01001, rt 01011, rd 01010
    XSFLIB_CHECK(mips::Jr(mips::kRa) == 0x03E00008);
    XSFLIB_CHECK(mips::Jalr(mips::kRa, mips::kT9) == 0x0320F809);
    XSFLIB_CHECK(mips::High(0x80123456) == 0x8012 && mips::Low(0x80123456) == 0x3456);
    XSFLIB_CHECK(mips::High(0x8012F456) == 0x8013 && mips::Low(0x8012F456) == 0xF456);

    // A jump's target field is the target's word address within its 256 MiB region. A branch's offset counts words from
    // its delay slot.
    mips::Assembler code(0x80001000);
    code.J(0x80001000);
    code.Beq(mips::kT2, mips::kZero, 0x80001000);
    code.Bne(mips::kT1, mips::kT2, 0x80001010);
    code.Jal(0x80001000);
    XSFLIB_CHECK(code.Words()[0] == 0x08000400);
    XSFLIB_CHECK(code.Words()[3] == 0x0C000400); // 000011, the same target field as J
    XSFLIB_CHECK(code.Words()[1] == 0x1140FFFE); // 000100 01010 00000, -2 words from 0x80001008
    XSFLIB_CHECK(code.Words()[2] == 0x152A0001); // 000101 01001 01010, +1 word from 0x8000100C

    // LoadImmediate takes one ADDIU for a value that sign-extends from 16 bits. Otherwise LoadImmediate takes a LUI,
    // with an ORI when the low half isn't zero.
    mips::Assembler values(0x80000000);
    values.LoadImmediate(mips::kA0, 0xFFFFFFF0);
    values.LoadImmediate(mips::kA1, 0x00010000);
    values.LoadImmediate(mips::kA2, 0x80123456);
    XSFLIB_CHECK(values.Words() == (std::vector<uint32_t>{0x2404FFF0, 0x3C050001, 0x3C068012, 0x34C63456}));
}

// Physical addresses of the test's program.
constexpr uint32_t kDriver = 0x00010000;
constexpr uint32_t kStore = 0x00020000;    // A function that stores a0 to a3 at kResults.
constexpr uint32_t kCounters = 0x00020100; // Functions that each add 1 to a word at kResults + 0x10 and on.
constexpr uint32_t kResults = 0x00030000;

// The function at kCounters + 0x20 * n adds 1 to the word at kResults + 0x10 + 4 * n.
uint32_t Counter(uint32_t n)
{
    return kKseg0 | (kCounters + 0x20 * n);
}

uint32_t CounterValue(ultralib::machine::System& system, uint32_t n)
{
    return system.ReadPhysical32(kResults + 0x10 + 4 * n);
}

// Runs the driver for `track` for half a second on the core with the legacy timing.
std::unique_ptr<ultralib::machine::System> RunDriver(const usf::rip::Driver& driver, uint32_t track)
{
    auto owner = std::make_unique<ultralib::machine::System>(ultralib::testing::LegacyOptions());
    ultralib::machine::System& system = *owner;
    system.LoadRom(std::vector<uint8_t>(0x1000, 0));

    ultralib::testing::WriteProgram(system, driver.address - kKseg0, driver.code);
    system.WritePhysical32(driver.track_word - kKseg0, track);

    ultralib::testing::WriteProgram(
        system, kStore,
        {mips::Lui(mips::kT0, mips::High(kKseg0 | kResults)), mips::Sw(mips::kA0, mips::kT0, 0),
         mips::Sw(mips::kA1, mips::kT0, 4), mips::Sw(mips::kA2, mips::kT0, 8), mips::Sw(mips::kA3, mips::kT0, 12),
         mips::Jr(mips::kRa), mips::kNop});
    for (uint32_t n = 0; n < 4; n++)
    {
        const auto offset = static_cast<uint16_t>(0x10 + 4 * n);
        ultralib::testing::WriteProgram(system, Counter(n) - kKseg0,
                                        {mips::Lui(mips::kT0, mips::High(kKseg0 | kResults)),
                                         mips::Lw(mips::kT1, mips::kT0, offset), mips::Addiu(mips::kT1, mips::kT1, 1),
                                         mips::Sw(mips::kT1, mips::kT0, offset), mips::Jr(mips::kRa), mips::kNop});
    }
    ultralib::testing::WriteProgram(system, kCounters + 0x80,
                                    {mips::Lui(mips::kV0, 0x1234), mips::Jr(mips::kRa), mips::kNop});

    ultralib::machine::Cpu& cpu = system.GetCpu();
    cpu.SetCop0(ultralib::machine::kCop0Status, 0);
    cpu.SetGpr(mips::kSp, 0xFFFFFFFF80300000ull);
    cpu.SetPc(0xFFFFFFFF00000000ull | driver.address);

    system.RunSeconds(0.5);

    return owner;
}

// The driver calls the start functions once with the track's number and the frame functions once a frame, each only for
// the tracks and frames that its conditions give.
void DriverRun()
{
    usf::rip::CallDriverOptions options;
    options.address = kKseg0 | kDriver;
    usf::rip::GameCall store;
    store.function = kKseg0 | kStore;
    store.arguments = {{0x5, true, 4}, {0x1234, false, 0}, {0, true, 0}, {0xFFFFFFFF, false, 0}};
    usf::rip::GameCall odd_start;
    odd_start.function = Counter(3);
    odd_start.track_mask = 0x1;
    odd_start.track_value = 0x1;
    options.start_calls = {store, odd_start};

    // Every frame; the first five frames; every frame for a track with the high bit of its low byte clear; frames 9 to
    // 11 for a track with that bit set.
    usf::rip::GameCall every;
    every.function = Counter(0);
    usf::rip::GameCall first_five = every;
    first_five.function = Counter(1);
    first_five.frames = 5;
    usf::rip::GameCall low = every;
    low.function = Counter(2);
    low.track_mask = 0x80;
    low.track_value = 0;
    usf::rip::GameCall window = every;
    window.function = Counter(3);
    window.track_mask = 0x80;
    window.track_value = 0x80;
    window.first_frame = 9;
    window.frames = 12;
    options.frame_calls = {every, first_five, low, window};

    const usf::rip::Driver driver = usf::rip::BuildCallDriver(options);

    XSFLIB_CHECK(driver.address == options.address);
    XSFLIB_CHECK(driver.track_word == driver.address + 4 * static_cast<uint32_t>(driver.code.size() - 1));

    const auto low_owner = RunDriver(driver, 0x21);
    const auto high_owner = RunDriver(driver, 0x80000080);
    ultralib::machine::System& low_track = *low_owner;
    ultralib::machine::System& high_track = *high_owner;

    XSFLIB_CHECK(low_track.ReadPhysical32(kResults) == (0x21u << 4 | 0x5));
    XSFLIB_CHECK(low_track.ReadPhysical32(kResults + 4) == 0x1234);
    XSFLIB_CHECK(low_track.ReadPhysical32(kResults + 8) == 0x21);
    XSFLIB_CHECK(low_track.ReadPhysical32(kResults + 12) == 0xFFFFFFFF);
    XSFLIB_CHECK(high_track.ReadPhysical32(kResults + 8) == 0x80000080);

    // Half a second has 30 fields of NTSC video, give or take one at each end.
    const uint32_t frames = CounterValue(low_track, 0);
    XSFLIB_CHECK(frames >= 29 && frames <= 31);
    XSFLIB_CHECK(CounterValue(low_track, 1) == 5 && CounterValue(high_track, 1) == 5);
    XSFLIB_CHECK(CounterValue(low_track, 2) == frames && CounterValue(high_track, 2) == 0);
    XSFLIB_CHECK(CounterValue(low_track, 3) == 1 && CounterValue(high_track, 3) == 3);
}

// An argument can be the previous call's result, or a field of the track's number.
void DriverArguments()
{
    usf::rip::CallDriverOptions options;
    options.address = kKseg0 | kDriver;
    usf::rip::GameCall returns;
    returns.function = kKseg0 | (kCounters + 0x80);
    usf::rip::GameCall store;
    store.function = kKseg0 | kStore;
    store.arguments = {{.result = true},
                       {.track = true, .mask = 0xFF},
                       {.track = true, .right_shift = 8},
                       {.value = 1, .track = true, .shift = 4, .right_shift = 8, .mask = 0xF}};
    options.start_calls = {returns, store};

    const auto owner = RunDriver(usf::rip::BuildCallDriver(options), 0x2A7);
    ultralib::machine::System& system = *owner;

    XSFLIB_CHECK(system.ReadPhysical32(kResults) == 0x12340000);
    XSFLIB_CHECK(system.ReadPhysical32(kResults + 4) == 0xA7);
    XSFLIB_CHECK(system.ReadPhysical32(kResults + 8) == 0x2);
    XSFLIB_CHECK(system.ReadPhysical32(kResults + 12) == 0x21);
}

// With a wait call, the driver makes the frame calls and then the wait call `fields` times in each frame.
void DriverWaitCall()
{
    usf::rip::CallDriverOptions options;
    options.address = kKseg0 | kDriver;
    usf::rip::GameCall frame;
    frame.function = Counter(0);
    options.frame_calls = {frame};
    usf::rip::GameCall wait;
    wait.function = Counter(1);
    options.wait_call = wait;
    options.fields = 3;

    const auto owner = RunDriver(usf::rip::BuildCallDriver(options), 0);
    ultralib::machine::System& system = *owner;

    // The counters return at once. The run therefore stops anywhere in a frame.
    const uint32_t frames = CounterValue(system, 0);
    const uint32_t waits = CounterValue(system, 1);
    XSFLIB_CHECK(frames > 100);
    XSFLIB_CHECK(waits + 3 >= 3 * frames && waits <= 3 * frames);
}

// A message wait and a message drop call osRecvMesg on the queue with no message pointer, with OS_MESG_BLOCK and
// OS_MESG_NOBLOCK.
void MessageCalls()
{
    const usf::rip::GameCall wait = usf::rip::MessageWait(0x80001000, 0x80002000);
    const usf::rip::GameCall drop = usf::rip::MessageDrop(0x80001000, 0x80002000);

    XSFLIB_CHECK(wait.function == 0x80001000 && drop.function == 0x80001000);
    XSFLIB_CHECK(wait.arguments.size() == 3 && drop.arguments.size() == 3);
    XSFLIB_CHECK(wait.arguments[0].value == 0x80002000 && drop.arguments[0].value == 0x80002000);
    XSFLIB_CHECK(wait.arguments[1].value == 0 && drop.arguments[1].value == 0);
    XSFLIB_CHECK(wait.arguments[2].value == 1 && drop.arguments[2].value == 0);
}

// A retrace client's queue has room for one message. Its buffer follows the queue's 24 bytes, and the client's record
// follows the buffer.
void RetraceClientCalls()
{
    const usf::rip::RetraceClient client = {
        .address = 0x80003000, .create_queue = 0x80001100, .add_client = 0x80001200, .manager = 0x80004000};

    const std::vector<usf::rip::GameCall> calls = usf::rip::AddRetraceClient(client);

    XSFLIB_CHECK(calls.size() == 2);
    XSFLIB_CHECK(calls[0].function == 0x80001100 && calls[0].arguments.size() == 3);
    XSFLIB_CHECK(calls[0].arguments[0].value == 0x80003000 && calls[0].arguments[1].value == 0x80003018 &&
                 calls[0].arguments[2].value == 1);
    XSFLIB_CHECK(calls[1].function == 0x80001200 && calls[1].arguments.size() == 3);
    XSFLIB_CHECK(calls[1].arguments[0].value == 0x80004000 && calls[1].arguments[1].value == 0x8000301C &&
                 calls[1].arguments[2].value == 0x80003000);
}

// NuSystem's form takes the client's record, the queue and the type of message, and no manager.
void NuSystemClientCalls()
{
    const usf::rip::RetraceClient client = {
        .address = 0x80003000, .create_queue = 0x80001100, .add_client = 0x80001200, .message_type = 1};

    const std::vector<usf::rip::GameCall> calls = usf::rip::AddRetraceClient(client);

    XSFLIB_CHECK(calls.size() == 2);
    XSFLIB_CHECK(calls[0].function == 0x80001100 && calls[0].arguments[0].value == 0x80003000 &&
                 calls[0].arguments[1].value == 0x80003018 && calls[0].arguments[2].value == 1);
    XSFLIB_CHECK(calls[1].function == 0x80001200 && calls[1].arguments.size() == 3);
    XSFLIB_CHECK(calls[1].arguments[0].value == 0x8000301C && calls[1].arguments[1].value == 0x80003000 &&
                 calls[1].arguments[2].value == 1);
}

// A function that reads the manager from a global takes the client's record and the queue.
void GlobalManagerClientCalls()
{
    const usf::rip::RetraceClient client = {
        .address = 0x80003000, .create_queue = 0x80001100, .add_client = 0x80001200};

    const std::vector<usf::rip::GameCall> calls = usf::rip::AddRetraceClient(client);

    XSFLIB_CHECK(calls.size() == 2);
    XSFLIB_CHECK(calls[1].function == 0x80001200 && calls[1].arguments.size() == 2);
    XSFLIB_CHECK(calls[1].arguments[0].value == 0x8000301C && calls[1].arguments[1].value == 0x80003000);
}

// The patch of a BEQ that branches to itself has an offset of -1: BEQ v0, zero is 0x1040FFFF.
void BranchToItself()
{
    const usf::rip::RdramPatch patch = usf::rip::BeqToItself(0x80025D50, mips::kV0, mips::kZero);

    XSFLIB_CHECK(patch.address == 0x80025D50 && patch.words == std::vector<uint32_t>{0x1040FFFF});
    XSFLIB_CHECK(patch.mask == 0xFFFFFFFF);
}

// A retrace tap's stub sends the message to the game's queue with the manager's flag, then to the tap's queue without
// blocking, and returns the result of the first send. The manager's JAL goes to the stub, past the queue and its
// buffer.
void RetraceTapStub()
{
    // A stand-in for osSendMesg that logs a0 to a2 of each call at kResults + 0x40 and on, counts the calls at
    // kResults + 0x3C and returns the count.
    constexpr uint32_t kSend = 0x00020200;
    constexpr uint32_t kCount = kResults + 0x3C;
    constexpr uint32_t kLog = kResults + 0x40;
    const usf::rip::RetraceTap tap = {
        .address = 0x80028000, .create_queue = 0x80001100, .send_mesg = kKseg0 | kSend, .send_call = 0x80004000};
    const std::vector<usf::rip::RdramPatch> patches = usf::rip::RetraceTapPatches(tap);
    const usf::rip::GameCall create = usf::rip::MakeRetraceTapQueue(tap);

    usf::rip::CallDriverOptions options;
    options.address = kKseg0 | kDriver;
    options.start_calls = {
        {.function = patches.at(0).address, .arguments = {{.value = 0x80031000}, {.value = 0x12345678}, {.value = 1}}},
        {.function = kKseg0 | kStore, .arguments = {{.result = true}}}};
    const usf::rip::Driver driver = usf::rip::BuildCallDriver(options);

    auto owner = std::make_unique<ultralib::machine::System>(ultralib::testing::LegacyOptions());
    ultralib::machine::System& system = *owner;
    system.LoadRom(std::vector<uint8_t>(0x1000, 0));
    ultralib::testing::WriteProgram(system, driver.address - kKseg0, driver.code);
    ultralib::testing::WriteProgram(system, patches.at(0).address - kKseg0, patches.at(0).words);
    ultralib::testing::WriteProgram(system, kStore,
                                    {mips::Lui(mips::kT0, mips::High(kKseg0 | kResults)),
                                     mips::Sw(mips::kA0, mips::kT0, 0), mips::Jr(mips::kRa), mips::kNop});
    ultralib::testing::WriteProgram(
        system, kSend,
        {mips::Lui(mips::kT0, mips::High(kKseg0 | kCount)), mips::Lw(mips::kV0, mips::kT0, mips::Low(kCount)),
         mips::Sll(mips::kT1, mips::kV0, 4), mips::Addu(mips::kT1, mips::kT1, mips::kT0),
         mips::Sw(mips::kA0, mips::kT1, mips::Low(kLog)), mips::Sw(mips::kA1, mips::kT1, mips::Low(kLog + 4)),
         mips::Sw(mips::kA2, mips::kT1, mips::Low(kLog + 8)), mips::Addiu(mips::kV0, mips::kV0, 1),
         mips::Sw(mips::kV0, mips::kT0, mips::Low(kCount)), mips::Jr(mips::kRa), mips::kNop});
    ultralib::machine::Cpu& cpu = system.GetCpu();
    cpu.SetCop0(ultralib::machine::kCop0Status, 0);
    cpu.SetGpr(mips::kSp, 0xFFFFFFFF80300000ull);
    cpu.SetPc(0xFFFFFFFF00000000ull | driver.address);

    system.RunSeconds(0.1);

    XSFLIB_CHECK(create.function == 0x80001100 && create.arguments.size() == 3);
    XSFLIB_CHECK(create.arguments[0].value == 0x80028000 && create.arguments[1].value == 0x80028018 &&
                 create.arguments[2].value == 1);
    XSFLIB_CHECK(patches.size() == 2 && patches[0].address == 0x8002801C);
    XSFLIB_CHECK(patches[0].words.size() == usf::rip::kRetraceTapStubWords);
    XSFLIB_CHECK(patches[1].address == 0x80004000 && patches[1].words == std::vector<uint32_t>{0x0C00A007});
    XSFLIB_CHECK(system.ReadPhysical32(kCount) == 2);
    XSFLIB_CHECK(system.ReadPhysical32(kLog) == 0x80031000 && system.ReadPhysical32(kLog + 4) == 0x12345678 &&
                 system.ReadPhysical32(kLog + 8) == 1);
    XSFLIB_CHECK(system.ReadPhysical32(kLog + 16) == 0x80028000 && system.ReadPhysical32(kLog + 20) == 0x12345678 &&
                 system.ReadPhysical32(kLog + 24) == 0);
    XSFLIB_CHECK(system.ReadPhysical32(kResults) == 1);
}

// The driver's address must be in KSEG0.
void DriverOutsideKseg0()
{
    usf::rip::CallDriverOptions options;
    options.address = 0x00010000;
    const auto build = [&options]
    {
        usf::rip::BuildCallDriver(options);
    };

    const std::string error = xsflib::testing::ErrorOf<std::invalid_argument>(build);

    XSFLIB_CHECK(error.find("must be a word-aligned address in KSEG0") != std::string::npos);
}

// A call takes at most four arguments: a0 to a3.
void TooManyArguments()
{
    usf::rip::CallDriverOptions options;
    options.address = 0x80010000;
    usf::rip::GameCall call;
    call.function = 0x80020000;
    call.arguments.resize(5);
    options.start_calls = {call};
    const auto build = [&options]
    {
        usf::rip::BuildCallDriver(options);
    };

    const std::string error = xsflib::testing::ErrorOf<std::invalid_argument>(build);

    XSFLIB_CHECK(error.find("at most four arguments") != std::string::npos);
}

// A driver may end at its `end`, and not past it.
void DriverEnd()
{
    usf::rip::CallDriverOptions options;
    options.address = 0x80010000;
    options.start_calls = {{.function = 0x80020000}};
    const size_t bytes = 4 * usf::rip::BuildCallDriver(options).code.size();

    options.end = options.address + static_cast<uint32_t>(bytes);
    XSFLIB_CHECK(usf::rip::BuildCallDriver(options).code.size() * 4 == bytes);

    options.end -= 4;
    const auto build = [&options]
    {
        usf::rip::BuildCallDriver(options);
    };

    const std::string error = xsflib::testing::ErrorOf<std::invalid_argument>(build);

    XSFLIB_CHECK(error.find("past its end at 0x") != std::string::npos);
}

} // namespace

int main()
{
    return xsflib::testing::RunTest("mips",
                                    []
                                    {
                                        Encodings();
                                        DriverRun();
                                        DriverArguments();
                                        DriverWaitCall();
                                        MessageCalls();
                                        RetraceClientCalls();
                                        NuSystemClientCalls();
                                        GlobalManagerClientCalls();
                                        BranchToItself();
                                        RetraceTapStub();
                                        DriverOutsideKseg0();
                                        TooManyArguments();
                                        DriverEnd();
                                    });
}
