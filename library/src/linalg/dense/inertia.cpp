#include "linalg/dense/inertia.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "core/text/text.hpp"
#include "linalg/dense/ldl.hpp"
#include "linalg/sparse/block.hpp"

#include <algorithm>
#include <cmath>
#include <span>
#include <string>
#include <vector>

namespace biyos::linalg
{

namespace
{

struct Zeros
{
    std::vector<Index> &list;
    Index position;
};

struct Pair
{
    Real large;
    Real small;
};

int exponent_of(Real value)
{
    int exponent = 0;
    std::frexp(value, &exponent);
    return exponent;
}

Pair eigenvalues(Real a, Real b, Real c)
{
    const Real largest = (std::max)({std::abs(a), std::abs(b), std::abs(c)});
    if (is_zero(largest))
    {
        return {.large = 0.0, .small = 0.0};
    }
    const int shift = exponent_of(largest);
    const Real x = std::scalbn(a, -shift);
    const Real y = std::scalbn(b, -shift);
    const Real z = std::scalbn(c, -shift);
    const Real middle = (x + z) / 2.0;
    const Real radius = std::hypot((x - z) / 2.0, y);
    const Real large = middle + std::copysign(radius, middle);
    const Real small = (x * z - y * y) / large;
    return {.large = std::scalbn(large, shift), .small = std::scalbn(small, shift)};
}

void count(Inertia &inertia, Real value, Real threshold, Zeros zeros)
{
    if (value > threshold)
    {
        ++inertia.positive;
    }
    else if (value < -threshold)
    {
        ++inertia.negative;
    }
    else
    {
        ++inertia.zero;
        zeros.list.push_back(zeros.position);
    }
}

void check_threshold(Real threshold)
{
    if (!(threshold >= 0.0))
    {
        const std::string reason =
            "threshold " + text_of(threshold) + " is not a nonnegative number";
        throw Error(ErrorKind::InvalidArgument, "inertia", reason);
    }
}

void check_size(const Ldl &ldl, std::span<const Real> entries, const std::string &name)
{
    if (entries.size() != to_size(ldl.factors.rows()))
    {
        const std::string reason = name + " has " + text_of(entries.size()) + " entries for " +
                                   text_of(ldl.factors.rows()) + " pivots";
        throw Error(ErrorKind::InvalidArgument, "inertia", reason);
    }
}

void check_pivots(const Ldl &ldl, Pivots pivots)
{
    check_size(ldl, pivots.floors, "floors");
    if (!pivots.scale.empty())
    {
        check_size(ldl, pivots.scale, "scale");
    }
    std::ranges::for_each(pivots.floors, check_threshold);
}

Real scale_at(std::span<const Real> scale, Index k)
{
    return scale.empty() ? 1.0 : scale[to_size(k)];
}

Index read_pivot(Inertia &inertia,
                 const Ldl &ldl,
                 Index k,
                 Pivots pivots,
                 std::vector<Index> &zeros)
{
    const Block &d = ldl.factors;
    const Real first = scale_at(pivots.scale, k);
    const Real floor = pivots.floors[to_size(k)];
    if (ldl.pivots[to_size(k)] > 0)
    {
        count(inertia, first * d.at(k, k) * first, floor, {zeros, k});
        return 1;
    }
    const Real second = scale_at(pivots.scale, k + 1);
    const Real pair_floor = (std::max)(floor, pivots.floors[to_size(k) + 1]);
    const Pair pair = eigenvalues(first * d.at(k, k) * first,
                                  first * ldl.subdiagonal[to_size(k)] * second,
                                  second * d.at(k + 1, k + 1) * second);
    count(inertia, pair.large, pair_floor, {zeros, k});
    count(inertia, pair.small, pair_floor, {zeros, k + 1});
    return 2;
}

}

Inertia inertia_of(const Ldl &ldl, Real threshold)
{
    std::vector<Index> zeros;
    return inertia_of(ldl, threshold, zeros);
}

Inertia inertia_of(const Ldl &ldl, Real threshold, std::vector<Index> &zeros)
{
    check_threshold(threshold);
    const std::vector<Real> floors(to_size(ldl.factors.rows()), threshold);
    return inertia_of(ldl, {.floors = floors}, zeros);
}

Inertia inertia_of(const Ldl &ldl, Pivots pivots, std::vector<Index> &zeros)
{
    check_pivots(ldl, pivots);
    zeros.clear();
    Inertia inertia{.positive = 0, .negative = 0, .zero = 0};
    Index k = 0;
    while (k < ldl.factors.rows())
    {
        k += read_pivot(inertia, ldl, k, pivots, zeros);
    }
    return inertia;
}

}
