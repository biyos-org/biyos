#include "core/stopping/convergence/gap.hpp"

#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

Gap::Gap(const Lookup &lookup) : tolerances_(lookup) {}

Check Gap::check(const Record &record) const
{
    return gap_of(record, tolerances_);
}

}
