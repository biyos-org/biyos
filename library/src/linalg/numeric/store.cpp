#include "linalg/numeric/store.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/pivot/pivot.hpp"

#include <algorithm>
#include <cstddef>
#include <span>

namespace biyos::linalg::numeric
{

namespace
{

void check_room(Offset stop, std::size_t capacity, const char *what)
{
    if (to_size(stop) > capacity)
    {
        throw Error(ErrorKind::Internal, "factor store", std::string(what) + " past the capacity");
    }
}

Offset length_of(const Panel &panel) noexcept
{
    return Offset{panel.front} * panel.count;
}

}

void Store::reserve(const Room &room, Index size, Index nodes)
{
    panels_.assign(to_size(nodes), Panel{});
    rows_.assign(to_size(room.rows), 0);
    values_.assign(to_size(room.values), 0.0);
    main_.assign(to_size(size), 0.0);
    below_.assign(to_size(size), 0.0);
    sizes_.assign(to_size(size), 0);
    order_.assign(to_size(size), 0);
    permuted_.assign(to_size(room.front), 0);
    clear();
}

void Store::clear() noexcept
{
    used_values_ = 0;
    used_rows_ = 0;
    position_ = 0;
    pivots_ = 0;
}

Offset Store::values() const noexcept
{
    return used_values_;
}

Offset Store::rows() const noexcept
{
    return used_rows_;
}

Index Store::position() const noexcept
{
    return position_;
}

Index Store::nodes() const noexcept
{
    return to_index(panels_.size());
}

std::span<Index> Store::open(Index node, Index front, Index summed)
{
    check_room(used_rows_ + front, rows_.size(), "rows are");
    panels_[to_size(node)] = {.values = used_values_,
                              .rows = used_rows_,
                              .front = front,
                              .summed = summed,
                              .count = 0,
                              .position = position_};
    used_rows_ += front;
    return std::span(rows_).subspan(to_size(used_rows_ - front), to_size(front));
}

void Store::keep(Index node, const Elimination &elimination, Tile<const Real> front)
{
    Panel &panel = panels_[to_size(node)];
    panel.count = elimination.count;
    permute(panel, elimination.permutation);
    copy(panel, front);
    place(panel, elimination.d);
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

Diagonal Store::diagonal() const noexcept
{
    return {.main = std::span<const Real>(main_).first(to_size(position_)),
            .below = std::span<const Real>(below_).first(to_size(position_)),
            .sizes = std::span<const Index>(sizes_).first(to_size(pivots_))};
}

std::span<const Index> Store::order() const noexcept
{
    return std::span<const Index>(order_).first(to_size(position_));
}

void Store::permute(Panel &panel, std::span<const Index> permutation)
{
    const std::span<Index> rows = std::span(rows_).subspan(to_size(panel.rows), permutation.size());
    for (std::size_t k = 0; k < permutation.size(); ++k)
    {
        permuted_[k] = rows[to_size(permutation[k])];
    }
    std::copy_n(permuted_.begin(), permutation.size(), rows.begin());
}

void Store::copy(Panel &panel, Tile<const Real> front)
{
    const Offset length = length_of(panel);
    check_room(used_values_ + length, values_.size(), "values are");
    panel.values = used_values_;
    Real *const start = values_.data() + used_values_;
    for (Index j = 0; j < panel.count; ++j)
    {
        std::ranges::copy(front.column(j), start + Offset{j} * panel.front);
    }
    used_values_ += length;
}

void Store::place(const Panel &panel, const Diagonal &d)
{
    std::ranges::copy(d.main, main_.begin() + panel.position);
    std::ranges::copy(d.below, below_.begin() + panel.position);
    std::ranges::copy(d.sizes, sizes_.begin() + pivots_);
    std::copy_n(rows_.begin() + panel.rows, panel.count, order_.begin() + panel.position);
    position_ += panel.count;
    pivots_ += static_cast<Index>(d.sizes.size());
}

}
