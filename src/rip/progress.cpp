// SPDX-License-Identifier: MIT

#include "rip/progress.h"

#include "xsflib/elapsed.h"

namespace usf::rip
{

xsflib::cli::ProgressTicker StartStage(const std::string& line, const std::string& doing, std::FILE* stream,
                                       std::chrono::steady_clock::duration interval)
{
    std::fprintf(stream, "%s\n", line.c_str());

    const auto line_by_time = [doing, start = std::chrono::steady_clock::now()]
    {
        return "  still " + doing + " after " + std::to_string(static_cast<int>(xsflib::SecondsSince(start))) + " s";
    };
    return xsflib::cli::ProgressTicker(stream, interval, line_by_time);
}

} // namespace usf::rip
