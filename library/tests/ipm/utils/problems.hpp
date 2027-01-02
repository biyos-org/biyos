#pragma once

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "quadratic.hpp"
#include "shaped.hpp"

#include <cstddef>
#include <vector>

namespace biyos::test
{

constexpr Real kConcave = -2.0;
constexpr Real kTop = 2.0;

Quadratic equality();
Quadratic opposed();
Quadratic repeated();
Quadratic duplicated();
Quadratic unused();
Quadratic sloped(Real slope);
Quadratic loose();
Quadratic boxed();
Quadratic thin();
Quadratic inequality();
Quadratic linear(const std::vector<Real> &quadratic = {});
Quadratic concave();
Quadratic rowless();
Quadratic ray(Real cost, Real lower = 0.0);
Quadratic pinned(Real value);
Quadratic circle();
Quadratic unit_circle();
Quadratic between(Real lower, Real upper);
Quadratic below(Real upper);
Quadratic distant();
Quadratic outside();
Quadratic dependent();
Quadratic inconsistent();
Quadratic weak();
Quadratic skewed();
Quadratic merged();
Quadratic clash();
Quadratic saddle();
Quadratic tables();
Quadratic flat();
Quadratic inexact();
Quadratic faint();
Quadratic receding(Real side);
void cone(Shaped &shaped);

template <class Kind = Quadratic> Kind ray_row(Real cost, std::size_t others = 0)
{
    std::vector<Bound> variables(1 + others, {.lower = 0.0, .upper = kInfinity});
    variables.front().lower = -kInfinity;
    std::vector<Real> costs(1 + others, 1.0);
    costs.front() = cost;
    std::vector<Real> unit(1 + others, 0.0);
    unit.front() = 1.0;
    const std::vector<Row> rows{{.function = {.linear = unit, .quadratic = {}},
                                 .bound = {.lower = 0.0, .upper = kInfinity}}};
    return {{.linear = costs, .quadratic = {}}, variables, rows};
}

}
