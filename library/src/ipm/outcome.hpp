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
    Real share = kInfinity;
    std::string stuck = {};
};

}
