#include "linalg/pivot/quasidefinite.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/front/step.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/pivot/pivot.hpp"

#include <cmath>
#include <memory>
#include <numeric>
#include <span>

namespace biyos::linalg
{

namespace
{

Real largest_below(Tile<const Real> a, Index k) noexcept
{
    Real best = 0.0;
    for (Index m = k + 1; m < a.rows(); ++m)
    {
        const Real size = std::abs(a.at(m, k));
        if (std::isnan(size) || size > best)
        {
            best = size;
        }
    }
    return best;
}

bool lifted(Real d, Real sign, Real delta) noexcept
{
    return std::signbit(d) != std::signbit(sign) || std::abs(d) < delta;
}

}

Pivoting::Capabilities Quasidefinite::capabilities() const noexcept
{
    return {.delays = false, .perturbs = true};
}

std::unique_ptr<Pivoting> Quasidefinite::fresh() const
{
    return std::make_unique<Quasidefinite>();
}

void Quasidefinite::prepare(Index largest)
{
    permutation_.assign(to_size(largest), 0);
    std::iota(permutation_.begin(), permutation_.end(), Index{0});
    main_.assign(to_size(largest), 0.0);
    below_.assign(to_size(largest), 0.0);
    sizes_.assign(to_size(largest), 1);
    panel_.assign(to_size(largest), 0.0);
}

Elimination Quasidefinite::do_eliminate(Kernel &kernel,
                                        Front front,
                                        Signs signs,
                                        const Settings &settings)
{
    const Tile<Real> a = front.values;
    if (to_size(a.rows()) > main_.size())
    {
        throw Error(ErrorKind::Internal,
                    "quasidefinite pivoting",
                    "was not prepared for the front");
    }
    if (signs.empty() && front.summed > 0)
    {
        throw Error(ErrorKind::InvalidArgument,
                    "quasidefinite pivoting",
                    "needs the expected signs");
    }
    Counts counts{};
    Index k = 0;
    for (; k < front.summed; ++k)
    {
        const Real d = a.at(k, k);
        if (!std::isfinite(d))
        {
            break;
        }
        const Real largest = largest_below(a, k);
        const Real sign = signs[to_size(k)];
        const bool perturbed = lifted(d, sign, settings.delta);
        const Real pivot = perturbed ? sign * settings.delta : d;
        if (!std::isfinite(largest / std::abs(pivot)))
        {
            break;
        }
        apply_pivot(kernel, a, k, pivot_at(k, pivot), panel_);
        ++(std::signbit(pivot) ? counts.negative : counts.positive);
        counts.perturbed += perturbed ? 1 : 0;
    }
    counts.nonfinite = nonfinite_of(a, k, front.summed);
    return result(front.summed, k, counts);
}

Diagonal Quasidefinite::pivot_at(Index k, Real pivot)
{
    main_[to_size(k)] = pivot;
    return {
        .main = std::span<const Real>(main_).subspan(to_size(k), 1),
        .below = std::span<const Real>(below_).subspan(to_size(k), 1),
        .sizes = std::span<const Index>(sizes_).subspan(to_size(k), 1),
    };
}

Elimination Quasidefinite::result(Index summed, Index count, const Counts &counts) const
{
    return {
        .count = count,
        .permutation = std::span<const Index>(permutation_).first(to_size(summed)),
        .d =
            {
                .main = std::span<const Real>(main_).first(to_size(count)),
                .below = std::span<const Real>(below_).first(to_size(count)),
                .sizes = std::span<const Index>(sizes_).first(to_size(count)),
            },
        .counts = counts,
    };
}

}
