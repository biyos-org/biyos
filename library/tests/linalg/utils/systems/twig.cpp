#include "twig.hpp"

#include "core/numbers.hpp"
#include "coupling.hpp"
#include "entries.hpp"
#include "linalg/sparse/matrix.hpp"

#include <span>
#include <utility>
#include <vector>

namespace biyos::test
{

namespace
{

constexpr Index kStep = 7;

void add(const Twig &twig, Index start, Index top, Index root, std::vector<Entry> &entries)
{
    const Index strong = twig.columns - twig.weak;
    for (Index j = 0; j < twig.columns; ++j)
    {
        const Index column = start + j;
        entries.push_back({column, column, j < strong ? 4.0 : twig.pivot});
        for (Index i = j + 1; i < twig.columns; ++i)
        {
            entries.push_back({start + i, column, 0.0});
        }
        for (Index k = 0; k < twig.below; ++k)
        {
            const Index row = top + (kStep * start + k) % root;
            entries.push_back({row, column, coupling(row, column)});
        }
    }
}

void fill(Index top, Index root, std::vector<Entry> &entries)
{
    for (Index row = top; row < top + root; ++row)
    {
        entries.push_back({row, row, 8.0 * root});
        for (Index column = top; column < row; ++column)
        {
            entries.push_back({row, column, coupling(row, column)});
        }
    }
}

Index plant(const Grove &grove, Index start, std::vector<Entry> &entries)
{
    Index top = start;
    for (const Twig &twig : grove.twigs)
    {
        top += twig.columns;
    }
    for (const Twig &twig : grove.twigs)
    {
        add(twig, start, top, grove.root, entries);
        start += twig.columns;
    }
    fill(top, grove.root, entries);
    return top + grove.root;
}

}

linalg::Matrix groves(std::span<const Grove> shapes)
{
    std::vector<Entry> entries;
    Index size = 0;
    for (const Grove &grove : shapes)
    {
        size = plant(grove, size, entries);
    }
    return assemble(size, std::move(entries));
}

}
