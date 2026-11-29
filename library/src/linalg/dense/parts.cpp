#include "linalg/dense/parts.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/lapack.hpp"
#include "linalg/dense/ldl.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"

#include <cstdlib>
#include <numeric>
#include <span>
#include <utility>

namespace biyos::linalg
{

namespace
{

constexpr char kLeft = 'L';
constexpr char kLower = 'L';
constexpr char kPlain = 'N';
constexpr char kTransposed = 'T';
constexpr char kUnit = 'U';

Index swapped(const Ldl &ldl, Index k)
{
    return std::abs(ldl.pivots[to_size(k)]) - 1;
}

void swap_rows(Tile<Real> b, Index i, Index k)
{
    for (Index j = 0; j < b.columns(); ++j)
    {
        std::swap(b.at(i, j), b.at(k, j));
    }
}

void triangular(const Ldl &ldl, char transpose, Tile<Real> b)
{
    const Index m = b.rows();
    const Index n = b.columns();
    const Index lda = leading(ldl.factors.rows());
    const Index ldb = b.stride();
    const Real one = 1.0;
    dtrsm_(&kLeft,
           &kLower,
           &transpose,
           &kUnit,
           &m,
           &n,
           &one,
           ldl.factors.values().data(),
           &lda,
           b.data(),
           &ldb,
           1,
           1,
           1,
           1);
}

void scale_row(Tile<Real> b, Index k, Real d)
{
    const Real inverse = 1.0 / d;
    for (Index j = 0; j < b.columns(); ++j)
    {
        b.at(k, j) *= inverse;
    }
}

void solve_pair(Tile<Real> b, Index k, Real a, Real e, Real c)
{
    const Real first = a / e;
    const Real second = c / e;
    const Real denominator = first * second - 1.0;
    for (Index j = 0; j < b.columns(); ++j)
    {
        const Real upper = b.at(k, j) / e;
        const Real lower = b.at(k + 1, j) / e;
        b.at(k, j) = (second * upper - lower) / denominator;
        b.at(k + 1, j) = (first * lower - upper) / denominator;
    }
}

Index divide_pivot(const Ldl &ldl, Tile<Real> b, Index k)
{
    const Block &d = ldl.factors;
    if (ldl.pivots[to_size(k)] > 0)
    {
        scale_row(b, k, d.at(k, k));
        return 1;
    }
    solve_pair(b, k, d.at(k, k), ldl.subdiagonal[to_size(k)], d.at(k + 1, k + 1));
    return 2;
}

}

void pivot_order(const Ldl &ldl, std::span<Index> order)
{
    if (order.size() != ldl.pivots.size())
    {
        throw Error(ErrorKind::InvalidArgument,
                    "ldl",
                    "order of " + text_of(order.size()) + " for " + text_of(ldl.pivots.size()) +
                        " pivots");
    }
    std::iota(order.begin(), order.end(), 0);
    for (Index k = 0; k < to_index(order.size()); ++k)
    {
        std::swap(order[to_size(k)], order[to_size(swapped(ldl, k))]);
    }
}

void forward(const Ldl &ldl, Tile<Real> b, const Timing &timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "forward");
    check_side(ldl, b.rows());
    for (Index k = 0; k < b.rows(); ++k)
    {
        swap_rows(b, k, swapped(ldl, k));
    }
    triangular(ldl, kPlain, b);
}

void divide(const Ldl &ldl, Tile<Real> b, const Timing &timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "divide");
    check_side(ldl, b.rows());
    Index k = 0;
    while (k < b.rows())
    {
        k += divide_pivot(ldl, b, k);
    }
}

void backward(const Ldl &ldl, Tile<Real> b, const Timing &timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "backward");
    check_side(ldl, b.rows());
    triangular(ldl, kTransposed, b);
    for (Index k = b.rows(); k-- > 0;)
    {
        swap_rows(b, k, swapped(ldl, k));
    }
}

}
