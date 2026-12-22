#include "core/stopping/convergence/complementarity.hpp"

#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

Complementarity::Complementarity(const Lookup &lookup) : tolerances_(lookup) {}

Check Complementarity::check(const Record &record) const
{
    return complementarity_of(record, tolerances_);
}

GapComplementarity::GapComplementarity(const Lookup &lookup) : tolerances_(lookup) {}

Check GapComplementarity::check(const Record &record) const
{
    return gap_complementarity_of(record, tolerances_);
}

}
