#include "core/stopping/feasibility.hpp"

#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <span>

namespace biyos::stopping
{

namespace
{

constexpr Entry kEmpty{.value = 0.0, .lower = 0.0, .upper = 0.0, .own = {}};

Real excess(Real from, Real to) noexcept
{
    return from > to ? from - to : 0.0;
}

Real violation_of(const Entry &entry) noexcept
{
    if (std::isnan(entry.value))
    {
        return std::numeric_limits<Real>::quiet_NaN();
    }
    return (std::max)(excess(entry.lower, entry.value), excess(entry.value, entry.upper));
}

Real bound_of(const Entry &entry) noexcept
{
    const bool upper = excess(entry.value, entry.upper) > excess(entry.lower, entry.value);
    return upper ? entry.upper : entry.lower;
}

Real severity(Real violation) noexcept
{
    return std::isnan(violation) ? kInfinity : violation;
}

}

Feasibility::Feasibility(const Lookup &lookup) : tolerances_(lookup) {}

Check Feasibility::check(const Record &record) const
{
    if (!record.bounds || !record.rows)
    {
        return unchecked(Kind::Convergence);
    }
    return reported(pick(record));
}

Feasibility::Pick Feasibility::pick(const Record &record) const noexcept
{
    Pick worst;
    for (const std::span<const Entry> entries : {*record.bounds, *record.rows})
    {
        for (const Entry &entry : entries)
        {
            const Pick candidate = judged(entry);
            const bool first = worst.entry == nullptr;
            const bool fails = candidate.failed && !worst.failed;
            const bool larger = candidate.failed == worst.failed &&
                                severity(candidate.violation) > severity(worst.violation);
            if (first || fails || larger)
            {
                worst = candidate;
            }
        }
    }
    return worst;
}

Feasibility::Pick Feasibility::judged(const Entry &entry) const noexcept
{
    const bool held = tolerances_.satisfies_lower(entry.value, entry.lower, entry.own) &&
                      tolerances_.satisfies_upper(entry.value, entry.upper, entry.own);
    return {.entry = &entry, .failed = !held, .violation = violation_of(entry)};
}

Check Feasibility::reported(const Pick &pick) const noexcept
{
    const Entry &entry = pick.entry == nullptr ? kEmpty : *pick.entry;
    const Real bound = bound_of(entry);
    const Band band = tolerances_.feasibility(entry.own);
    return {.name = {},
            .kind = Kind::Convergence,
            .verdict = pick.failed ? Verdict::Failed : Verdict::Held,
            .status = TerminationStatus::NotSolved,
            .value = pick.violation,
            .scale = Tolerances::scale_of(bound),
            .absolute = band.absolute,
            .relative = band.relative,
            .threshold = tolerances_.allowance(bound, entry.own)};
}

}
