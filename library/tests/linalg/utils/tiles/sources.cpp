#include "tiles/sources.hpp"

#include "core/numbers.hpp"
#include "draws.hpp"
#include "linalg/product/absorb.hpp"
#include "tiles/tiles.hpp"

#include <algorithm>
#include <iterator>
#include <numeric>
#include <vector>

namespace biyos::test
{

namespace
{

constexpr Index kSizes[] = {1, 2, 1, 1, 2, 2, 1};

}

linalg::Factored Source::view() const
{
    return {.l = inside(l), .d = pivots.view(), .rows = rows};
}

Source source_of(Engine &engine, const std::vector<Index> &sizes, const std::vector<Index> &rows)
{
    return {.l = drawn(engine, {to_index(rows.size()), order_of(sizes)}),
            .pivots = pivots_of(engine, sizes),
            .rows = rows};
}

std::vector<linalg::Factored> views_of(const std::vector<Source> &sources)
{
    std::vector<linalg::Factored> views;
    for (const Source &source : sources)
    {
        views.push_back(source.view());
    }
    return views;
}

std::vector<Index> run_of(Index first, Index size)
{
    std::vector<Index> rows(to_size(size));
    std::iota(rows.begin(), rows.end(), first);
    return rows;
}

std::vector<Index> scattered(Engine &engine, Index size, Index bound)
{
    std::vector<Index> rows = shuffled(engine, bound);
    rows.resize(to_size(size));
    std::ranges::sort(rows);
    return rows;
}

std::vector<Index> mixed(Index pivots)
{
    std::vector<Index> sizes;
    for (Index k = 0; k < pivots; ++k)
    {
        sizes.push_back(kSizes[to_size(k) % std::size(kSizes)]);
    }
    return sizes;
}

}
