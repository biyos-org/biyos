#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "simplex/form/form.hpp"

#include <span>

namespace biyos::simplex
{

struct Sum
{
    Real value = 0.0;
    Real magnitude = 0.0;
    Offset terms = 0;
    bool exact = true;

    void add(Real term) noexcept;
    void add_product(Real a, Real b) noexcept;
    Noisy charged() const noexcept;
    Noisy audited() const noexcept;
    Real reach() const noexcept;
};

void add_column(const Matrix &columns, Index variable, Real factor, std::span<Real> y) noexcept;
Sum dot_column(const Matrix &columns, Index variable, std::span<const Real> y) noexcept;
Real squared_norm(const Matrix &columns, Index variable) noexcept;

}
