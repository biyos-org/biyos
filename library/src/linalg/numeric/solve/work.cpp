#include "linalg/numeric/solve/work.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace biyos::linalg::numeric
{

namespace
{

struct Size
{
    Index front;
    Index contribution;
};

Size analysed(const symbolic::Node &node) noexcept
{
    return {.front = node.front, .contribution = node.contribution()};
}

Size factored(const Panel &panel) noexcept
{
    return {.front = panel.front, .contribution = panel.contribution()};
}

template <typename Sizes> Extent extent_over(const symbolic::Children &children, Sizes sizes)
{
    Extent extent{.front = 0, .held = 0};
    Offset top = 0;
    for (Index node = 0; node < children.size(); ++node)
    {
        for (const Index child : children.of(node))
        {
            top -= sizes(child).contribution;
        }
        const Size size = sizes(node);
        top += size.contribution;
        extent.front = (std::max)(extent.front, size.front);
        extent.held = (std::max)(extent.held, top);
    }
    return extent;
}

template <typename T> bool widen(std::vector<T> &items, std::size_t size)
{
    if (size <= items.size())
    {
        return false;
    }
    items.resize(size);
    return true;
}

template <typename T> std::span<T> first_of(std::vector<T> &items, Offset length, const char *what)
{
    if (to_size(length) > items.size())
    {
        throw Error(ErrorKind::Internal,
                    "solve workspace",
                    std::string(what) + " past the capacity");
    }
    return std::span(items).first(to_size(length));
}

Index stride_of(Index rows) noexcept
{
    return (std::max)(rows, Index{1});
}

}

Extent extent_of(std::span<const symbolic::Node> nodes, const symbolic::Children &children)
{
    const auto sizes = [&](Index node) { return analysed(nodes[to_size(node)]); };
    return extent_over(children, sizes);
}

Extent extent_of(const Store &store, const symbolic::Children &children)
{
    const auto sizes = [&](Index node) { return factored(store.panel(node)); };
    return extent_over(children, sizes);
}

void Work::reserve(Index size, const Extent &extent, Index width)
{
    front_.assign(to_size(extent.front) * to_size(width), 0.0);
    held_.assign(to_size(extent.held) * to_size(width), 0.0);
    map_.assign(to_size(extent.front), 0);
    position_.assign(to_size(size), 0);
}

bool Work::grow(const Extent &extent, Index width)
{
    const bool front = widen(front_, to_size(extent.front) * to_size(width));
    const bool held = widen(held_, to_size(extent.held) * to_size(width));
    const bool map = widen(map_, to_size(extent.front));
    return front || held || map;
}

Tile<Real> Work::front(Index rows, Index width)
{
    const std::span<Real> values = first_of(front_, Offset{rows} * width, "front is");
    std::ranges::fill(values, 0.0);
    return {values, {rows, width}, stride_of(rows)};
}

Tile<Real> Work::held(Offset at, Index rows, Index width)
{
    const std::span<Real> values = first_of(held_, at + Offset{rows} * width, "held are");
    return {values.subspan(to_size(at)), {rows, width}, stride_of(rows)};
}

std::span<Index> Work::map(Index size)
{
    return first_of(map_, size, "map is");
}

std::span<Index> Work::position() noexcept
{
    return position_;
}

}
