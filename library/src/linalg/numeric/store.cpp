#include "linalg/numeric/store.hpp"

#include "core/env/error.hpp"
#include "core/memory/renew.hpp"
#include "core/numbers.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/pivot/pivot.hpp"

#include <algorithm>
#include <cstddef>
#include <span>

namespace biyos::linalg::numeric
{

namespace
{

void check_room(Offset stop, Offset capacity, const char *what)
{
    if (stop > capacity)
    {
        throw Error(ErrorKind::Internal, "factor store", std::string(what) + " past the capacity");
    }
}

Offset length_of(const Panel &panel) noexcept
{
    return Offset{panel.front} * panel.count;
}

}

void Store::Pivots::reserve(Index size)
{
    main.assign(to_size(size), 0.0);
    below.assign(to_size(size), 0.0);
    sizes.assign(to_size(size), 0);
    order.assign(to_size(size), 0);
}

void Store::reserve(std::span<const Shelf> shelves, Index size, Index nodes)
{
    panels_.assign(to_size(nodes), Panel{});
    regions_.clear();
    Cursor start{};
    Offset scratch = 0;
    for (const Shelf &shelf : shelves)
    {
        start.position = shelf.base;
        start.pivots = shelf.base;
        regions_.push_back({.start = start, .at = start, .room = shelf.room, .scratch = scratch});
        start.values += shelf.room.values;
        start.rows += shelf.room.rows;
        scratch += shelf.room.front;
    }
    renew(rows_, to_size(start.rows));
    renew(values_, to_size(start.values));
    permuted_.assign(to_size(scratch), 0);
    final_.reserve(size);
    side_.reserve(shelves.size() > 1 ? size : 0);
}

void Store::clear(Index shelf) noexcept
{
    Region &region = regions_[to_size(shelf)];
    region.at = region.start;
}

Usage Store::usage(Index shelf) const noexcept
{
    const Region &region = regions_[to_size(shelf)];
    return {.values = region.at.values - region.start.values,
            .rows = region.at.rows - region.start.rows};
}

Index Store::position() const noexcept
{
    return regions_.back().at.position;
}

Index Store::nodes() const noexcept
{
    return to_index(panels_.size());
}

std::span<Index> Store::open(Index shelf, Index node, Index front, Index summed)
{
    Region &region = regions_[to_size(shelf)];
    check_room(region.at.rows + front, region.start.rows + region.room.rows, "rows are");
    panels_[to_size(node)] = {.values = region.at.values,
                              .rows = region.at.rows,
                              .front = front,
                              .summed = summed,
                              .count = 0,
                              .position = region.at.position,
                              .pivot = region.at.pivots,
                              .pivots = 0,
                              .shelf = shelf};
    region.at.rows += front;
    return std::span(rows_).subspan(to_size(region.at.rows - front), to_size(front));
}

void Store::keep(Index node, const Elimination &elimination, Tile<const Real> front)
{
    Panel &panel = panels_[to_size(node)];
    panel.count = elimination.count;
    permute(panel, elimination.permutation);
    copy(panel, front);
    place(panel, elimination.d);
}

void Store::join(Index shelf, std::span<const Index> nodes)
{
    const Region &task = regions_[to_size(shelf)];
    Cursor &top = regions_.back().at;
    const Index count = task.at.position - task.start.position;
    const Index pivots = task.at.pivots - task.start.pivots;
    const Index from = task.start.position;
    std::copy_n(side_.main.begin() + from, count, final_.main.begin() + top.position);
    std::copy_n(side_.below.begin() + from, count, final_.below.begin() + top.position);
    std::copy_n(side_.order.begin() + from, count, final_.order.begin() + top.position);
    std::copy_n(side_.sizes.begin() + from, pivots, final_.sizes.begin() + top.pivots);
    for (const Index node : nodes)
    {
        Panel &panel = panels_[to_size(node)];
        panel.position += top.position - from;
        panel.pivot += top.pivots - task.start.pivots;
        panel.shelf = to_index(regions_.size()) - 1;
    }
    top.position += count;
    top.pivots += pivots;
}

const Panel &Store::panel(Index node) const noexcept
{
    return panels_[to_size(node)];
}

std::span<const Index> Store::rows(Index node) const noexcept
{
    const Panel &panel = panels_[to_size(node)];
    return std::span<const Index>(rows_).subspan(to_size(panel.rows), to_size(panel.front));
}

Tile<const Real> Store::factor(Index node) const
{
    const Panel &panel = panels_[to_size(node)];
    const Offset length = length_of(panel);
    return {std::span<const Real>(values_).subspan(to_size(panel.values), to_size(length)),
            {panel.front, panel.count},
            (std::max)(panel.front, Index{1})};
}

Diagonal Store::diagonal(Index node) const noexcept
{
    const Panel &panel = panels_[to_size(node)];
    const Pivots &pivots = joined(panel) ? final_ : side_;
    const std::size_t start = to_size(panel.position);
    const std::size_t count = to_size(panel.count);
    return {.main = std::span<const Real>(pivots.main).subspan(start, count),
            .below = std::span<const Real>(pivots.below).subspan(start, count),
            .sizes = std::span<const Index>(pivots.sizes)
                         .subspan(to_size(panel.pivot), to_size(panel.pivots))};
}

Diagonal Store::diagonal() const noexcept
{
    const Cursor &top = regions_.back().at;
    return {.main = std::span<const Real>(final_.main).first(to_size(top.position)),
            .below = std::span<const Real>(final_.below).first(to_size(top.position)),
            .sizes = std::span<const Index>(final_.sizes).first(to_size(top.pivots))};
}

std::span<const Index> Store::order() const noexcept
{
    return std::span<const Index>(final_.order).first(to_size(position()));
}

bool Store::joined(const Panel &panel) const noexcept
{
    return to_size(panel.shelf) + 1 == regions_.size();
}

void Store::permute(Panel &panel, std::span<const Index> permutation)
{
    const std::span<Index> rows = std::span(rows_).subspan(to_size(panel.rows), permutation.size());
    const std::span<Index> permuted =
        std::span(permuted_).subspan(to_size(regions_[to_size(panel.shelf)].scratch),
                                     permutation.size());
    for (std::size_t k = 0; k < permutation.size(); ++k)
    {
        permuted[k] = rows[to_size(permutation[k])];
    }
    std::ranges::copy(permuted, rows.begin());
}

void Store::copy(Panel &panel, Tile<const Real> front)
{
    Region &region = regions_[to_size(panel.shelf)];
    const Offset length = length_of(panel);
    check_room(region.at.values + length, region.start.values + region.room.values, "values are");
    panel.values = region.at.values;
    Real *const start = values_.data() + region.at.values;
    for (Index j = 0; j < panel.count; ++j)
    {
        std::ranges::copy(front.column(j), start + Offset{j} * panel.front);
    }
    region.at.values += length;
}

void Store::place(Panel &panel, const Diagonal &d)
{
    Cursor &at = regions_[to_size(panel.shelf)].at;
    Pivots &pivots = joined(panel) ? final_ : side_;
    panel.pivots = to_index(d.sizes.size());
    std::ranges::copy(d.main, pivots.main.begin() + panel.position);
    std::ranges::copy(d.below, pivots.below.begin() + panel.position);
    std::ranges::copy(d.sizes, pivots.sizes.begin() + at.pivots);
    std::copy_n(rows_.begin() + panel.rows, panel.count, pivots.order.begin() + panel.position);
    at.position += panel.count;
    at.pivots += panel.pivots;
}

}
