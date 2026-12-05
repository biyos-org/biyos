#include "core/stopping/complementarity.hpp"

#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

Complementarity::Complementarity(const Lookup &lookup) : band_(Tolerances(lookup).complementarity())
{
}

Check Complementarity::check(const Record &record) const
{
    if (!record.complementarity || !record.scales.bound_multipliers)
    {
        return unchecked(Kind::Convergence);
    }
    return scaled(*record.complementarity,
                  multiplier_scale(*record.scales.bound_multipliers),
                  band_);
}

}
