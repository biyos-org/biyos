#include "linalg/pivot/pivot.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/options.hpp"
#include "core/options/table.hpp"
#include "core/text/text.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/kernel/kernel.hpp"

#include <cmath>
#include <cstddef>
#include <string>
#include <variant>

namespace biyos::linalg
{

namespace
{

[[noreturn]] void refuse(const std::string &reason)
{
    throw Error(ErrorKind::InvalidArgument, "pivoting", reason);
}

void check_front(const Front &front, Signs signs)
{
    const Index rows = front.values.rows();
    const Index columns = front.values.columns();
    if (columns > rows)
    {
        refuse("front columns are " + text_of(columns) + ", above " + text_of(rows) + " rows");
    }
    if (front.summed < 0 || front.summed > columns)
    {
        const std::string range = "[0, " + text_of(columns) + "]";
        refuse("summed columns are " + text_of(front.summed) + ", outside " + range);
    }
    if (front.delayed < 0 || front.delayed > front.summed)
    {
        const std::string range = "[0, " + text_of(front.summed) + "]";
        refuse("delayed columns are " + text_of(front.delayed) + ", outside " + range);
    }
    if (!signs.empty() && signs.size() != to_size(front.summed))
    {
        refuse("signs are " + text_of(signs.size()) + ", not " + text_of(front.summed));
    }
    if (!front.references.empty() && front.references.size() != to_size(front.summed))
    {
        const std::string count = text_of(front.references.size());
        refuse("references are " + count + ", not " + text_of(front.summed));
    }
    for (std::size_t i = 0; i < signs.size(); ++i)
    {
        if (signs[i] != 1 && signs[i] != -1)
        {
            refuse("sign " + text_of(i) + " is " + text_of(int{signs[i]}) + ", not 1 or -1");
        }
    }
}

void check_between(const std::string &name, Real value, Real lower, Real upper)
{
    if (!(value >= lower && value <= upper))
    {
        refuse(name + " is " + text_of(value) + ", outside " + interval_of(lower, upper));
    }
}

const DoubleRule &rule_of(Option option)
{
    return std::get<DoubleRule>(row_of(option_table(), option).rule);
}

void check_settings(const Pivoting::Settings &settings)
{
    const DoubleRule &threshold = rule_of(Option::PivotThresholdU);
    const DoubleRule &delta = rule_of(Option::PivotQuasidefiniteDelta);
    check_between("u", settings.u, threshold.lower, threshold.upper);
    check_between("weak", settings.weak.value_or(settings.u), threshold.lower, settings.u);
    if (!(settings.small >= 0.0 && std::isfinite(settings.small)))
    {
        refuse("small is " + text_of(settings.small) + ", not finite and nonnegative");
    }
    check_between("delta", settings.delta, delta.lower, delta.upper);
}

Report::Claim claim_of(const Elimination &elimination, Index summed, bool delays) noexcept
{
    const Counts &counts = elimination.counts;
    if (counts.nonfinite > 0 || (!delays && elimination.count < summed))
    {
        return Report::Claim::None;
    }
    return counts.perturbed > 0 ? Report::Claim::Perturbed : Report::Claim::Exact;
}

}

Elimination Pivoting::eliminate(Kernel &kernel, Front front, Signs signs, const Settings &settings)
{
    check_front(front, signs);
    check_settings(settings);
    Elimination elimination = do_eliminate(kernel, front, signs, settings);
    elimination.claim = claim_of(elimination, front.summed, capabilities().delays);
    return elimination;
}

Pivoting::Settings settings_of(const Tolerances &tolerances)
{
    return {
        .u = tolerances.threshold<Option::PivotThresholdU>(),
        .small = tolerances.threshold<Option::PivotThresholdSmall>(),
        .delta = tolerances.threshold<Option::PivotQuasidefiniteDelta>(),
    };
}

}
