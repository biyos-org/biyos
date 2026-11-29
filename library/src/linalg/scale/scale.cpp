#include "linalg/scale/scale.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "linalg/sparse/partner.hpp"
#include "linalg/sparse/pattern.hpp"

#include <cmath>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace biyos::linalg
{

namespace
{

[[noreturn]] void refuse(const std::string &object, const std::string &reason)
{
    throw Error(ErrorKind::InvalidArgument, object, reason);
}

void check_values(const Pattern &pattern, std::span<const Real> values)
{
    if (values.size() != to_size(pattern.entries()))
    {
        refuse("values",
               text_of(values.size()) + " for " + text_of(pattern.entries()) + " entries");
    }
    for (std::size_t k = 0; k < values.size(); ++k)
    {
        if (!std::isfinite(values[k]))
        {
            refuse("value " + text_of(k), "is not finite");
        }
    }
}

}

Scale Scaling::scale(const Pattern &pattern, std::span<const Real> values, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "scale");
    check_values(pattern, values);
    const std::size_t n = to_size(pattern.size());
    Scale scale{
        .d = std::vector<Real>(n, 1.0),
        .partners = std::vector<Index>(n, kAlone),
        .rank = Scale::kUnknown,
    };
    fill(pattern, values, scale);
    return scale;
}

}
