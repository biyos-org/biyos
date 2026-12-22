#include "core/stopping/limit/iterations.hpp"

#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

Iterations::Iterations(const Lookup &lookup) : limit_(lookup.get_int(Option::IterationLimit)) {}

Check Iterations::check(const Record &record) const
{
    if (!record.iteration)
    {
        return unchecked(Kind::Limit);
    }
    return counted(*record.iteration, limit_, TerminationStatus::IterationLimit);
}

}
