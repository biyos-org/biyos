#include "solver/pinned.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/ranges.hpp"
#include "solver/result.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace biyos::solver
{

namespace
{

Miss missed(std::size_t row, Real side, Real nearest, Real sign) noexcept
{
    const Real weight = sign / Tolerances::scale_of(side);
    return {.row = row, .weight = weight, .support = weight * side - weight * nearest};
}

std::optional<Miss> miss_of(std::size_t row,
                            const Interval &value,
                            const ipm::Bounds &sides,
                            const Tolerances &tolerances) noexcept
{
    const auto [lower, upper] =
        tolerances.accepted(sides.lower[row], sides.upper[row], sides.own[row]);
    if (value.upper() < lower)
    {
        return missed(row, sides.lower[row], value.upper(), 1.0);
    }
    if (value.lower() > upper)
    {
        return missed(row, sides.upper[row], value.lower(), -1.0);
    }
    return std::nullopt;
}

bool met(std::size_t row,
         const Interval &value,
         const ipm::Bounds &sides,
         const Tolerances &tolerances) noexcept
{
    const auto [lower, upper] =
        tolerances.assured(sides.lower[row], sides.upper[row], sides.own[row]);
    return lower <= value.lower() && value.upper() <= upper;
}

}

bool single(const ipm::Bounds &box) noexcept
{
    return std::ranges::equal(box.lower, box.upper, pinned);
}

Standing standing_of(const nlp::Problem &problem,
                     const ipm::Bounds &box,
                     const Model &model,
                     const Tolerances &tolerances,
                     Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "standing");
    Ranges ranges(model);
    ranges.place(box, tolerances);
    const std::span<const Index> rows = problem.functions().rows;
    const ipm::Bounds sides = problem.row_bounds();
    const std::vector<bool> defined = ranges.defined();
    Standing standing;
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        const Interval value = ranges.of(rows[i]);
        const Interval proved = defined[to_size(rows[i])] ? value : Interval::entire();
        const std::optional<Miss> miss = miss_of(i, value, sides, tolerances);
        standing.met = standing.met && met(i, proved, sides, tolerances);
        if (miss && (!standing.miss || miss->support > standing.miss->support))
        {
            standing.miss = miss;
        }
    }
    return standing;
}

}
