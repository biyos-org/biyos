#include "core/stopping/convergence/feasibility.hpp"

#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

Feasibility::Feasibility(const Lookup &lookup) : tolerances_(lookup) {}

Check Feasibility::check(const Record &record) const
{
    return feasibility_of(record, tolerances_);
}

}
