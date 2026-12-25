#pragma once

#include "core/numbers.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>
#include <type_traits>

namespace biyos::linalg
{

static_assert(std::is_same_v<Index, std::int32_t>);

constexpr char kLeft = 'L';
constexpr char kLower = 'L';
constexpr char kPlain = 'N';
constexpr char kTransposed = 'T';
constexpr char kUnit = 'U';
constexpr Index kQuery = -1;

constexpr Index leading(Index n) noexcept
{
    return (std::max)(n, 1);
}

constexpr Index work_length(std::size_t size) noexcept
{
    return to_index((std::min)(size, to_size((std::numeric_limits<Index>::max)())));
}

void check_arguments(Index info, std::string_view routine, std::string_view object);

extern "C"
{
void dsytrf_rk_(const char *uplo,
                const Index *n,
                Real *a,
                const Index *lda,
                Real *e,
                Index *ipiv,
                Real *work,
                const Index *lwork,
                Index *info,
                std::size_t uplo_length);

void dsytrs_3_(const char *uplo,
               const Index *n,
               const Index *nrhs,
               const Real *a,
               const Index *lda,
               const Real *e,
               const Index *ipiv,
               Real *b,
               const Index *ldb,
               Index *info,
               std::size_t uplo_length);

void dsycon_3_(const char *uplo,
               const Index *n,
               const Real *a,
               const Index *lda,
               const Real *e,
               const Index *ipiv,
               const Real *anorm,
               Real *rcond,
               Real *work,
               Index *iwork,
               Index *info,
               std::size_t uplo_length);

void dpotrf_(const char *uplo,
             const Index *n,
             Real *a,
             const Index *lda,
             Index *info,
             std::size_t uplo_length);

void dsyevr_(const char *jobz,
             const char *range,
             const char *uplo,
             const Index *n,
             Real *a,
             const Index *lda,
             const Real *vl,
             const Real *vu,
             const Index *il,
             const Index *iu,
             const Real *abstol,
             Index *m,
             Real *w,
             Real *z,
             const Index *ldz,
             Index *isuppz,
             Real *work,
             const Index *lwork,
             Index *iwork,
             const Index *liwork,
             Index *info,
             std::size_t jobz_length,
             std::size_t range_length,
             std::size_t uplo_length);

void dgemm_(const char *transa,
            const char *transb,
            const Index *m,
            const Index *n,
            const Index *k,
            const Real *alpha,
            const Real *a,
            const Index *lda,
            const Real *b,
            const Index *ldb,
            const Real *beta,
            Real *c,
            const Index *ldc,
            std::size_t transa_length,
            std::size_t transb_length);

void dtrsm_(const char *side,
            const char *uplo,
            const char *transa,
            const char *diag,
            const Index *m,
            const Index *n,
            const Real *alpha,
            const Real *a,
            const Index *lda,
            Real *b,
            const Index *ldb,
            std::size_t side_length,
            std::size_t uplo_length,
            std::size_t transa_length,
            std::size_t diag_length);

Real dlansy_(const char *norm,
             const char *uplo,
             const Index *n,
             const Real *a,
             const Index *lda,
             Real *work,
             std::size_t norm_length,
             std::size_t uplo_length);
}

}
