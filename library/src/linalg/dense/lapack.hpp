#pragma once

#include "core/numbers.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

namespace biyos::linalg
{

static_assert(std::is_same_v<Index, std::int32_t>);

constexpr Index work_length(std::size_t size) noexcept
{
    return to_index((std::min)(size, to_size((std::numeric_limits<Index>::max)())));
}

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
