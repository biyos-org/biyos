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

void move(Iterate &iterate, const Iterate &direction, Real primal, Real dual) noexcept;

}
