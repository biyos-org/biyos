#include "expr/evaluation/hessian/work.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "core/triangle/triangle.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <limits>
#include <span>
#include <vector>

namespace biyos
{

namespace
{

constexpr std::size_t kWidest = std::size_t{1} << (std::numeric_limits<std::size_t>::digits - 1);
constexpr Offset kScalar = 1;
constexpr Offset kPush = 1;
constexpr Offset kEntry = 1;
constexpr Offset kVisit = kScalar + to_offset(kLanes);

std::size_t width_of(std::size_t directions, std::size_t lanes) noexcept
{
    return (std::min)(std::bit_ceil(directions), lanes);
}

Offset step_of(std::size_t directions) noexcept
{
    return kScalar + to_offset(width_of(directions, kLanes));
}

}

std::vector<std::size_t> widths_of(std::size_t lanes)
{
    if (lanes > kWidest)
    {
        throw Error(ErrorKind::InvalidArgument,
                    "lanes",
                    text_of(lanes) + " above " + text_of(kWidest));
    }
    std::vector<std::size_t> widths{1};
    while (widths.back() < lanes)
    {
        widths.push_back(width_of(2 * widths.back(), lanes));
    }
    return widths;
}

std::size_t class_of(std::span<const std::size_t> widths, std::size_t directions) noexcept
{
    const auto fits = std::ranges::lower_bound(widths, (std::min)(directions, widths.back()));
    return static_cast<std::size_t>(fits - widths.begin());
}

Offset sweeps_of(std::size_t directions) noexcept
{
    return to_offset((directions + kLanes - 1) / kLanes);
}

Offset cells_of(std::size_t size) noexcept
{
    return triangle::n_cells(to_index(size));
}

Offset work_of(Method method, const Choice &choice) noexcept
{
    const Offset step = step_of(choice.directions);
    switch (method)
    {
    case Method::Dense:
    case Method::Coloring:
        return sweeps_of(choice.directions) * choice.length * step;
    case Method::Pushing:
        return choice.pushes * kPush * step;
    }
    return 0;
}

Offset dense_work(std::size_t size, Offset length) noexcept
{
    const Choice dense{
        .pushes = 0,
        .directions = size,
        .length = length,
        .sweep = Method::Dense,
    };
    return cells_of(size) * kEntry + work_of(Method::Dense, dense);
}

bool coloring_pays(Offset visits, const Choice &choice) noexcept
{
    return visits * kVisit <= work_of(Method::Dense, choice);
}

Method method_of(const Choice &choice) noexcept
{
    if (work_of(Method::Pushing, choice) < work_of(choice.sweep, choice))
    {
        return Method::Pushing;
    }
    return choice.sweep;
}

}
