#include "problems.hpp"

#include "cones/kinds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "ipm/correct/inertia.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "quadratic.hpp"
#include "shaped.hpp"

#include <cstddef>
#include <vector>

namespace biyos::test
{

namespace
{

const std::vector<Bound> kFree{{.lower = -kInfinity, .upper = kInfinity},
                               {.lower = -kInfinity, .upper = kInfinity}};
const std::vector<Real> kIdentity{1.0, 0.0, 0.0, 1.0};

std::vector<Real> diagonal(const std::vector<Real> &entries)
{
    const std::size_t size = entries.size();
    std::vector<Real> matrix(size * size, 0.0);
    for (std::size_t i = 0; i < size; ++i)
    {
        matrix[i * size + i] = entries[i];
    }
    return matrix;
}

ipm::Member on_variable(Index j, Real sign, Real offset)
{
    return {.carrier = ipm::Carrier::Variable, .index = j, .sign = sign, .offset = offset};
}

ipm::Member on_row(Index i)
{
    return {.carrier = ipm::Carrier::Row, .index = i, .sign = 1.0, .offset = 0.0};
}

ipm::Conic second_order()
{
    return {.kind = ConeKind::SecondOrder,
            .parameters = {},
            .members = {on_variable(2, -2.0, 1.5), on_row(2), on_variable(0, 1.0, 0.0)}};
}

ipm::Conic exponential()
{
    return {.kind = ConeKind::Exponential,
            .parameters = {},
            .members = {on_variable(2, 1.0, 0.0), on_variable(2, 3.0, -1.0), on_row(1)}};
}

ipm::Conic power()
{
    return {.kind = ConeKind::Power,
            .parameters = {0.25, 0.75},
            .members = {on_variable(0, 0.5, 0.0), on_variable(2, 1.0, 0.0), on_row(2)}};
}

}

Quadratic equality()
{
    const std::vector<Row> rows{{.function = {.linear = {1.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = 2.0, .upper = 2.0}}};
    return {{.linear = {0.0, 0.0}, .quadratic = kIdentity}, kFree, rows};
}

Quadratic repeated()
{
    const Row row{.function = {.linear = {1.0, 1.0}, .quadratic = {}},
                  .bound = {.lower = 2.0, .upper = 2.0}};
    const std::vector<Bound> variables{{.lower = 0.0, .upper = kTop},
                                       {.lower = 0.0, .upper = kTop}};
    const std::vector<Row> rows{row, row};
    return {{.linear = {0.0, 0.0}, .quadratic = kIdentity}, variables, rows};
}

Quadratic duplicated()
{
    const Row row{.function = {.linear = {3.0, 1.0}, .quadratic = {}},
                  .bound = {.lower = 0.0, .upper = 0.0}};
    const std::vector<Bound> variables{{.lower = -4.0, .upper = 7.0},
                                       {.lower = -3.0, .upper = kInfinity}};
    const std::vector<Row> rows{row, row};
    return {{.linear = {-2.0, 3.0}, .quadratic = {8.0, -2.0, -2.0, 1.0}}, variables, rows};
}

Quadratic unused()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = kTop},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    return {{.linear = {-1.0, 0.0}, .quadratic = {1.0, 0.0, 0.0, 0.0}}, variables, {}};
}

Quadratic sloped(Real slope)
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = kTop},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {1.0, 0.0}, .quadratic = {}},
                                 .bound = {.lower = 1.0, .upper = 1.0}}};
    return {{.linear = {1.0, slope}, .quadratic = {}}, variables, rows};
}

Quadratic loose()
{
    return sloped(0.0);
}

Quadratic boxed()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 1.0}, {.lower = 0.0, .upper = 1.0}};
    return {{.linear = {-2.0, 1.0}, .quadratic = kIdentity}, variables, {}};
}

Quadratic thin()
{
    const std::vector<Bound> variables{{.lower = -1e-9, .upper = 0.0},
                                       {.lower = -5.0, .upper = 5.0}};
    const std::vector<Row> rows{{.function = {.linear = {-1.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = -kInfinity, .upper = 0.0}},
                                {.function = {.linear = {1.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = -1.0, .upper = 1.0}}};
    return {{.linear = {1.0, 1.0}, .quadratic = {}}, variables, rows};
}

Quadratic inequality()
{
    const std::vector<Row> rows{{.function = {.linear = {1.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = -kInfinity, .upper = 2.0}},
                                {.function = {.linear = {1.0, -1.0}, .quadratic = {}},
                                 .bound = {.lower = -5.0, .upper = kInfinity}}};
    return {{.linear = {-3.0, -3.0}, .quadratic = kIdentity}, kFree, rows};
}

Quadratic linear(const std::vector<Real> &quadratic)
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 4.0},
                                       {.lower = 0.0, .upper = 4.0},
                                       {.lower = 0.0, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {1.0, 1.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = 2.0, .upper = 2.0}},
                                {.function = {.linear = {1.0, -1.0, 0.0}, .quadratic = {}},
                                 .bound = {.lower = -kInfinity, .upper = 1.0}}};
    return {{.linear = {-1.0, 1.0, 0.5}, .quadratic = quadratic},
            variables,
            rows,
            Structure::Diagonal};
}

