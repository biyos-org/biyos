#include "solver/search/hull.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "ipm/form/problem.hpp"
#include "model/kinds.hpp"
#include "model/model.hpp"
#include "presolve/matrix.hpp"
#include "tree/domain.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <vector>

namespace biyos::solver::search
{

namespace
{

constexpr Band kExact{.absolute = 0.0, .relative = 0.0};

std::optional<Box> overlap(Box first, Box second) noexcept
{
    const Box box{.lower = (std::max)(first.lower, second.lower),
                  .upper = (std::min)(first.upper, second.upper)};
    if (box.lower > box.upper)
    {
        return std::nullopt;
    }
    return box;
}

std::optional<Box> outer_of(VariableKind kind,
                            Box user,
                            presolve::Range extent,
                            const Tolerances &tolerances) noexcept
{
    const std::optional<Box> reached = hull(kind, extent.lower, extent.upper, kExact, tolerances);
    if (!reached)
    {
        return std::nullopt;
    }
    return overlap(user, *reached);
}

std::optional<Box> root_side(VariableKind kind,
                             Box user,
                             Box whole,
                             presolve::Range extent,
                             const Tolerances &tolerances) noexcept
{
    switch (kind)
    {
    case VariableKind::Binary:
    case VariableKind::Integer:
        return outer_of(kind, user, extent, tolerances);
    case VariableKind::Continuous:
    case VariableKind::SemiContinuous:
    case VariableKind::SemiInteger:
        break;
    }
    return whole;
}

}

std::optional<tree::Box> hull_of(const Model &model,
                                 ipm::Bounds bounds,
                                 const Tolerances &tolerances)
{
    const std::size_t columns = to_size(model.n_variables());
    std::vector<Real> lower(columns);
    std::vector<Real> upper(columns);
    for (std::size_t j = 0; j < columns; ++j)
    {
        const VariableKind kind = model.variable(to_index(j)).kind;
        const std::optional<Box> sides =
            hull(kind, bounds.lower[j], bounds.upper[j], bounds.own[j], tolerances);
        if (!sides)
        {
            return std::nullopt;
        }
        lower[j] = sides->lower;
        upper[j] = sides->upper;
    }
    return tree::Box(lower, upper);
}

std::optional<tree::Box> root_of(const Model &model,
                                 const tree::Box &user,
                                 ipm::Bounds whole,
                                 const presolve::Matrix &matrix,
                                 const Tolerances &tolerances)
{
    const std::size_t columns = to_size(model.n_variables());
    std::vector<Real> lower(columns);
    std::vector<Real> upper(columns);
    for (std::size_t j = 0; j < columns; ++j)
    {
        const Index k = to_index(j);
        const std::optional<Box> sides =
            root_side(model.variable(k).kind,
                      {.lower = user.lower()[j], .upper = user.upper()[j]},
                      {.lower = whole.lower[j], .upper = whole.upper[j]},
                      matrix.column(k).extent,
                      tolerances);
        if (!sides)
        {
            return std::nullopt;
        }
        lower[j] = sides->lower;
        upper[j] = sides->upper;
    }
    return tree::Box(lower, upper);
}

}
