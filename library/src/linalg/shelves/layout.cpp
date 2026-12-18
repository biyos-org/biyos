#include "linalg/shelves/layout.hpp"

#include "core/numbers.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/symbolic/utils/saturated.hpp"

#include <algorithm>
#include <cstddef>
#include <span>

namespace biyos::linalg
{

namespace
{

using symbolic::saturated_sum;

Offset reserve_of(const Layout &layout,
                  std::span<const numeric::Room> tasks,
                  std::size_t lanes) noexcept
{
    Offset total = 0;
    for (std::size_t lane = 0; lane < lanes; ++lane)
    {
        total = saturated_sum(total, layout.lane(lane));
    }
    for (const numeric::Room &task : tasks)
    {
        total = saturated_sum(total, layout.held(task));
    }
    return total;
}

}

bool Layout::in_place(const numeric::Room &task) const noexcept
{
    return task.stack > threshold;
}

Offset Layout::lane(std::size_t lane) const noexcept
{
    return lane == kTopLane ? (std::max)(top, threshold) : threshold;
}

Offset Layout::held(const numeric::Room &task) const noexcept
{
    return in_place(task) ? task.stack : task.held;
}

Layout layout_of(std::span<const numeric::Room> tasks, Offset top, std::size_t lanes) noexcept
{
    Layout best{.threshold = 0, .top = top};
    Offset least = reserve_of(best, tasks, lanes);
    for (const numeric::Room &task : tasks)
    {
        const Layout layout{.threshold = task.stack, .top = top};
        const Offset reserve = reserve_of(layout, tasks, lanes);
        if (reserve < least || (reserve == least && layout.threshold < best.threshold))
        {
            best = layout;
            least = reserve;
        }
    }
    return best;
}

}
