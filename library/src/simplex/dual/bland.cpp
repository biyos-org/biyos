#include "simplex/dual/bland.hpp"

#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "linalg/vector/norm.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace biyos::simplex::dual::bland
{

std::optional<Index> leaving(std::span<const Real> excesses, std::span<const Index> header) noexcept
{
    std::optional<Index> chosen;
    for (std::size_t i = 0; i < excesses.size(); ++i)
    {
        if (excesses[i] > 0.0 && (!chosen || header[i] < header[to_size(*chosen)]))
        {
            chosen = to_index(i);
        }
    }
    return chosen;
}

Step entering(std::span<const Real> values,
              std::span<const Real> direction,
              const Limits &limits,
              Real small,
              Real slope) noexcept
{
    const Real floor = Tolerances::pivot_floor(small, linalg::infinity_norm(direction));
    Step step{.block = std::nullopt,
              .length = kInfinity,
              .minimum = 0.0,
              .slope = slope,
              .floor = floor,
              .flips = {}};
    for (std::size_t j = 0; j < values.size(); ++j)
    {
        const Real rate = direction[j];
        if (!(std::abs(rate) > floor))
        {
            continue;
        }
        const Real slack = rate > 0.0 ? limits.upper[j] - values[j] : values[j] - limits.lower[j];
        const Real length = (std::max)(0.0, slack) / std::abs(rate);
        if (length < step.length)
        {
            step.block = to_index(j);
            step.length = length;
        }
    }
    return step;
}

}
