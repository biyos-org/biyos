#pragma once

#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/kkt/kkt.hpp"

#include <string>
#include <string_view>

namespace biyos::ipm
{

struct Progress
{
    Index iteration = 0;
    Real objective = 0.0;
    Real primal = 0.0;
    Real dual = 0.0;
    Real complementarity = 0.0;
    Real mu = 0.0;
    Real sigma = 0.0;
    bool clipped = false;
    Mode mode = Mode::Monotone;
    Real step = 0.0;
    Real zstep = 0.0;
    Real delta = 0.0;
    Real deltac = 0.0;
    Index factors = 0;
    Accuracy accuracy;
    Index trials = 0;
    Index nonfinite = 0;
    Index moved = 0;
    Real theta = 0.0;
    Acceptance accept = Acceptance::None;
};

void announce(Stream stream, const Progress &progress) noexcept;
void warn(Stream stream, const std::string &text) noexcept;
void inform(Stream stream, const std::string &text) noexcept;
void debug(Stream stream, std::string_view text) noexcept;

}
