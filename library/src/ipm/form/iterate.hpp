#pragma once

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"

#include <vector>

namespace biyos::ipm
{

struct Iterate
{
    explicit Iterate(Counts counts);

    std::vector<Real> x;
    std::vector<Real> s;
    std::vector<Real> lambda;
    std::vector<Real> zl;
    std::vector<Real> zu;
    std::vector<Real> vl;
    std::vector<Real> vu;
};

}
