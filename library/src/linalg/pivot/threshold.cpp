#include "linalg/pivot/threshold.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/larger.hpp"
#include "core/numeric/tolerances.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/front/step.hpp"
#include "linalg/front/turns.hpp"
#include "linalg/front/window.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/vector/norm.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <span>
#include <vector>

namespace biyos::linalg
{

namespace
{

constexpr Index kNone = Turns::kNone;

enum class Pivot
{
    None,
    Zero,
    One,
    Two,
};

enum class Grade
{
    Refused,
    Weak,
    Strict,
};

struct Choice
{
    Pivot pivot;
    Index column;
    Index partner;
    Grade grade = Grade::Refused;
    Real growth = 0.0;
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
    Real weak;
    std::span<const Real> floors;
    std::span<const Index> permutation;

    Real floor(Index c) const noexcept { return floors[to_size(permutation[to_size(c)])]; }
};

Real entry(Tile<const Real> a, Index i, Index j) noexcept
{
    return i >= j ? a.at(i, j) : a.at(j, i);
}

Real largest_between(Tile<const Real> a, Index c, Index from, Index to) noexcept
{
    Real best = 0.0;
    for (Index m = from; m < (std::min)(to, c); ++m)
    {
        best = larger(best, std::abs(a.at(c, m)));
    }
    const Index below = (std::max)(from, c + 1);
    if (below >= to)
    {
        return best;
    }
    return larger(best, infinity_norm(a.column(c).subspan(to_size(below), to_size(to - below))));
}

Real largest_off(Tile<const Real> a, Index k, Index c, Index skip) noexcept
{
    return larger(largest_between(a, c, k, skip), largest_between(a, c, skip + 1, a.rows()));
}

Index partner_of(Tile<const Real> a, Index k, Index c, std::span<const Index> permutation) noexcept
{
    const Index summed = to_index(permutation.size());
    Index partner = kNone;
    Index least = kNone;
    Real best = 0.0;
    for (Index m = k; m < summed; ++m)
    {
        const Real size = std::abs(entry(a, c, m));
        const Index column = permutation[to_size(m)];
        const bool ahead = size > best || (size >= best && column < least);
        if (m != c && ahead)
        {
            partner = m;
            least = column;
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

Grade grade_of(Real largest, Real pivot, const Test &test) noexcept
{
    if (limited(largest, pivot, test.u))
    {
        return Grade::Strict;
    }
    return limited(largest, pivot, test.weak) ? Grade::Weak : Grade::Refused;
}

Choice single(Tile<const Real> a, Index c, Real largest, const Test &test) noexcept
{
    const Real diagonal = std::abs(a.at(c, c));
    const Grade grade =
        diagonal > test.floor(c) ? grade_of(largest, diagonal, test) : Grade::Refused;
    if (grade == Grade::Refused)
    {
        return {.pivot = Pivot::None, .column = c, .partner = kNone};
    }
    return {.pivot = Pivot::One,
            .column = c,
            .partner = kNone,
            .grade = grade,
            .growth = largest * (largest / diagonal)};
}

Choice paired(Tile<const Real> a, Index k, Index c, Index r, const Test &test) noexcept
{
    const Choice none{.pivot = Pivot::None, .column = c, .partner = kNone};
    const Real diagonal = a.at(c, c);
    const Real other = a.at(r, r);
    const Real below = entry(a, r, c);
    if (!dominated(diagonal, other, below))
    {
        return none;
    }
    const Pair pair{.first = other / below, .second = diagonal / below, .below = below};
    const Real determinant = std::abs(pair.first * pair.second - 1.0) * std::abs(pair.below);
    if (!(determinant > (std::max)(test.floor(c), test.floor(r))))
    {
        return none;
    }
    const Real column = largest_off(a, k, c, r);
    const Real row = largest_off(a, k, r, c);
    const Real first = std::abs(pair.first) * column + row;
    const Real second = column + std::abs(pair.second) * row;
    const Grade grade =
        (std::min)(grade_of(first, determinant, test), grade_of(second, determinant, test));
    if (grade == Grade::Refused)
    {
        return none;
    }
    return {.pivot = Pivot::Two,
            .column = c,
            .partner = r,
            .grade = grade,
            .growth = column * (first / determinant) + row * (second / determinant)};
}

Choice better(const Choice &a, const Choice &b) noexcept
{
    if (a.grade != b.grade)
    {
        return a.grade > b.grade ? a : b;
    }
    return b.growth < a.growth ? b : a;
}

Choice tried(Window &window, Tile<const Real> a, Index c, const Test &test)
{
    const Index k = window.first();
    const Choice none{.pivot = Pivot::None, .column = c, .partner = kNone};
    const Real largest = largest_between(a, c, k, a.rows());
    const Real top = larger(largest, std::abs(a.at(c, c)));
    if (!std::isfinite(top))
    {
        return none;
    }
    if (top <= test.floor(c))
    {
        return {.pivot = Pivot::Zero, .column = c, .partner = kNone, .grade = Grade::Strict};
    }
    const Choice one = single(a, c, largest, test);
    if (one.grade == Grade::Strict)
    {
        return one;
    }
    const Index r = partner_of(a, k, c, test.permutation);
    return r == kNone ? one : better(one, paired(a, k, c, window.bring(r), test));
}

Choice chosen(Window &window, Turns &turns, Tile<const Real> a, const Test &test)
{
    Choice best{.pivot = Pivot::None, .column = kNone, .partner = kNone};
    while (true)
    {
        const Index next = turns.next(test.permutation, window.first(), window.end());
        if (next == kNone)
        {
            return best;
        }
        const Index c = window.bring(next);
        const Choice choice = tried(window, a, c, test);
        if (choice.grade == Grade::Strict)
        {
            return choice;
        }
        best = better(best, choice);
        turns.refuse(test.permutation[to_size(c)], window.first());
    }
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

void place(Window &window, const Choice &choice)
{
    const Index k = window.first();
    window.exchange(k, choice.column);
    if (choice.pivot == Pivot::Two)
    {
        const Index partner = choice.partner == k ? choice.column : choice.partner;
        window.exchange(k + 1, partner);
    }
}

Real reference_at(std::span<const Real> references, std::size_t q) noexcept
{
    return references.empty() ? 1.0 : references[q];
}

void fill(std::span<Real> floors, std::span<const Real> references, Real small)
{
    for (std::size_t q = 0; q < floors.size(); ++q)
    {
        floors[q] = Tolerances::pivot_floor(small, reference_at(references, q));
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
    panel_.assign(Window::room_of(largest), 0.0);
    turns_.prepare(largest);
}

Elimination Threshold::do_eliminate(Kernel &kernel, Front front, Signs, const Settings &settings)
{
    start(front, settings.small);
    const Tile<Real> a = front.values;
    const std::size_t summed = to_size(front.summed);
    const std::span<Index> permutation = std::span(permutation_).first(summed);
    const std::span<const Real> floors = std::span(floors_).first(summed);
    Window window(kernel, a, permutation, panel_);
    const Test test{.u = settings.u,
                    .weak = settings.weak.value_or(settings.u),
                    .floors = floors,
                    .permutation = permutation};
    Counts counts{};
    Index pivots = 0;
    while (true)
    {
        const Choice choice = chosen(window, turns_, a, test);
        if (choice.pivot == Pivot::None)
        {
            break;
        }
        place(window, choice);
        const Index k = window.first();
        if (choice.pivot == Pivot::Zero)
        {
            zero_at(k, pivots);
            window.skip();
        }
        else
        {
            window.eliminate(pivot_at(a, k, size_of(choice.pivot), pivots));
        }
        count(counts, choice.pivot, main_[to_size(k)]);
        counts.weak += choice.grade == Grade::Weak ? 1 : 0;
        ++pivots;
    }
    window.flush();
    counts.nonfinite = nonfinite_of(a, window.first(), front.summed);
    return result(front.summed, window.first(), pivots, counts);
}

void Threshold::start(const Front &front, Real small)
{
    if (to_size(front.values.rows()) > main_.size())
    {
        throw Error(ErrorKind::Internal, "threshold pivoting", "was not prepared for the front");
    }
    fill(std::span(floors_).first(to_size(front.summed)), front.references, small);
    turns_.start(front.summed);
}

void Threshold::zero_at(Index k, Index pivots)
{
    sizes_[to_size(pivots)] = 1;
    main_[to_size(k)] = 0.0;
    below_[to_size(k)] = 0.0;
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
