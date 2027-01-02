#pragma once

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/stopping/stopping.hpp"
#include "ipm/form/iterate.hpp"

#include <string>

namespace biyos::ipm
{

struct Outcome
{
    Iterate iterate;
    stopping::Report report;
    Index iterations = 0;
    stopping::Misses misses = stopping::Misses::Counted;
    bool definite = true;
    Real share = kInfinity;
    std::string stuck = {};
};

}
