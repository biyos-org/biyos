#include "simplex/pricing/dse.hpp"

#include <algorithm>
#include <cstddef>

namespace biyos::simplex
{

namespace
{

Real squared_norm(std::span<const Real> values) noexcept
{
    Real sum = 0.0;
    for (const Real value : values)
    {
        sum += value * value;
    }
    return sum;
}

}

bool Dse::needs_tau() const noexcept
{
    return true;
}

void Dse::reset(Index rows)
{
    weights_.assign(to_size(rows), 1.0);
}

void Dse::restart(Index position)
{
    weights_[to_size(position)] = 1.0;
}

std::optional<Index> Dse::select(std::span<const Real> infeasibilities) const
{
    std::optional<Index> chosen;
    Real best = 0.0;
    for (std::size_t i = 0; i < infeasibilities.size(); ++i)
    {
        const Real infeasibility = infeasibilities[i];
        if (!(infeasibility > 0.0))
        {
            continue;
        }
        const Real merit = infeasibility * infeasibility / weights_[i];
        if (!chosen || merit > best)
        {
            chosen = to_index(i);
            best = merit;
        }
    }
    return chosen;
}

void Dse::update(const Pivot &pivot)
{
    const std::size_t r = to_size(pivot.position);
    const Real alpha = pivot.column[r];
    const Real exact = squared_norm(pivot.rho);
    for (std::size_t i = 0; i < weights_.size(); ++i)
    {
        const Real ratio = pivot.column[i] / alpha;
        const Real updated = weights_[i] - 2.0 * ratio * pivot.tau[i] + ratio * ratio * exact;
        weights_[i] = (std::max)(updated, ratio * ratio / pivot.leaving);
    }
    weights_[r] = exact / (alpha * alpha);
}

std::span<const Real> Dse::weights() const noexcept
{
    return weights_;
}

}
