#include "ipm/barrier/centrality.hpp"

#include "core/numbers.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/block/blocks.hpp"

#include <cmath>

namespace biyos::ipm
{

namespace
{

Real ratio_of(Real centrality) noexcept
{
    const Real margin = Centrality::kMargin * (1.0 - centrality);
    if (margin >= Centrality::kCap * centrality)
    {
        return Centrality::kCap;
    }
    return margin / centrality;
}

}

Centrality::Centrality(const Settings &settings) : Adaptive(settings) {}

Real Centrality::centering(Real average, const Subproblem &subproblem, Probe &)
{
    const Real centrality = blocks().centrality(subproblem.u, subproblem.w, average);
    return kScale * std::pow(ratio_of(centrality), kExponent);
}

}
