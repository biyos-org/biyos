#include "core/stopping/limit/deadline.hpp"

#include "core/env/status.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"

namespace biyos::stopping
{

Check Deadline::check(const Record &record) const
{
    Check check = unchecked(Kind::Limit);
    if (record.deadline != nullptr)
    {
        check.status = record.deadline->termination();
        check.verdict =
            check.status == TerminationStatus::NotSolved ? Verdict::Failed : Verdict::Passed;
    }
    return check;
}

}
