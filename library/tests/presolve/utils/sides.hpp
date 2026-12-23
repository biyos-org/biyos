#pragma once

#include "core/numbers.hpp"
#include "presolve/duals.hpp"
#include "presolve/matrix.hpp"

#include <vector>

namespace biyos::test
{

struct Sides
{
    std::vector<Real> lower;
    std::vector<Real> upper;

    presolve::Box box() const noexcept;
};

Sides sides_of(const presolve::Matrix &matrix);

}
