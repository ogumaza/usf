// SPDX-License-Identifier: MIT

// The progress lines of a stage that has nothing to count: a line as the stage starts, and lines by time while it runs.

#include "rip/progress.h"

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

#include "xsflib/testing/capture.h"
#include "xsflib/testing/check.h"

namespace
{

// What a stage that lasts `length` prints with lines by time every `interval`.
std::string StageOutput(std::chrono::milliseconds length, std::chrono::steady_clock::duration interval)
{
    const auto run = [&]
    {
        const auto stage = usf::rip::StartStage("booting the game", "booting", stderr, interval);
        std::this_thread::sleep_for(length);
    };
    return xsflib::testing::OutputOf(stderr, run);
}

// A stage longer than the interval prints its first line and then at least one line by time. No upper count is
// checked: a busy computer can stretch the sleep.
void LinesByTime()
{
    const std::string output = StageOutput(std::chrono::milliseconds(1500), std::chrono::milliseconds(100));

    XSFLIB_CHECK(output.starts_with("booting the game\n  still booting after 0 s\n"));
    XSFLIB_CHECK(output.find("\n  still booting after 1 s\n") != std::string::npos);
}

// Without an interval, only the first line comes.
void NoLinesByTime()
{
    const std::string output = StageOutput(std::chrono::milliseconds(50), std::chrono::steady_clock::duration::zero());

    XSFLIB_CHECK(output == "booting the game\n");
}

} // namespace

int main()
{
    return xsflib::testing::RunTest("progress",
                                    []
                                    {
                                        LinesByTime();
                                        NoLinesByTime();
                                    });
}
