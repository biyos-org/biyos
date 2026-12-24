#include "linalg/dense/spectrum.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "linalg/dense/lapack.hpp"
#include "linalg/dense/symmetric.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace biyos::linalg
{

namespace
{

constexpr char kObject[] = "spectrum";
constexpr char kValues = 'N';
constexpr char kAll = 'A';
constexpr char kLower = 'L';
constexpr Index kQuery = -1;
constexpr Real kDefaultAccuracy = 0.0;
constexpr Real kMissing = std::numeric_limits<Real>::quiet_NaN();

struct Sizes
{
    std::size_t reals;
    std::size_t indices;
};

struct Run
{
    Index n;
    Real *a;
    Real *w;
    Index *isuppz;
    Real *work;
    Index lwork;
    Index *iwork;
    Index liwork;
};

Index syevr(const Run &run)
{
    const Index lda = leading(run.n);
    const Real bound = 0.0;
    const Index first = 1;
    const Index last = run.n;
    const Index ldz = 1;
    Real z = 0.0;
    Index m = 0;
    Index info = 0;
    dsyevr_(&kValues,
            &kAll,
            &kLower,
            &run.n,
            run.a,
            &lda,
            &bound,
            &bound,
            &first,
            &last,
            &kDefaultAccuracy,
            &m,
            run.w,
            &z,
            &ldz,
            run.isuppz,
            run.work,
            &run.lwork,
            run.iwork,
            &run.liwork,
            &info,
            1,
            1,
            1);
    check_arguments(info, "dsyevr", kObject);
    return info;
}

Sizes sizes_for(Index n)
{
    Real a = 0.0;
    Real w = 0.0;
    std::array<Index, 2> support{};
    Real reals = 0.0;
    Index indices = 0;
    syevr({.n = n,
           .a = &a,
           .w = &w,
           .isuppz = support.data(),
           .work = &reals,
           .lwork = kQuery,
           .iwork = &indices,
           .liwork = kQuery});
    return {.reals = to_size(static_cast<Index>(reals)), .indices = to_size(indices)};
}

void check_order(const Spectrum &spectrum, Index n)
{
    if (spectrum.matrix.rows() != n)
    {
        const std::string expected = text_of(spectrum.matrix.rows());
        const std::string reason =
            "matrix of order " + text_of(n) + " against a spectrum of order " + expected;
        throw Error(ErrorKind::InvalidArgument, kObject, reason);
    }
}

void copy_lower(Tile<const Real> a, Block &matrix)
{
    for (Index j = 0; j < a.columns(); ++j)
    {
        for (Index i = j; i < a.rows(); ++i)
        {
            matrix.at(i, j) = a.at(i, j);
        }
    }
}

}

Spectrum spectrum_for(Index n)
{
    Block matrix(n, n);
    const Sizes sizes = sizes_for(n);
    return {.matrix = std::move(matrix),
            .values = std::vector<Real>(to_size(n)),
            .reals = std::vector<Real>(sizes.reals),
            .indices = std::vector<Index>(sizes.indices),
            .support = std::vector<Index>(2 * to_size(leading(n)))};
}

bool eigenvalues(Tile<const Real> a, Spectrum &spectrum)
{
    const Index n = order_of(a, kObject);
    check_order(spectrum, n);
    if (!finite_lower(a))
    {
        std::ranges::fill(spectrum.values, kMissing);
        return false;
    }
    copy_lower(a, spectrum.matrix);
    const Index info = syevr({.n = n,
                              .a = spectrum.matrix.values().data(),
                              .w = spectrum.values.data(),
                              .isuppz = spectrum.support.data(),
                              .work = spectrum.reals.data(),
                              .lwork = work_length(spectrum.reals.size()),
                              .iwork = spectrum.indices.data(),
                              .liwork = work_length(spectrum.indices.size())});
    if (info > 0)
    {
        std::ranges::fill(spectrum.values, kMissing);
    }
    return info == 0;
}

}
