#include "linalg/product/absorb.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/product/cells.hpp"
#include "linalg/product/packed.hpp"
#include "linalg/product/product.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

namespace biyos::linalg
{

namespace
{

constexpr Index kTerms = to_index(kPackTerms);
constexpr Index kColumns = kTerms;
constexpr Index kRows = to_index(kPackSide);

struct Range
{
    Index first;
    Index last;

    Index size() const noexcept { return last - first; }
};

struct Group
{
    Range terms;
    Range pivots;
};

Group next_of(std::span<const Index> sizes, const Group &group) noexcept
{
    Group next{.terms = {.first = group.terms.last, .last = group.terms.last},
               .pivots = {.first = group.pivots.last, .last = group.pivots.last}};
    while (to_size(next.pivots.last) < sizes.size())
    {
        const Index size = sizes[to_size(next.pivots.last)];
        if (next.terms.size() + size > kTerms)
        {
            break;
        }
        next.terms.last += size;
        ++next.pivots.last;
    }
    return next;
}

void scale_single(const Factored &source, Index row, Index k, Tile<Real> w) noexcept
{
    const Real pivot = source.d.main[to_size(k)];
    for (Index j = 0; j < w.rows(); ++j)
    {
        w.at(j, 0) = source.l.at(row + j, k) * pivot;
    }
}

void scale_pair(const Factored &source, Index row, Index k, Tile<Real> w) noexcept
{
    const Real first = source.d.main[to_size(k)];
    const Real below = source.d.below[to_size(k)];
    const Real second = source.d.main[to_size(k + 1)];
    for (Index j = 0; j < w.rows(); ++j)
    {
        const Real x = source.l.at(row + j, k);
        const Real y = source.l.at(row + j, k + 1);
        w.at(j, 0) = x * first + y * below;
        w.at(j, 1) = x * below + y * second;
    }
}

void scale(const Factored &source, Index row, const Group &group, Tile<Real> w)
{
    Index k = 0;
    for (Index pivot = group.pivots.first; pivot < group.pivots.last; ++pivot)
    {
        const Index size = source.d.sizes[to_size(pivot)];
        const auto scale_pivot = size == 1 ? scale_single : scale_pair;
        scale_pivot(source, row, group.terms.first + k, w.part(0, k, {w.rows(), size}));
        k += size;
    }
}

void add_run(std::span<const Real> sums, std::span<Real> target) noexcept
{
    for (std::size_t i = 0; i < sums.size(); ++i)
    {
        target[i] += sums[i];
    }
}

void add_at(std::span<const Real> sums,
            std::span<const Index> places,
            std::span<Real> target) noexcept
{
    for (std::size_t i = 0; i < sums.size(); ++i)
    {
        target[to_size(places[i])] += sums[i];
    }
}

void subtract_run(std::span<const Real> l, Real scale, std::span<Real> target) noexcept
{
    for (std::size_t i = 0; i < l.size(); ++i)
    {
        target[i] -= l[i] * scale;
    }
}

void subtract_at(std::span<const Real> l,
                 Real scale,
                 std::span<const Index> places,
                 std::span<Real> target) noexcept
{
    for (std::size_t i = 0; i < l.size(); ++i)
    {
        target[to_size(places[i])] -= l[i] * scale;
    }
}

class Strip
{
  public:
    Strip(const Cells &cells, const Absorption &absorption) noexcept;

    void absorb(const Factored &source);

  private:
    Index place_of(const Factored &source, Index i) const noexcept;
    Index reach(const Factored &source, Index column) const noexcept;
    bool locate(const Factored &source, Range rows) noexcept;
    void absorb_single(const Factored &source, Range columns) noexcept;
    void apply_single(const Factored &source, Range rows, Range columns) noexcept;
    void absorb(const Factored &source, Range columns);
    void sum(const Factored &source, Range rows, Range columns, Range terms);
    void add(const Factored &source, Range rows, Range columns) noexcept;

