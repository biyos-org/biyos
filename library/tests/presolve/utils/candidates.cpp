#include "candidates.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "presolve/matrix.hpp"
#include "presolve/side.hpp"

#include <algorithm>

namespace biyos::test
{

presolve::Column boxed(Real lower, Real upper, Band band) noexcept
{
    const presolve::Origin given{.row = presolve::kNone, .reach = 0.0};
    return {.bounds = {.lower = lower, .upper = upper, .band = band},
            .own = band,
            .box = {.lower = lower, .upper = upper},
            .edges = {.lower = -kInfinity, .upper = kInfinity},
            .extent = {.lower = -kInfinity, .upper = kInfinity},
            .origins = {.lower = given, .upper = given},
            .booked = false};
}

presolve::Candidate candidate_at(presolve::Side side,
                                 Real value,
                                 Real slack,
                                 Real rounding) noexcept
{
    const presolve::Reach reach{.full = slack + rounding,
                                .radius = (std::max)(0.0, slack - rounding)};
    return {.side = side,
            .derived = {.value = value,
                        .rounding = rounding,
                        .reach = reach,
                        .outward = slack + rounding}};
}

}
