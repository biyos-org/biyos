#include "ipm/restore/restore.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/utils/prepared.hpp"

#include <span>

namespace biyos::ipm
{

Problem *Restoration::prepare(Form &form, Timing timing)
{
    Problem *problem = do_prepare(form, timing);
    prepared_ = true;
    return problem;
}

Real Restoration::start(const Entry &entry, Iterate &inner)
{
    check_prepared(prepared_, "restore", "start");
    return do_start(entry, inner);
}

void Restoration::recover(const Iterate &inner, std::span<Real> x, std::span<Real> s, Timing timing)
{
    check_prepared(prepared_, "restore", "recover");
    do_recover(inner, x, s, timing);
}

void Restoration::multipliers(const Iterate &inner, Iterate &outer)
{
    check_prepared(prepared_, "restore", "multipliers");
    do_multipliers(inner, outer);
}

void Restoration::recentre(const Iterate &inner, Real excess)
{
    check_prepared(prepared_, "restore", "recentre");
    do_recentre(inner, excess);
}

}
