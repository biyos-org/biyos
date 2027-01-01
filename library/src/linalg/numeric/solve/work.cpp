#include "linalg/numeric/solve/work.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/numeric/solve/cut.hpp"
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

using symbolic::kRoot;
using symbolic::Node;

Index front_of(std::span<const Node> nodes, Index node) noexcept
{
    return nodes[to_size(node)].front;
}

Index front_of(const Store &store, Index node) noexcept
{
    return store.panel(node).front;
}

template <typename Fronts>
Extent placed(const Fronts &fronts, const Cut &cut, std::vector<Offset> &starts)
{
    Extent extent{.front = 0, .held = 0};
    starts.assign(1, 0);
    for (Index part = 0; part < cut.parts(); ++part)
    {
        for (const Index node : cut.nodes(part))
        {
            extent.front = (std::max)(extent.front, front_of(fronts, node));
        }
        const Index above = cut.above(part);
        extent.held += above == kRoot ? 0 : front_of(fronts, above);
        starts.push_back(extent.held);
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

Tile<Real> tile_in(std::vector<Real> &items, Offset at, Shape shape, const char *what)
{
    const Offset length = Offset{shape.rows} * shape.columns;
    if (to_size(at + length) > items.size())
    {
        throw Error(ErrorKind::Internal,
                    "solve workspace",
                    std::string(what) + " past the capacity");
    }
    return {std::span(items).subspan(to_size(at), to_size(length)),
            shape,
            (std::max)(shape.rows, Index{1})};
}

}

Extent Work::place(std::span<const Node> nodes, const Cut &cut)
{
    return placed(nodes, cut, starts_);
}

Extent Work::place(const Store &store, const Cut &cut)
{
    return placed(store, cut, starts_);
}

void Work::reserve(Index size, const Extent &extent, Index width)
{
    size_ = size;
    sums_.assign(to_size(size) * to_size(width), 0.0);
    front_.assign(to_size(extent.front) * to_size(width), 0.0);
    held_.assign(to_size(extent.held) * to_size(width), 0.0);
}

bool Work::grow(const Extent &extent, Index width)
{
    const bool sums = widen(sums_, to_size(size_) * to_size(width));
    const bool front = widen(front_, to_size(extent.front) * to_size(width));
    const bool held = widen(held_, to_size(extent.held) * to_size(width));
    return sums || front || held;
}

Tile<Real> Work::sums(Index width)
{
    return tile_in(sums_, 0, {size_, width}, "sums are");
}

Tile<Real> Work::front(Index rows, Index width)
{
    return tile_in(front_, 0, {rows, width}, "front is");
}

Tile<Real> Work::held(Index part, Index width)
{
    const Offset start = starts_[to_size(part)];
    const Offset rows = starts_[to_size(part) + 1] - start;
    return tile_in(held_, start * width, {static_cast<Index>(rows), width}, "held sums are");
}

}
