// SPDX-License-Identifier: MIT

// The progress lines of the ripper's stages that have nothing to count, such as the boot of a game.

#pragma once

#include <chrono>
#include <cstdio>
#include <string>

#include "xsflib/cli/progress_ticker.h"

namespace usf::rip
{

// Prints `line` to `stream` as a stage starts. Returns the ticker of the stage. Whenever no line has come for
// `interval`, the ticker prints one with the seconds since the start: "  still <doing> after 5 s". The stage lasts as
// long as the ticker.
[[nodiscard]] xsflib::cli::ProgressTicker StartStage(
    const std::string& line, const std::string& doing, std::FILE* stream = stderr,
    std::chrono::steady_clock::duration interval = xsflib::cli::kProgressInterval);

} // namespace usf::rip
