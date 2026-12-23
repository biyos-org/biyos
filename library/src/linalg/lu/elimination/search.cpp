#include "linalg/lu/elimination/search.hpp"

#include <cmath>
#include <span>

namespace biyos::linalg::lu
{

namespace
{

struct Scan
{
    Active &active;
    Real u;
    std::optional<Pick> best;
    Offset lines;
};

bool acceptable(Scan &scan, Index position, Real value) noexcept
{
    return scan.active.above_floor(position, value) &&
           std::abs(value) >= scan.u * scan.active.largest(position);
}

bool better(const Scan &scan, Offset cost) noexcept
{
    return !scan.best || cost < scan.best->cost;
}

void scan_column(Scan &scan, Index position) noexcept
{
    const Active &active = scan.active;
    const Offset others = active.columns.length(position) - 1;
    const std::span<const Link> links = active.columns.at<Link>(position);
    const std::span<const Real> values = active.columns.at<Real>(position);
    for (std::size_t k = 0; k < links.size(); ++k)
    {
        const Offset cost = others * (active.rows.length(links[k].index) - 1);
        const Pick pick{.cost = cost, .row = links[k].index, .position = position};
        if (better(scan, cost) && acceptable(scan, position, values[k]))
        {
            scan.best = pick;
        }
    }
}

void scan_row(Scan &scan, Index row) noexcept
{
    const Active &active = scan.active;
    const Offset others = active.rows.length(row) - 1;
    for (const Link link : active.rows.at<Link>(row))
    {
        const Offset cost = others * (active.columns.length(link.index) - 1);
        const Pick pick{.cost = cost, .row = row, .position = link.index};
        if (better(scan, cost) &&
            acceptable(scan, link.index, active.value_at(link.index, link.slot)))
        {
            scan.best = pick;
        }
    }
}

bool settled(const Scan &scan, Offset least) noexcept
{
    return scan.best && scan.best->cost <= least;
}

using Line = void (*)(Scan &, Index);

bool scan_bucket(Scan &scan, const Buckets &bucket, Index count, Offset least, Line line) noexcept
{
    for (Index k = bucket.head(count); k != kNone && !settled(scan, least); k = bucket.next(k))
    {
        line(scan, k);
        ++scan.lines;
    }
    return settled(scan, least);
}

}

std::optional<Pick> search(Elimination &elimination, Real u) noexcept
{
    const Lists &lists = elimination.lists;
    Scan scan{.active = elimination.active, .u = u, .best = std::nullopt, .lines = 0};
    for (Index count = 1; count <= elimination.active.size(); ++count)
    {
        const Offset others = count - 1;
        if (scan_bucket(scan, lists.columns, count, others * others, scan_column) ||
            scan_bucket(scan, lists.rows, count, others * count, scan_row))
        {
            break;
        }
    }
    elimination.scans += scan.lines;
    return scan.best;
}

}
