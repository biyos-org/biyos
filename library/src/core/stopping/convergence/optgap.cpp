#include "core/stopping/convergence/optgap.hpp"

#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

OptimalityGap::OptimalityGap(const Lookup &lookup)
    : band_{.absolute = lookup.get_double(Option::TreeGapAbs),
            .relative = lookup.get_double(Option::TreeGapRel)}
{
}

Check OptimalityGap::check(const Record &record) const
{
    Check check = unchecked(Kind::Convergence);
    if (!record.tree)
    {
        return check;
    }
    const Tree &tree = *record.tree;
    const Real objective = tree.incumbent ? tree.incumbent->objective : kInfinity;
    check.value = objective - tree.bound;
    check.scale = Tolerances::scale_of(objective);
    check.absolute = band_.absolute;
    check.relative = band_.relative;
    check.threshold = allowance(objective);
    if (!tree.incumbent || !closes(objective, tree.bound))
    {
        check.verdict = Verdict::Failed;
        return check;
    }
    check.verdict = Verdict::Passed;
    if (closes(objective, tree.proven))
    {
        check.status = TerminationStatus::Optimal;
    }
    return check;
}

Real OptimalityGap::allowance(Real incumbent) const noexcept
{
    return Tolerances::allowance_of(incumbent, band_);
}

bool OptimalityGap::closes(Real incumbent, Real bound) const noexcept
{
    const bool known = incumbent < kInfinity && bound > -kInfinity;
    return known && incumbent - bound <= allowance(incumbent);
}

}
