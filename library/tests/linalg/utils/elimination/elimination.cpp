#include "elimination/elimination.hpp"

#include "core/numbers.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/sparse/block.hpp"
#include "spectrum.hpp"
#include "systems.hpp"

#include <algorithm>
#include <cmath>
#include <span>
#include <vector>

namespace biyos::test
{

namespace
{

using linalg::Block;
using linalg::Elimination;

Index original(std::span<const Index> permutation, Index i)
{
    return to_size(i) < permutation.size() ? permutation[to_size(i)] : i;
}

Real lower(const Block &a, Index i, Index j)
{
    return i >= j ? a.at(i, j) : a.at(j, i);
}

Block unit_lower(const Block &front, Index count)
{
    Block l(front.rows(), count);
    for (Index j = 0; j < count; ++j)
    {
        l.at(j, j) = 1.0;
        for (Index i = j + 1; i < front.rows(); ++i)
        {
            l.at(i, j) = front.at(i, j);
        }
    }
    return l;
}

Block diagonal_of(const Elimination &elimination)
{
    Block d(elimination.count, elimination.count);
    Index k = 0;
    for (const Index size : elimination.d.sizes)
    {
        d.at(k, k) = elimination.d.main[to_size(k)];
        if (size == 2)
        {
            d.at(k + 1, k + 1) = elimination.d.main[to_size(k + 1)];
            d.at(k + 1, k) = elimination.d.below[to_size(k)];
            d.at(k, k + 1) = elimination.d.below[to_size(k)];
        }
        k += size;
    }
    return d;
}

Block schur_of(const Block &front, Index count)
{
    const Index rest = front.rows() - count;
    Block s(rest, rest);
    for (Index j = 0; j < rest; ++j)
    {
        for (Index i = 0; i < rest; ++i)
        {
            s.at(i, j) = lower(front, count + i, count + j);
        }
    }
    return s;
}

Block product(const Block &a, const Block &b)
{
    Block result(a.rows(), b.columns());
    for (Index j = 0; j < b.columns(); ++j)
    {
        for (Index q = 0; q < a.columns(); ++q)
        {
            for (Index i = 0; i < a.rows(); ++i)
            {
                result.at(i, j) += a.at(i, q) * b.at(q, j);
            }
        }
    }
    return result;
}

Real dot(const Block &a, Index i, const Block &b, Index j)
{
    Real sum = 0.0;
    for (Index q = 0; q < a.columns(); ++q)
    {
        sum += a.at(i, q) * b.at(j, q);
    }
    return sum;
}

}

Block permuted(const Block &a, std::span<const Index> permutation)
{
    Block result(a.rows(), a.columns());
    for (Index j = 0; j < a.columns(); ++j)
    {
        for (Index i = 0; i < a.rows(); ++i)
        {
            result.at(i, j) = lower(a, original(permutation, i), original(permutation, j));
        }
    }
    return result;
}

Block rebuilt(const Block &front, const Elimination &elimination)
{
    const Index count = elimination.count;
    const Block l = unit_lower(front, count);
    const Block ld = product(l, diagonal_of(elimination));
    const Block s = schur_of(front, count);
    Block result(front.rows(), front.columns());
    for (Index j = 0; j < front.columns(); ++j)
    {
        for (Index i = 0; i < front.rows(); ++i)
        {
            const bool trailing = i >= count && j >= count;
            const Real rest = trailing ? s.at(i - count, j - count) : 0.0;
            result.at(i, j) = dot(ld, i, l, j) + rest;
        }
    }
    return result;
}

Real largest_multiplier(const Block &front, const Elimination &elimination)
{
    Real largest = 0.0;
    for (Index j = 0; j < elimination.count; ++j)
    {
        for (Index i = j + 1; i < front.rows(); ++i)
        {
            largest = (std::max)(largest, std::abs(front.at(i, j)));
        }
    }
    return largest;
}

Inertia inertia_after(const Block &front, const Elimination &elimination)
{
    const linalg::Counts &counts = elimination.counts;
    Inertia inertia{.positive = counts.positive, .negative = counts.negative, .zero = counts.zero};
    if (elimination.count < front.rows())
    {
        const Inertia rest = inertia_of(eigenvalues(schur_of(front, elimination.count)));
        inertia.positive += rest.positive;
        inertia.negative += rest.negative;
        inertia.zero += rest.zero;
    }
    return inertia;
}

}
