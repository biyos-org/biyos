#include "linalg/pivot/threshold.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/larger.hpp"
#include "core/numeric/tolerances.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/front/refusals.hpp"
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

constexpr Choice kNothing{.pivot = Pivot::None, .column = kNone, .partner = kNone};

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

    Real floor_of(Index column) const noexcept { return floors[to_size(column)]; }
    Real floor(Index c) const noexcept { return floor_of(permutation[to_size(c)]); }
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
    return u * largest < pivot && std::isfinite(pivot) && std::isfinite(largest / pivot);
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

struct Search
{
    Window &window;
    Turns &turns;
    Refusals &refusals;
    Tile<const Real> a;
    Test test;
};

Index witness_of(Tile<const Real> a, Index k, Index c) noexcept
{
    const Real largest = largest_between(a, c, k, a.rows());
    for (Index m = k; m < a.rows(); ++m)
    {
        if (m != c && !(std::abs(entry(a, c, m)) < largest))
        {
            return m;
        }
    }
    return c;
}

Refusal refusal_at(const Search &search, Index c, Index turn)
{
    const Index witness = witness_of(search.a, search.window.first(), c);
    return {.column = search.window.column_at(c),
            .witness = search.window.column_at(witness),
            .diagonal = search.a.at(c, c),
            .entry = entry(search.a, c, witness),
            .turn = turn,
            .stands = true};
}

Choice tried(const Search &search, Index column)
{
    Window &window = search.window;
    const Index k = window.first();
    const Index c = window.bring(window.place_of(column));
    const Real largest = largest_between(search.a, c, k, search.a.rows());
    const Real top = larger(largest, std::abs(search.a.at(c, c)));
    if (top <= search.test.floor(c))
    {
        return {.pivot = Pivot::Zero, .column = c, .partner = kNone, .grade = Grade::Strict};
    }
    const Choice one = single(search.a, c, largest, search.test);
    if (one.grade == Grade::Strict)
    {
        return one;
    }
    const Index r = partner_of(search.a, k, c, search.test.permutation);
    return r == kNone ? one : better(one, paired(search.a, k, c, window.bring(r), search.test));
}

Choice retried(const Search &search, Choice best)
{
    while (Refusal *refusal = search.refusals.lapsed())
    {
        const Choice choice = tried(search, refusal->column);
        if (choice.grade == Grade::Strict)
        {
            return choice;
        }
        best = better(best, choice);
        *refusal = refusal_at(search, choice.column, search.window.first());
    }
    return best;
}

Choice untried(const Search &search, Choice best)
{
    Turns &turns = search.turns;
    const Window &window = search.window;
    for (Index column = turns.next(window); column != kNone; column = turns.next(window))
    {
        const Choice choice = tried(search, column);
        if (choice.grade == Grade::Strict)
        {
            return choice;
        }
        best = better(best, choice);
        search.refusals.add(refusal_at(search, choice.column, window.first()));
    }
    return best;
}

Choice remaining(const Search &search, Choice best)
{
    const Index k = search.window.first();
    while (Refusal *refusal = search.refusals.oldest(k))
    {
        refusal->turn = k;
        const Choice choice = tried(search, refusal->column);
        if (choice.grade == Grade::Strict)
        {
            return choice;
        }
        best = better(best, choice);
    }
    return best;
}

Choice next_of(const Search &search)
{
    Choice best = kNothing;
    for (const auto group : {retried, untried, remaining})
    {
        best = group(search, best);
        if (best.grade == Grade::Strict)
        {
            return best;
        }
    }
    return best;
}

bool proves(const Refusal &refusal, const Test &test) noexcept
{
    const Real floor = test.floor_of(refusal.column);
    const Real diagonal = std::abs(refusal.diagonal);
    const Real entry = std::abs(refusal.entry);
    const bool taken = diagonal > floor && limited(entry, diagonal, test.u);
    return !(entry <= floor) && !taken;
}

void recheck(const Search &search)
{
    Window &window = search.window;
    for (Refusal &refusal : search.refusals.follow(window))
    {
        if (window.place_of(refusal.witness) < window.first())
        {
            const Index c = window.bring(window.place_of(refusal.column));
            refusal = refusal_at(search, c, refusal.turn);
        }
        refusal.stands = refusal.stands && proves(refusal, search.test);
    }
}

void survey(const Search &search, Index from, Index to)
{
    for (Index c = from; c < to; ++c)
    {
        Refusal refusal = refusal_at(search, c, kNone);
        refusal.stands = proves(refusal, search.test);
        search.refusals.add(refusal);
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
    room_.prepare(largest);
    floors_.assign(to_size(largest), 0.0);
    main_.assign(to_size(largest), 0.0);
    below_.assign(to_size(largest), 0.0);
    sizes_.assign(to_size(largest), 0);
    refusals_.prepare(largest);
}

Elimination Threshold::do_eliminate(Kernel &kernel, Front front, Signs, const Settings &settings)
{
    start(front, settings.small);
    const std::size_t summed = to_size(front.summed);
    const std::span<const Index> permutation = std::span(room_.permutation).first(summed);
    const std::span<const Real> floors = std::span(floors_).first(summed);
    Window window(kernel, front.values, front.summed, room_);
    const Search search{
        .window = window,
        .turns = turns_,
        .refusals = refusals_,
        .a = front.values,
        .test = {.u = settings.u,
                 .weak = settings.weak.value_or(settings.u),
                 .floors = floors,
                 .permutation = permutation},
    };
    survey(search, front.summed - front.delayed, front.summed);
    Counts counts{};
    Index pivots = 0;
    for (Choice choice = next_of(search); choice.pivot != Pivot::None; choice = next_of(search))
    {
        place(window, choice);
        const Index k = window.first();
        if (choice.pivot == Pivot::Zero)
        {
            zero_at(k, pivots);
            window.skip();
        }
        else
        {
            window.eliminate(pivot_at(front.values, k, size_of(choice.pivot), pivots));
        }
        count(counts, choice.pivot, main_[to_size(k)]);
        counts.weak += choice.grade == Grade::Weak ? 1 : 0;
        ++pivots;
        recheck(search);
    }
    window.close();
    counts.nonfinite = nonfinite_of(front.values, window.first(), front.summed);
    return result(front.summed, window.first(), pivots, counts);
}

void Threshold::start(const Front &front, Real small)
{
    if (to_size(front.values.rows()) > main_.size())
    {
        throw Error(ErrorKind::Internal, "threshold pivoting", "was not prepared for the front");
    }
    fill(std::span(floors_).first(to_size(front.summed)), front.references, small);
    turns_.start(front.summed - front.delayed);
    refusals_.clear();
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
        .permutation = std::span<const Index>(room_.permutation).first(to_size(summed)),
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
