#include "star.hpp"

#include "core/numbers.hpp"
#include "entries.hpp"
#include "linalg/sparse/matrix.hpp"

#include <span>
#include <utility>
#include <vector>

namespace biyos::test
{

namespace
{

void add(const Star &star, Index start, std::vector<Entry> &entries)
{
    const Index border = start + star.leaves;
    for (Index leaf = start; leaf < border; ++leaf)
    {
        entries.push_back({leaf, leaf, star.pivot});
        for (Index k = 0; k < star.border; ++k)
        {
            entries.push_back({border + k, leaf, 1.0});
        }
    }
    for (Index k = 0; k < star.border; ++k)
    {
        entries.push_back({border + k, border + k, star.corner});
    }
}

}

linalg::Matrix stars(std::span<const Star> shapes)
{
    std::vector<Entry> entries;
    Index size = 0;
    for (const Star &star : shapes)
    {
        add(star, size, entries);
        size += star.leaves + star.border;
    }
    return assemble(size, std::move(entries));
}

}
