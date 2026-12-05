#include "core/stopping/complementarity.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"

#include <optional>

namespace biyos::stopping
{

Complementarity::Complementarity(const Lookup &lookup) : band_(Tolerances(lookup).complementarity())
{
}

Check Complementarity::check(const Record &record) const
{
    const std::optional<Multipliers> &multipliers = record.scales.multipliers;
    if (!record.complementarity || !multipliers)
    {
        return unchecked(Kind::Convergence);
    }
    const Multipliers bounds{.rows = {}, .bounds = multipliers->bounds};
    return scaled_by(*record.complementarity, 1.0, bounds, band_);
}

}
