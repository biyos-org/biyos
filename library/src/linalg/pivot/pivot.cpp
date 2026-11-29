#include "linalg/pivot/pivot.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/options.hpp"
#include "core/options/table.hpp"
#include "core/text/text.hpp"
#include "linalg/kernel/kernel.hpp"

#include <cmath>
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
    const Index n = front.values.rows();
    if (front.values.columns() != n)
    {
        refuse("front columns are " + text_of(front.values.columns()) + ", not " + text_of(n));
    }
    if (front.summed < 0 || front.summed > n)
    {
        refuse("summed columns are " + text_of(front.summed) + ", outside [0, " + text_of(n) + "]");
    }
    if (!signs.empty() && signs.size() != to_size(front.summed))
    {
        refuse("signs are " + text_of(signs.size()) + ", not " + text_of(front.summed));
    }
}

const DoubleRule &u_rule()
{
    return std::get<DoubleRule>(row_of(option_table(), Option::PivotThresholdU).rule);
}

void check_settings(const Pivoting::Settings &settings)
{
    const DoubleRule &rule = u_rule();
    if (!(settings.u >= rule.lower && settings.u <= rule.upper))
    {
        refuse("u is " + text_of(settings.u) + ", outside " + interval_of(rule.lower, rule.upper));
    }
    if (!(settings.small >= 0.0 && std::isfinite(settings.small)))
    {
        refuse("small is " + text_of(settings.small) + ", not finite and nonnegative");
    }
}

}

Elimination Pivoting::eliminate(Kernel &kernel, Front front, Signs signs, const Settings &settings)
{
    check_front(front, signs);
    check_settings(settings);
    return do_eliminate(kernel, front, signs, settings);
}

Pivoting::Settings settings_of(const Tolerances &tolerances)
{
    return {
        .u = tolerances.threshold<Option::PivotThresholdU>(),
        .small = tolerances.threshold<Option::PivotThresholdSmall>(),
    };
}

}