    const Cells &cells_;
    const Absorption &absorption_;
    std::array<Real, kPackTerms * kPackTerms> w_;
    std::array<Real, kPackSide * kPackTerms> sums_;
    std::array<Index, kPackSide> places_;
};

Strip::Strip(const Cells &cells, const Absorption &absorption) noexcept
    : cells_(cells), absorption_(absorption)
{
}

Index Strip::place_of(const Factored &source, Index i) const noexcept
{
    return absorption_.places[to_size(source.rows[to_size(i)])];
}

Index Strip::reach(const Factored &source, Index column) const noexcept
{
    const auto place = [this](Index row) { return absorption_.places[to_size(row)]; };
    const auto found = std::ranges::lower_bound(source.rows, column, {}, place);
    return static_cast<Index>(found - source.rows.begin());
}

bool Strip::locate(const Factored &source, Range rows) noexcept
{
    const std::size_t height = to_size(rows.size());
    for (std::size_t i = 0; i < height; ++i)
    {
        places_[i] = place_of(source, rows.first + to_index(i));
    }
    return places_[height - 1] - places_[0] == rows.size() - 1;
}

void Strip::absorb(const Factored &source)
{
    const Index last = reach(source, absorption_.last);
    for (Index j = reach(source, absorption_.first); j < last; j += kColumns)
    {
        absorb(source, {.first = j, .last = (std::min)(j + kColumns, last)});
    }
}

void Strip::absorb_single(const Factored &source, Range columns) noexcept
{
    const Index height = source.l.rows();
    for (Index i = columns.first; i < height; i += kRows)
    {
        apply_single(source, {.first = i, .last = (std::min)(i + kRows, height)}, columns);
    }
}

void Strip::apply_single(const Factored &source, Range rows, Range columns) noexcept
{
    const bool run = locate(source, rows);
    const std::span<const Real> l = source.l.column(0);
    const Real pivot = source.d.main[0];
    for (Index j = columns.first; j < columns.last; ++j)
    {
        const std::size_t first = to_size((std::max)(j, rows.first));
        const auto places = std::span(places_).subspan(first - to_size(rows.first));
        const auto below = l.subspan(first, to_size(rows.last) - first);
        const Real scale = l[to_size(j)] * pivot;
        const auto target = absorption_.target.column(place_of(source, j));
        if (run)
        {
            subtract_run(below, scale, target.subspan(to_size(places.front())));
        }
        else
        {
            subtract_at(below, scale, places, target);
        }
    }
}

void Strip::absorb(const Factored &source, Range columns)
{
    if (source.l.columns() == 1)
    {
        absorb_single(source, columns);
        return;
    }
    const Index height = source.l.rows();
    Group group{};
    while (group.terms.last < source.l.columns())
    {
        group = next_of(source.d.sizes, group);
        const Shape shape{.rows = columns.size(), .columns = group.terms.size()};
        scale(source, columns.first, group, Tile<Real>(w_, shape, shape.rows));
        for (Index i = columns.first; i < height; i += kRows)
        {
            const Range rows{.first = i, .last = (std::min)(i + kRows, height)};
            sum(source, rows, columns, group.terms);
            add(source, rows, columns);
        }
    }
}

void Strip::sum(const Factored &source, Range rows, Range columns, Range terms)
{
    const Shape shape{.rows = rows.size(), .columns = columns.size()};
    const Shape scaled{.rows = columns.size(), .columns = terms.size()};
    std::fill_n(sums_.begin(), area_of(shape), 0.0);
    subtract(cells_,
             {.target = Tile<Real>(sums_, shape, shape.rows),
              .l = source.l.part(rows.first, terms.first, {rows.size(), terms.size()}),
              .w = Tile<const Real>(w_, scaled, scaled.rows),
              .lower = rows.first == columns.first});
}

void Strip::add(const Factored &source, Range rows, Range columns) noexcept
{
    const std::size_t height = to_size(rows.size());
    const bool run = locate(source, rows);
    for (Index j = 0; j < columns.size(); ++j)
    {
        const std::size_t first = rows.first == columns.first ? to_size(j) : 0;
        const std::size_t size = height - first;
        const auto sums = std::span(sums_).subspan(to_size(j) * height + first, size);
        const auto places = std::span(places_).subspan(first, size);
        const auto target = absorption_.target.column(place_of(source, columns.first + j));
        if (run)
        {
            add_run(sums, target.subspan(to_size(places.front())));
        }
        else
        {
            add_at(sums, places, target);
        }
    }
}

}

void absorb(const Cells &cells, const Absorption &absorption)
{
    Strip strip(cells, absorption);
    for (const Factored &source : absorption.sources)
    {
        strip.absorb(source);
    }
}

}
