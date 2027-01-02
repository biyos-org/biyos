#include "core/numbers.hpp"
#include "graphs.hpp"
#include "linalg/quotient/elimination.hpp"
#include "linalg/sparse/pattern.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Offset;
using biyos::linalg::Pattern;
using biyos::linalg::quotient::Elimination;
using biyos::test::Link;
using biyos::test::linked;

using Links = std::vector<Link>;

struct Range
{
    Index first = 0;
    Index last = 0;
};

Range after(Range range, Index size)
{
    return {.first = range.last, .last = range.last + size};
}

Range only(Range range, Index place)
{
    return {.first = range.first + place, .last = range.first + place + 1};
}

void join(Links &links, Range rows, Range columns)
{
    for (Index i = rows.first; i < rows.last; ++i)
    {
        for (Index j = columns.first; j < columns.last; ++j)
        {
            links.push_back({i, j});
        }
    }
}

void fill(Links &links, Range range)
{
    for (Index i = range.first + 1; i < range.last; ++i)
    {
        join(links, {i, i + 1}, {range.first, i});
    }
}

Pattern waiting(Index size)
{
    const Range twins = after({}, size);
    const Range slacks = after(twins, size);
    const Range near = after(slacks, 2 * size + 2);
    const Range far = after(near, 3 * size + 4);
    const Range rows = after(far, size);
    Links links;
    fill(links, near);
    fill(links, far);
    join(links, rows, twins);
    join(links, far, twins);
    for (Index i = 0; i < size; ++i)
    {
        join(links, only(rows, i), only(slacks, i));
        join(links, {near.first, near.first + size + 2 + i}, only(slacks, i));
    }
    return linked(rows.last, links);
}

Pattern turns(Index size, bool braced)
{
    const Range twins = after({}, size);
    const Range slacks = after(twins, size);
    const Range core = after(slacks, 5);
    const Range far = after(core, size + 2);
    const Range last = after(far, 1);
    const Range rows = after(last, size);
    const Range cuts = after(rows, 2 * size);
    Links links;
    fill(links, {core.first, far.last});
    join(links, last, far);
    join(links, far, slacks);
    if (braced)
    {
        join(links, far, twins);
    }
    join(links, rows, twins);
    join(links, cuts, core);
    for (Index i = 0; i < size; ++i)
    {
        join(links, only(rows, i), only(slacks, i));
        join(links, only(cuts, 2 * i), twins);
        join(links, only(cuts, 2 * i + 1), slacks);
    }
    return linked(cuts.last, links);
}

Offset reads_of(const Pattern &graph)
{
    Elimination elimination;
    elimination.prepare(graph.size(), graph.entries());
    std::vector<Index> order(static_cast<std::size_t>(graph.size()));
    elimination.run(graph, order);
    return elimination.reads();
}

}

TEST(ReadTest, Waiting)
{
    EXPECT_LE(reads_of(waiting(40)), 4 * reads_of(waiting(20)));
}

TEST(ReadTest, Turns)
{
    EXPECT_LE(reads_of(turns(40, false)), 4 * reads_of(turns(20, false)));
}

TEST(ReadTest, Braced)
{
    EXPECT_LE(reads_of(turns(60, true)), 4 * reads_of(turns(30, true)));
}