Quadratic concave()
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kTop}};
    return {{.linear = {0.0}, .quadratic = {kConcave}}, variables, {}};
}

Quadratic rowless()
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity}};
    return {{.linear = {1.0}, .quadratic = {-ipm::Inertial::kStart}}, variables, {}};
}

Quadratic ray(Real cost, Real lower)
{
    const std::vector<Bound> variables{{.lower = lower, .upper = kInfinity}};
    return {{.linear = {cost}, .quadratic = {0.0}}, variables, {}};
}

Quadratic pinned(Real value)
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = kInfinity},
                                       {.lower = value, .upper = value}};
    return {{.linear = {1.0, 0.0}, .quadratic = {}}, variables, {}};
}

Quadratic circle()
{
    const std::vector<Row> rows{{.function = {.linear = {0.0, 0.0}, .quadratic = kIdentity},
                                 .bound = {.lower = 4.0, .upper = 4.0}}};
    return {{.linear = {-10.0, 0.0}, .quadratic = kIdentity}, kFree, rows};
}

Quadratic unit_circle()
{
    const std::vector<Row> rows{
        {.function = {.linear = {0.0, 0.0}, .quadratic = {2.0, 0.0, 0.0, 2.0}},
         .bound = {.lower = 1.0, .upper = 1.0}}};
    return {{.linear = {-1.0, 0.0}, .quadratic = {4.0, 0.0, 0.0, 4.0}}, kFree, rows};
}

Quadratic between(Real lower, Real upper)
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {1.0}, .quadratic = {}},
                                 .bound = {.lower = lower, .upper = upper}}};
    return {{.linear = {0.0}, .quadratic = {0.0}}, variables, rows};
}

Quadratic below(Real upper)
{
    return between(-kInfinity, upper);
}

Quadratic distant()
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {1.0}, .quadratic = {}},
                                 .bound = {.lower = -kInfinity, .upper = 1e300}}};
    return {{.linear = {1.0}, .quadratic = {1.0}}, variables, rows};
}

Quadratic outside()
{
    const std::vector<Row> rows{{.function = {.linear = {0.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = 0.0, .upper = 0.0}},
                                {.function = {.linear = {0.0, 0.0}, .quadratic = kIdentity},
                                 .bound = {.lower = 4.0, .upper = kInfinity}}};
    return {{.linear = {-1.0, 0.0}, .quadratic = kIdentity}, kFree, rows};
}

Quadratic dependent()
{
    const std::vector<Bound> variables(3, {.lower = -kInfinity, .upper = kInfinity});
    const std::vector<Row> rows{
        {.function = {.linear = {3.0, 0.0, 0.0},
                      .quadratic = {0.0, 0.0, 0.0, 0.0, -4.0, 0.0, 0.0, 0.0, 0.0}},
         .bound = {.lower = 7.0, .upper = 7.0}},
        {.function = {.linear = {4.0, 0.0, 0.0},
                      .quadratic = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, -2.0}},
         .bound = {.lower = 11.0, .upper = 11.0}}};
    const Function objective{.linear = {-33.0, 16.0, -24.0},
                             .quadratic = {8.0, 0.0, 0.0, 0.0, 4.0, 0.0, 0.0, 0.0, 4.0}};
    return {objective, variables, rows};
}

Quadratic inconsistent()
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{
        {.function = {.linear = {1.0}, .quadratic = {}}, .bound = {.lower = 1.0, .upper = 1.0}},
        {.function = {.linear = {0.0}, .quadratic = {2.0}}, .bound = {.lower = 1.0, .upper = 1.0}}};
    return {{.linear = {0.0}, .quadratic = {1.0}}, variables, rows};
}

Quadratic saddle()
{
    const std::vector<Bound> variables(5, {.lower = -kInfinity, .upper = kInfinity});
    const std::vector<Real> none(5, 0.0);
    const std::vector<Row> rows{
        {.function = {.linear = {1.0, 0.0, 0.0, 0.0, 0.0},
                      .quadratic = diagonal({0.0, 2.0, 0.0, -2.0, 0.0})},
         .bound = {.lower = 1.0, .upper = 1.0}},
        {.function = {.linear = none, .quadratic = diagonal({2.0, 2.0, 0.0, 0.0, -2.0})},
         .bound = {.lower = 1.0, .upper = 1.0}}};
    const Function objective{.linear = none, .quadratic = diagonal({2.0, 2.0, 2.0, 0.0, 0.0})};
    return {objective, variables, rows};
}

void cone(Shaped &shaped)
{
    shaped.size = {.variables = 3, .rows = 3};
    shaped.lower = {0.0, 2.0, -kInfinity};
    shaped.upper = {1.0, 2.0, kInfinity};
    shaped.own = std::vector<Band>(3);
    shaped.row_lower = {3.0, -1.0, -kInfinity};
    shaped.row_upper = {3.0, kInfinity, kInfinity};
    shaped.row_own = std::vector<Band>(3);
    shaped.columns = linalg::Columns(3, {0, 0, 0, 0}, {});
    shaped.triangle = linalg::Pattern(3, {0, 1, 2, 3}, {0, 1, 2});
    shaped.conics = {second_order(), exponential(), power()};
    shaped.conics.push_back({.kind = ConeKind::SecondOrder, .parameters = {}, .members = {}});
}

}
