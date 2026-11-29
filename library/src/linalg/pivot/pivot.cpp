#include "linalg/pivot/pivot.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/options.hpp"
#include "core/options/table.hpp"
#include "core/text/text.hpp"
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
    for (std::size_t i = 0; i < signs.size(); ++i)
    {
        if (signs[i] != 1 && signs[i] != -1)
        {
            refuse("sign " + text_of(i) + " is " + text_of(int{signs[i]}) + ", not 1 or -1");
        }
    }
}

void check_range(const std::string &name, Real value, Option option)
{
    const DoubleRule &rule = std::get<DoubleRule>(row_of(option_table(), option).rule);
    if (!(value >= rule.lower && value <= rule.upper))
    {
        refuse(name + " is " + text_of(value) + ", outside " + interval_of(rule.lower, rule.upper));
    }
}

void check_settings(const Pivoting::Settings &settings)
{
    check_range("u", settings.u, Option::PivotThresholdU);
    if (!(settings.small >= 0.0 && std::isfinite(settings.small)))
    {
        refuse("small is " + text_of(settings.small) + ", not finite and nonnegative");
    }
    check_range("delta", settings.delta, Option::PivotQuasidefiniteDelta);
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
        .delta = tolerances.threshold<Option::PivotQuasidefiniteDelta>(),
    };
}

}
