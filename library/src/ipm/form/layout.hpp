#pragma once

#include "core/numbers.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace biyos::ipm
{

inline constexpr Index kNone = -1;

struct Subset
{
    std::vector<Index> members;
    std::vector<Index> slots;
};

struct Layout
{
    Subset variables;
    Subset rows;
};

template <typename P> struct Reduced
{
    P pattern;
    std::vector<Offset> positions;
};

template <typename I>
void gather(std::span<const I> at, std::span<const Real> from, std::span<Real> to) noexcept
{
    for (std::size_t k = 0; k < at.size(); ++k)
    {
        to[k] = from[to_size(at[k])];
    }
}

Subset subset_of(const Bounds &bounds);
Layout layout_of(const Problem &problem);
Reduced<linalg::Columns> reduce_jacobian(const linalg::Columns &jacobian, const Subset &variables);
std::optional<Reduced<linalg::Pattern>> reduce_hessian(const linalg::Pattern &hessian,
                                                       const Subset &variables);
void expand(const Subset &subset,
            std::span<const Real> reduced,
            std::span<const Real> fixed,
            std::span<Real> full) noexcept;
void reduce(const Subset &subset, std::span<const Real> full, std::span<Real> reduced) noexcept;

}
