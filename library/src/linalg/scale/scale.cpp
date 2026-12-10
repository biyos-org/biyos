#include "linalg/scale/scale.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "linalg/sparse/partner.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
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

void Scale::reset(Index size)
{
    d.assign(to_size(size), 1.0);
    partners.assign(to_size(size), kAlone);
    rank = kUnknown;
}

void Scaling::scale(const Pattern &pattern,
                    std::span<const Real> values,
                    Scale &result,
                    Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "scale");
    check_values(pattern, values);
    result.reset(pattern.size());
    fill(pattern, values, result);
}

Real largest_scaled(const Pattern &pattern,
                    std::span<const Real> values,
                    std::span<const Real> scale)
{
    const std::span<const Offset> starts = pattern.starts();
    const std::span<const Index> rows = pattern.rows();
    Real largest = 0.0;
    for (Index j = 0; j < pattern.size(); ++j)
    {
        for (Offset p = starts[to_size(j)]; p < starts[to_size(j) + 1]; ++p)
        {
            const Real both = scale[to_size(rows[to_size(p)])] * scale[to_size(j)];
            largest = (std::max)(largest, std::abs(both * values[to_size(p)]));
        }
    }
    return largest;
}

void column_largest(const Pattern &pattern,
                    std::span<const Real> values,
                    std::span<const Real> scale,
                    std::span<Real> largest)
{
    const std::span<const Offset> starts = pattern.starts();
    const std::span<const Index> rows = pattern.rows();
    std::ranges::fill(largest, 0.0);
    for (Index j = 0; j < pattern.size(); ++j)
    {
        for (Offset p = starts[to_size(j)]; p < starts[to_size(j) + 1]; ++p)
        {
            const Index i = rows[to_size(p)];
            const Real size = std::abs(scale[to_size(i)] * scale[to_size(j)] * values[to_size(p)]);
            largest[to_size(i)] = (std::max)(largest[to_size(i)], size);
            largest[to_size(j)] = (std::max)(largest[to_size(j)], size);
        }
    }
}

}
