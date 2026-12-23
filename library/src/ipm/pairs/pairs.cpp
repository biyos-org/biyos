#include "ipm/pairs/pairs.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/pair.hpp"
#include "ipm/form/problem.hpp"

#include <cmath>
#include <cstddef>
#include <span>
#include <string>

namespace biyos::ipm
{

namespace
{

[[noreturn]] void refuse(std::size_t pair, const std::string &reason)
{
    throw Error(ErrorKind::Internal, "pair " + text_of(pair), reason);
}

void check(std::size_t pair, const Side &side, const Bounds &bounds)
{
    const Index variables = to_index(bounds.lower.size());
    if (side.variable < 0 || side.variable >= variables)
    {
        const std::string range = " out of range for " + text_of(variables) + " variables";
        refuse(pair, "variable " + text_of(side.variable) + range);
    }
    if (!identical(std::abs(side.sign), 1.0))
    {
        refuse(pair, "sign " + text_of(side.sign) + " is not 1 or -1");
    }
    if (!bounded(side.bound))
    {
        refuse(pair, "bound " + text_of(side.bound) + " is not finite");
    }
    const std::size_t variable = to_size(side.variable);
    if (pinned(bounds.lower[variable], bounds.upper[variable]))
    {
        refuse(pair, "variable " + text_of(side.variable) + " is fixed");
    }
}

void check(std::span<const Pair> pairs, const Bounds &bounds)
{
    for (std::size_t k = 0; k < pairs.size(); ++k)
    {
        check(k, pairs[k].p, bounds);
        check(k, pairs[k].q, bounds);
        if (pairs[k].p.variable == pairs[k].q.variable)
        {
            refuse(k, "variable " + text_of(pairs[k].p.variable) + " is on both sides");
        }
    }
}

}

Problem &Pairing::prepare(Problem &inner,
                          std::span<const Pair> pairs,
                          const Tolerances &tolerances,
                          Timing timing)
{
    check(pairs, inner.variable_bounds());
    return do_prepare(inner, pairs, tolerances, timing);
}

}
