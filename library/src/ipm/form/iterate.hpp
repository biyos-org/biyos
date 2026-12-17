#pragma once

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"

#include <vector>

namespace biyos::ipm
{

struct Iterate
{
    Iterate(Counts counts, Index duals);

    std::vector<Real> x;
    std::vector<Real> s;
    std::vector<Real> lambda;
    std::vector<Real> w;
};

struct Stride
{
    Real primal = 0.0;
    Real rows = 0.0;
    Real bounds = 0.0;
};

void move(Iterate &iterate, const Iterate &direction, Stride stride) noexcept;

}
