#include "core/stopping/stationarity.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"

#include <algorithm>

namespace biyos::stopping
{

Stationarity::Stationarity(const Lookup &lookup) : band_(Tolerances(lookup).stationarity()) {}

Check Stationarity::check(const Record &record) const
{
    const Scales &scales = record.scales;
    if (!record.stationarity || !scales.gradient || !scales.multipliers)
    {
        return unchecked(Kind::Convergence);
    }
    const Real gradient = (std::max)(1.0, *scales.gradient);
    return scaled_by(*record.stationarity, gradient, *scales.multipliers, band_);
}

}
