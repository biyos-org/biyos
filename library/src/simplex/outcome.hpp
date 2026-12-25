#pragma once

#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "simplex/basis/basis.hpp"

#include <vector>

namespace biyos::simplex
{

enum class Ending
{
    Optimal,
    Feasible,
    Infeasible,
    DualInfeasible,
    Stopped,
    Undecided,
};

struct Point
{
    std::vector<Real> x;
    std::vector<Real> y;
    std::vector<Real> d;
};

struct Infeasibility
{
    Index count = 0;
    Real sum = 0.0;
};

struct Record
{
    Index iterations = 0;
    Index opening = 0;
    Index bland = 0;
    Offset flips = 0;
    Offset shifts = 0;
    Index refactors = 0;
    Offset nonzeros = 0;
    Index repairs = 0;
    Index kept = 0;
    Index doubts = 0;
    Real drift = 0.0;
};

struct Outcome
{
    Ending ending;
    TerminationStatus status;
    Basis basis;
    Point point;
    Infeasibility primal;
    Infeasibility dual;
    std::vector<Real> shifts;
    std::vector<Real> ray;
    Record record;
};

}
