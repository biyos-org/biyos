#include "linalg/pivot/threshold.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/larger.hpp"
#include "core/numeric/tolerances.hpp"
#include "linalg/dense/interchange.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/front/step.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/pivot/pivot.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <numeric>
#include <span>
#include <utility>
#include <vector>

namespace biyos::linalg
{

namespace
{

constexpr Index kNone = -1;

enum class Pivot
{
    None,
    Zero,
    One,
    Two,
};

struct Choice
{
    Pivot pivot;
    Index column;
    Index partner;
};

struct Pair
{
    Real first;
    Real second;
    Real below;
};

struct Test
{
    Real u;
    std::span<const Real> floors;
};

struct Order
{
    std::span<Index> permutation;
    std::span<Real> floors;
};

Real entry(Tile<const Real> a, Index i, Index j) noexcept
{
    return i >= j ? a.at(i, j) : a.at(j, i);
}

Real largest_off(Tile<const Real> a, Index k, Index c, Index skip) noexcept
{
    Real best = 0.0;
    for (Index m = k; m < a.rows(); ++m)
    {
        if (m != c && m != skip)
        {
            best = larger(best, std::abs(entry(a, c, m)));
        }
    }
    return best;
}

Index partner_of(Tile<const Real> a, Index k, Index p, Index c) noexcept
{
    Index partner = kNone;
    Real best = 0.0;
    for (Index m = k; m < p; ++m)
    {
        const Real size = std::abs(entry(a, c, m));
        if (m != c && size > best)
        {
            partner = m;
            best = size;
        }
    }
    return partner;
}

bool dominated(Real a, Real d, Real b) noexcept
{
    return std::abs(b) >= std::abs(a) && std::abs(b) >= std::abs(d);
}

bool limited(Real largest, Real pivot, Real u) noexcept
{
    return u * largest < pivot && std::isfinite(largest / pivot);
}

bool bounded(const Pair &pair, Real column, Real row, Real u, Real floor) noexcept
{
    const Real determinant = std::abs(pair.first * pair.second - 1.0) * std::abs(pair.below);
    const Real first = std::abs(pair.first) * column + row;
    const Real second = column + std::abs(pair.second) * row;
    return determinant > floor && limited(first, determinant, u) && limited(second, determinant, u);
}

bool accepts_pair(Tile<const Real> a, Index k, Index c, Index r, const Test &test)
{
    const Real diagonal = a.at(c, c);
    const Real other = a.at(r, r);
    const Real below = entry(a, r, c);
    if (!dominated(diagonal, other, below))
    {
        return false;
    }
    const Pair pair{.first = other / below, .second = diagonal / below, .below = below};
    const Real floor = (std::max)(test.floors[to_size(c)], test.floors[to_size(r)]);
    return bounded(pair, largest_off(a, k, c, r), largest_off(a, k, r, c), test.u, floor);
}

Choice tried(Tile<const Real> a, Index k, Index p, Index c, const Test &test)
{
    const Real diagonal = std::abs(a.at(c, c));
    const Real largest = largest_off(a, k, c, c);
    const Real top = larger(largest, diagonal);
    if (!std::isfinite(top))
    {
        return {.pivot = Pivot::None, .column = c, .partner = kNone};
    }
    const Real floor = test.floors[to_size(c)];
    if (top <= floor)
    {
        return {.pivot = Pivot::Zero, .column = c, .partner = kNone};
    }
    if (diagonal > floor && limited(largest, diagonal, test.u))
    {
        return {.pivot = Pivot::One, .column = c, .partner = kNone};
    }
    const Index r = partner_of(a, k, p, c);
    if (r != kNone && accepts_pair(a, k, c, r, test))
    {
        return {.pivot = Pivot::Two, .column = c, .partner = r};
    }
    return {.pivot = Pivot::None, .column = c, .partner = kNone};
}

Choice chosen(Tile<const Real> a, Index k, Index p, const Test &test)
{
    for (Index c = k; c < p; ++c)
    {
        const Choice choice = tried(a, k, p, c, test);
        if (choice.pivot != Pivot::None)
        {
            return choice;
        }
    }
    return {.pivot = Pivot::None, .column = kNone, .partner = kNone};
}

Index size_of(Pivot pivot) noexcept
{
    return pivot == Pivot::Two ? 2 : 1;
}

void count(Counts &counts, Pivot pivot, Real d) noexcept
{
    switch (pivot)
    {
    case Pivot::None:
        return;
    case Pivot::Zero:
        ++counts.zero;
        return;
    case Pivot::One:
        ++(std::signbit(d) ? counts.negative : counts.positive);
        return;
    case Pivot::Two:
        ++counts.positive;
        ++counts.negative;
        ++counts.pairs;
        return;
    }
}

void clear(Tile<Real> a, Index k)
{
    for (Index i = k; i < a.rows(); ++i)
    {
        a.at(i, k) = 0.0;
    }
}

void swap_at(const Order &order, Index i, Index j)
{
    std::swap(order.permutation[to_size(i)], order.permutation[to_size(j)]);
    std::swap(order.floors[to_size(i)], order.floors[to_size(j)]);
}

void place(Tile<Real> a, const Order &order, Index k, const Choice &choice)
{
    interchange(a, k, choice.column);
    swap_at(order, k, choice.column);
    if (choice.pivot == Pivot::Two)
    {
        const Index r = choice.partner == k ? choice.column : choice.partner;
        interchange(a, k + 1, r);
        swap_at(order, k + 1, r);
    }
}

Real reference_at(std::span<const Real> references, std::size_t q) noexcept
{
    return references.empty() ? 1.0 : references[q];
}

void start(const Order &order, std::span<const Real> references, Real small)
{
    std::iota(order.permutation.begin(), order.permutation.end(), Index{0});
    for (std::size_t q = 0; q < order.floors.size(); ++q)
    {
        order.floors[q] = Tolerances::pivot_floor(small, reference_at(references, q));
    }
}

}

Pivoting::Capabilities Threshold::capabilities() const noexcept
{
    return {.delays = true, .perturbs = false, .certified = true};
}

std::unique_ptr<Pivoting> Threshold::fresh() const
{
    return std::make_unique<Threshold>();
}

void Threshold::prepare(Index largest)
{
    permutation_.assign(to_size(largest), 0);
    floors_.assign(to_size(largest), 0.0);
    main_.assign(to_size(largest), 0.0);
    below_.assign(to_size(largest), 0.0);
    sizes_.assign(to_size(largest), 0);
    panel_.assign(2 * to_size(largest), 0.0);
}

Elimination Threshold::do_eliminate(Kernel &kernel, Front front, Signs, const Settings &settings)
{
    const Tile<Real> a = front.values;
    if (to_size(a.rows()) > main_.size())
    {
        throw Error(ErrorKind::Internal, "threshold pivoting", "was not prepared for the front");
    }
    const Order order{.permutation = std::span(permutation_).first(to_size(front.summed)),
                      .floors = std::span(floors_).first(to_size(front.summed))};
    start(order, front.references, settings.small);
    const Test test{.u = settings.u, .floors = order.floors};
    Counts counts{};
    Index k = 0;
    Index pivots = 0;
    while (k < front.summed)
    {
        const Choice choice = chosen(a, k, front.summed, test);
        if (choice.pivot == Pivot::None)
        {
            break;
        }
        place(a, order, k, choice);
        const Index size = size_of(choice.pivot);
        if (choice.pivot == Pivot::Zero)
        {
            zero_at(a, k, pivots);
        }
        else
        {
            const Diagonal d = pivot_at(a, k, size, pivots);
            apply_pivot(kernel, a, k, d, {panel_, {a.rows(), 2}, a.rows()});
        }
        count(counts, choice.pivot, main_[to_size(k)]);
        k += size;
        ++pivots;
    }
    counts.nonfinite = nonfinite_of(a, k, front.summed);
    return result(front.summed, k, pivots, counts);
}

void Threshold::zero_at(Tile<Real> a, Index k, Index pivots)
{
    sizes_[to_size(pivots)] = 1;
    main_[to_size(k)] = 0.0;
    below_[to_size(k)] = 0.0;
    clear(a, k);
}

Diagonal Threshold::pivot_at(Tile<Real> a, Index k, Index size, Index pivots)
{
    sizes_[to_size(pivots)] = size;
    main_[to_size(k)] = a.at(k, k);
    below_[to_size(k)] = 0.0;
    if (size == 2)
    {
        main_[to_size(k + 1)] = a.at(k + 1, k + 1);
        below_[to_size(k)] = a.at(k + 1, k);
        below_[to_size(k + 1)] = 0.0;
        a.at(k + 1, k) = 0.0;
    }
    return {
        .main = std::span<const Real>(main_).subspan(to_size(k), to_size(size)),
        .below = std::span<const Real>(below_).subspan(to_size(k), to_size(size)),
        .sizes = std::span<const Index>(sizes_).subspan(to_size(pivots), 1),
    };
}

Elimination Threshold::result(Index summed, Index count, Index pivots, const Counts &counts) const
{
    return {
        .count = count,
        .permutation = std::span<const Index>(permutation_).first(to_size(summed)),
        .d =
            {
                .main = std::span<const Real>(main_).first(to_size(count)),
                .below = std::span<const Real>(below_).first(to_size(count)),
                .sizes = std::span<const Index>(sizes_).first(to_size(pivots)),
            },
        .counts = counts,
    };
}

}
