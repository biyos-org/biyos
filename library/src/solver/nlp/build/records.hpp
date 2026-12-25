#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"

#include <vector>

namespace biyos::solver::nlp
{

struct Records
{
    std::vector<Real> lower;
    std::vector<Real> upper;
    std::vector<Band> own;
};

void add(Records &records, Real lower, Real upper, Band own);

}
