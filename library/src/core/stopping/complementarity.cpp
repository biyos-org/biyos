#include "core/stopping/complementarity.hpp"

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

LinearComplementarity::LinearComplementarity(const Lookup &lookup) : tolerances_(lookup) {}

Check LinearComplementarity::check(const Record &record) const
{
    return linear_complementarity_of(record, tolerances_);
}

}
