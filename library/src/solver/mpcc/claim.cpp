#include "solver/mpcc/claim.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/stopping/convergence/complements.hpp"
#include "core/stopping/stopping.hpp"
#include "model/model.hpp"

#include <optional>

namespace biyos::solver::mpcc
{

using stopping::Case;
using stopping::Corners;
using stopping::Duals;

namespace
{

std::optional<Duals> corner_at(Real bound, Duals duals) noexcept
{
    return bounded(bound) ? std::optional(duals) : std::nullopt;
}

}

Corners corners_of(const Complement &record, Case at, Duals duals) noexcept
{
    const Duals negated{.a = -duals.a, .b = -duals.b};
    switch (at)
    {
    case Case::Left:
        return {.lower = duals, .upper = std::nullopt, .vanishing = duals.b};
    case Case::Middle:
        return {.lower = corner_at(record.lower, duals),
                .upper = corner_at(record.upper, negated),
                .vanishing = duals.a};
    case Case::Right:
        return {.lower = std::nullopt, .upper = negated, .vanishing = duals.b};
    case Case::Lower:
        return {.lower = duals, .upper = std::nullopt};
    case Case::Upper:
        return {.lower = std::nullopt, .upper = negated};
    case Case::Both:
        return {.lower = duals, .upper = negated};
    }
    return {};
}

}
