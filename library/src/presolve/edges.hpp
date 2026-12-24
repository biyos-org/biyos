#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "presolve/matrix.hpp"
#include "presolve/side.hpp"

namespace biyos::presolve
{

bool accept(Range &edges, const Candidates &candidates) noexcept;
bool confine(Range &extent, const Candidates &candidates) noexcept;
Real farthest(const Column &column, Real value, const Tolerances &tolerances) noexcept;
Band band_within(const Column &column, const Tolerances &tolerances) noexcept;
bool narrower(Band band, const Column &column, const Tolerances &tolerances) noexcept;
bool inside(const Column &column, Real value) noexcept;

}
