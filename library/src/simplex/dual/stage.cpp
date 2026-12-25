#include "simplex/dual/stage.hpp"

#include "core/numeric/zero.hpp"

#include <cstddef>

namespace biyos::simplex::dual
{

namespace
{

struct Side
{
    Real lower;
    Real upper;
};

Side side_of(Kind kind) noexcept
{
    switch (kind)
    {
    case Kind::Fixed:
    case Kind::Boxed:
        return {.lower = 0.0, .upper = 0.0};
    case Kind::Lower:
        return {.lower = 0.0, .upper = 1.0};
    case Kind::Upper:
        return {.lower = -1.0, .upper = 0.0};
    case Kind::Free:
        return {.lower = -1.0, .upper = 1.0};
    }
    return {.lower = 0.0, .upper = 0.0};
}

}

Box box_of(const Form &form, const Tolerances &tolerances)
{
    const std::size_t variables = form.bounds.lower.size();
    const std::vector<Real> allowances(variables, 0.0);
    const Real unit = tolerances.allowance(1.0, {});
    Box box{.bounds = {.lower = std::vector<Real>(variables),
                       .upper = std::vector<Real>(variables),
                       .allowances = {.lower = allowances, .upper = allowances}},
            .constants = std::vector<Real>(form.constants.size(), 0.0)};
    for (std::size_t j = 0; j < variables; ++j)
    {
        const Side side = side_of(kind_of(form.bounds.lower[j], form.bounds.upper[j]));
        box.bounds.lower[j] = side.lower;
        box.bounds.upper[j] = side.upper;
        box.bounds.allowances.lower[j] = is_zero(side.lower) ? 0.0 : unit;
        box.bounds.allowances.upper[j] = is_zero(side.upper) ? 0.0 : unit;
    }
    return box;
}

Stage stage_of(const Box &box) noexcept
{
    return {.phase = 1, .bounds = box.bounds, .constants = box.constants, .objective = 0.0};
}

Stage stage_of(const Form &form) noexcept
{
    return {.phase = 2,
            .bounds = form.bounds,
            .constants = form.constants,
            .objective = form.objective.constant};
}

}
