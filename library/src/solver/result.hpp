#pragma once

#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/stopping/stopping.hpp"
#include "core/text/name.hpp"

#include <vector>

namespace biyos::solver
{

inline constexpr StaticName kSolver = "solver";
inline constexpr Real kNoBound = -kInfinity;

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
    Fit fit = Fit::None;
    Real objective = 0.0;
    Real bound = kNoBound;
    Offset nodes = 0;
    Point point;
    stopping::Report report;
};

}
