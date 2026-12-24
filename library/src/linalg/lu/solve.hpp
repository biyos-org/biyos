#pragma once

#include "core/numbers.hpp"
#include "linalg/lu/factors.hpp"
#include "linalg/lu/upper.hpp"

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

struct Product
{
    const Factors &factors;
    const Etas &etas;
    const Upper &upper;
};

struct Sum
{
    Real value;
    Real magnitude;
    Offset terms;
};

Sum sum_of(std::span<const Index> indices,
           std::span<const Real> values,
           Real start,
           std::span<const Real> x) noexcept;
void absolute(std::span<const Real> x, Scratch &scratch) noexcept;
Real cleaned(std::span<Real> x, const Scratch &scratch, Index index) noexcept;
void spread(const Upper &upper,
            Index step,
            Real value,
            std::span<Real> x,
            Scratch &scratch) noexcept;
void forward(Product product, Scratch &scratch, std::span<Real> x) noexcept;
void solve(Product product, Scratch &scratch, std::span<Real> x) noexcept;
void solve_transposed(Product product, Scratch &scratch, std::span<Real> x) noexcept;

}
