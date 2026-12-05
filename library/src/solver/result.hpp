#pragma once

#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/stopping/stopping.hpp"

#include <vector>

namespace biyos::solver
{

struct Point
{
    std::vector<Real> x;
    std::vector<Real> rows;
    std::vector<Real> bounds;
};

struct Result
{
    TerminationStatus termination = TerminationStatus::NotSolved;
    ResultStatus primal = ResultStatus::None;
    ResultStatus dual = ResultStatus::None;
    Claim claim = Claim::None;
    Real objective = 0.0;
    Point point;
    stopping::Report report;
};

}
