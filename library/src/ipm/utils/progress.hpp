#pragma once

#include "core/events/stream.hpp"
#include "core/numbers.hpp"

#include <string>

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
    Real step = 0.0;
    Real zstep = 0.0;
    Real delta = 0.0;
    Index trials = 0;
};

void announce(Stream stream, const Progress &progress) noexcept;
void warn(Stream stream, const std::string &text) noexcept;

}
