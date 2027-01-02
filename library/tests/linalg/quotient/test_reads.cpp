#include "core/numbers.hpp"
#include "graphs.hpp"
#include "linalg/quotient/elimination.hpp"
#include "linalg/sparse/pattern.hpp"

#include <gtest/gtest.h>

#include <bit>
#include <cstddef>
#include <cstdint>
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

enum class Twins : std::uint8_t
{
    Free,
    Braced,
};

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

Pattern turns(Index size, Twins kind)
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
    if (kind == Twins::Braced)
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

Index bits_of(Index number)
{
    return static_cast<Index>(std::bit_width(static_cast<std::uint32_t>(number)));
}

Pattern hidden(Index size)
{
    const Index bits = bits_of(size);
    const Range twins = after({}, size);
    const Range signs = after(twins, bits);
    const Range shared = after(signs, bits + 2);
    const Range cover = after(shared, 2 * size + bits + 10);
    const Range ends = after(cover, size);
    const Range braces = after(ends, 2 * size + bits + 8);
    const Range first = after(braces, 1);
    const Range rows = after(first, size);
    Links links;
    fill(links, cover);
    fill(links, braces);
    join(links, cover, {twins.first, shared.last});
    join(links, first, {twins.first, signs.last});
    join(links, rows, twins);
    join(links, rows, shared);
    for (Index i = 0; i < size; ++i)
    {
        join(links, only(rows, i), only(ends, i));
        join(links, {braces.first, braces.first + size + bits + 7 + i}, only(ends, i));
        for (Index bit = 0; bit < bits; ++bit)
        {
            if (((i + 1) >> bit) % 2 == 1)
            {
                join(links, only(signs, bit), only(twins, i));
            }
        }
    }
    return linked(rows.last, links);
}

Pattern veiled(Index size)
{
    const Range rows = after({}, size / 2);
    const Range cuts = after(rows, size);
    const Range twins = after(cuts, size);
    const Range core = after(twins, size + 2);
    const Range braces = after(core, 12);
    const Range far = after(braces, 2 * size);
    const Range slacks = after(far, size / 2);
    Links links;
    join(links, rows, twins);
    join(links, cuts, core);
    join(links, {core.first, braces.last}, twins);
    join(links, far, core);
    join(links, slacks, {core.first, far.last});
    for (Index i = 0; i < size / 2; ++i)
    {
        join(links, only(rows, i), only(slacks, i));
    }
    for (Index i = 0; i < size; ++i)
    {
        join(links, only(cuts, i), only(twins, i));
    }
    return linked(20 * size, links);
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
    EXPECT_LE(reads_of(turns(40, Twins::Free)), 4 * reads_of(turns(20, Twins::Free)));
}

TEST(ReadTest, Braced)
{
    EXPECT_LE(reads_of(turns(60, Twins::Braced)), 4 * reads_of(turns(30, Twins::Braced)));
}

TEST(ReadTest, Hidden)
{
    EXPECT_LE(reads_of(hidden(60)), 4 * reads_of(hidden(30)));
}

TEST(ReadTest, Veiled)
{
    EXPECT_LE(reads_of(veiled(60)), 4 * reads_of(veiled(30)));
}
