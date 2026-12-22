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
    Check check = unchecked(Kind::Limit);
    if (record.iteration)
    {
        const bool reached = *record.iteration >= limit_;
        check.verdict = reached ? Verdict::Passed : Verdict::Failed;
        check.status = reached ? TerminationStatus::IterationLimit : TerminationStatus::NotSolved;
        check.value = static_cast<Real>(*record.iteration);
        check.threshold = static_cast<Real>(limit_);
    }
    return check;
}

}
