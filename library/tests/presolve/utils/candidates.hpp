#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "presolve/matrix.hpp"
#include "presolve/side.hpp"

namespace biyos::test
{

presolve::Column boxed(Real lower, Real upper, Band band) noexcept;
presolve::Candidate candidate_at(presolve::Side side,
                                 Real value,
                                 Real slack,
                                 Real rounding) noexcept;

}
