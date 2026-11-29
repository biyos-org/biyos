#include "linalg/dense/ldl.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/lapack.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <string>
#include <string_view>
#include <vector>

namespace biyos::linalg
{

namespace
{

constexpr char kObject[] = "ldl";
constexpr char kLower = 'L';
constexpr char kOneNorm = '1';
constexpr Index kQuery = -1;

[[noreturn]] void refuse(ErrorKind kind, const std::string &reason)
{
    throw Error(kind, kObject, reason);
}

void check(Index info, std::string_view routine)
{
    if (info < 0)
    {
        refuse(ErrorKind::Internal, std::string(routine) + " rejected argument " + text_of(-info));
    }
}

Index square(const Block &a)
{
    if (a.rows() != a.columns())
    {
        refuse(ErrorKind::InvalidArgument,
               "block of " + text_of(a.rows()) + " rows and " + text_of(a.columns()) +
                   " columns is not square");
    }
    return a.rows();
}

std::size_t reals_for(Index n)
{
    return (std::max)(2 * to_size(n), std::size_t{1});
}

void check_room(const Workspace &work, Index n)
{
    if (work.reals.size() < reals_for(n) || work.indices.size() < to_size(n))
    {
        refuse(ErrorKind::InvalidArgument,
               "workspace of " + text_of(work.reals.size()) + " reals and " +
                   text_of(work.indices.size()) + " indices is too small for " + text_of(n) +
                   " columns");
    }
}

Index sytrf(Index n, Real *a, Real *e, Index *ipiv, Real *work, Index lwork)
{
    const Index lda = leading(n);
    Index info = 0;
    dsytrf_rk_(&kLower, &n, a, &lda, e, ipiv, work, &lwork, &info, 1);
    return info;
}

std::size_t factor_size(Index n)
{
    Real a = 0.0;
    Real e = 0.0;
    Index ipiv = 0;
    Real size = 0.0;
    check(sytrf(n, &a, &e, &ipiv, &size, kQuery), "dsytrf_rk");
    return to_size(static_cast<Index>(size));
}

Real one_norm(const Block &a, Workspace &work)
{
    const Index n = a.rows();
    const Index lda = leading(n);
    return dlansy_(&kOneNorm, &kLower, &n, a.values().data(), &lda, work.reals.data(), 1, 1);
}

}

Ldl ldl_for(Index n)
{
    std::vector<Index> pivots(to_size(n));
    std::iota(pivots.begin(), pivots.end(), 1);
    return {.factors = Block(n, n),
            .subdiagonal = std::vector<Real>(to_size(n)),
            .pivots = pivots,
            .norm = 0.0};
}

Workspace workspace_for(Index n)
{
    const std::size_t reals = (std::max)(factor_size(n), reals_for(n));
    return {.reals = std::vector<Real>(reals), .indices = std::vector<Index>(to_size(n))};
}

void factor(const Block &a, Ldl &ldl, Workspace &work, const Timing &timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "factor");
    const Index n = square(a);
    check_room(work, n);
    ldl.factors = a;
    ldl.subdiagonal.resize(to_size(n));
    ldl.pivots.resize(to_size(n));
    ldl.norm = one_norm(ldl.factors, work);
    const Index lwork = work_length(work.reals.size());
    const Index info = sytrf(n,
                             ldl.factors.values().data(),
                             ldl.subdiagonal.data(),
                             ldl.pivots.data(),
                             work.reals.data(),
                             lwork);
    check(info, "dsytrf_rk");
}

std::string side_mismatch(Index rows, Index columns)
{
    return "right side of " + text_of(rows) + " rows against " + text_of(columns) + " columns";
}

void check_side(const Ldl &ldl, Index rows)
{
    if (rows != ldl.factors.rows())
    {
        refuse(ErrorKind::InvalidArgument, side_mismatch(rows, ldl.factors.rows()));
    }
}

void solve(const Ldl &ldl, Block &b, const Timing &timing)
{
    solve(ldl, tile_of(b), timing);
}

void solve(const Ldl &ldl, Tile<Real> b, const Timing &timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "solve");
    check_side(ldl, b.rows());
    const Index n = b.rows();
    const Index nrhs = b.columns();
    const Index lda = leading(n);
    const Index ldb = b.stride();
    Index info = 0;
    dsytrs_3_(&kLower,
              &n,
              &nrhs,
              ldl.factors.values().data(),
              &lda,
              ldl.subdiagonal.data(),
              ldl.pivots.data(),
              b.data(),
              &ldb,
              &info,
              1);
    check(info, "dsytrs_3");
}

Real reciprocal_condition(const Ldl &ldl, Workspace &work, const Timing &timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "condition");
    const Index n = ldl.factors.rows();
    check_room(work, n);
    const Index lda = leading(n);
    Real rcond = 0.0;
    Index info = 0;
    dsycon_3_(&kLower,
              &n,
              ldl.factors.values().data(),
              &lda,
              ldl.subdiagonal.data(),
              ldl.pivots.data(),
              &ldl.norm,
              &rcond,
              work.reals.data(),
              work.indices.data(),
              &info,
              1);
    check(info, "dsycon_3");
    return rcond;
}

}
