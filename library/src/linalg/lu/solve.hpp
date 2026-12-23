#pragma once

#include "core/numbers.hpp"
#include "linalg/lu/factors.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::lu
{

struct Scratch
{
    std::vector<Real> values;
    std::vector<Real> magnitudes;
    std::vector<Offset> terms;
};

void solve(const Factors &factors, Scratch &scratch, std::span<Real> x);
void solve_transposed(const Factors &factors, Scratch &scratch, std::span<Real> x);

}
