#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "presolve/bounds/side.hpp"
#include "presolve/matrix.hpp"

namespace biyos::presolve
{

bool accept(Range &edges, const Candidates &candidates) noexcept;
bool confine(Range &extent, const Candidates &candidates) noexcept;
Real farthest(const Column &column, Real value, const Tolerances &tolerances) noexcept;
Band band_within(const Limits &limits, const Tolerances &tolerances) noexcept;
bool narrower(Band band, const Limits &limits, const Tolerances &tolerances) noexcept;
bool inside(const Limits &limits, Real value) noexcept;

}
