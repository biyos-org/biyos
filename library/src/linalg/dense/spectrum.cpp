#include "linalg/dense/spectrum.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/text/text.hpp"
#include "linalg/dense/lapack.hpp"
#include "linalg/dense/symmetric.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace biyos::linalg
{

namespace
{

constexpr char kObject[] = "spectrum";
constexpr char kValues = 'N';
constexpr char kAll = 'A';
constexpr Real kDefaultAccuracy = 0.0;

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

void check_order(const Block &matrix, Index n)
{
    if (matrix.rows() != n)
    {
        const std::string expected = text_of(matrix.rows());
        const std::string reason =
            "matrix of order " + text_of(n) + " against a spectrum of order " + expected;
        throw Error(ErrorKind::InvalidArgument, kObject, reason);
    }
}

}

Spectrum::Spectrum(Index n) : matrix_(n, n), values_(to_size(n)), support_(2 * to_size(leading(n)))
{
    const Sizes sizes = sizes_for(n);
    reals_.resize(sizes.reals);
    indices_.resize(sizes.indices);
}

std::span<const Real> Spectrum::values() const noexcept
{
    return values_;
}

bool eigenvalues(Tile<const Real> a, Spectrum &spectrum)
{
    const Index n = order_of(a, kObject);
    check_order(spectrum.matrix_, n);
    if (!finite_lower(a))
    {
        std::ranges::fill(spectrum.values_, kMissing);
        return false;
    }
    copy_lower(a, tile_of(spectrum.matrix_));
    const Index info = syevr({.n = n,
                              .a = spectrum.matrix_.values().data(),
                              .w = spectrum.values_.data(),
                              .isuppz = spectrum.support_.data(),
                              .work = spectrum.reals_.data(),
                              .lwork = work_length(spectrum.reals_.size()),
                              .iwork = spectrum.indices_.data(),
                              .liwork = work_length(spectrum.indices_.size())});
    const bool good = info == 0 && all_finite(spectrum.values_);
    if (!good)
    {
        std::ranges::fill(spectrum.values_, kMissing);
    }
    return good;
}

}
