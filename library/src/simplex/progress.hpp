#pragma once

#include "core/events/stream.hpp"
#include "core/numbers.hpp"

namespace biyos::simplex
{

struct Progress
{
    Index iteration = 0;
    Index phase = 0;
    Real objective = 0.0;
    Real primal = 0.0;
    Real dual = 0.0;
    Offset flips = 0;
    Offset shifts = 0;
    Offset nonzeros = 0;
};

void announce(Stream stream, const Progress &progress) noexcept;

}
