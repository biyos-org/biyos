#include "noise.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"

#include <cmath>
#include <cstddef>

namespace biyos::test
{

namespace
{

constexpr Real kRounds = 8.0;

}

Real rounding(std::size_t entries, Real magnitude)
{
    return kRounds * static_cast<Real>(entries) * kEpsilon * magnitude;
}

bool agrees(Real value, Real expected, Real noise)
{
    return !Tolerances::exceeds({.value = std::abs(value - expected)}, {.noise = noise});
}

}
