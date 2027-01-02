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

Quadratic opposed()
{
    const std::vector<Row> rows{{.function = {.linear = {1.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = 2.0, .upper = 2.0}}};
    return {{.linear = {100.0, -100.0}, .quadratic = kIdentity}, kFree, rows};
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

Quadratic weak()
{
    const std::vector<Row> rows{{.function = {.linear = {1.0, 0.0}, .quadratic = {}},
                                 .bound = {.lower = 0.5, .upper = 0.5}},
                                {.function = {.linear = {1.0, 1e-5}, .quadratic = {}},
                                 .bound = {.lower = 0.500015, .upper = 0.500015}}};
    return {{.linear = {0.0, 0.0}, .quadratic = kIdentity}, kFree, rows, Structure::Diagonal};
}

Quadratic skewed()
{
    const std::vector<Row> rows{{.function = {.linear = {1.0, 0.0}, .quadratic = {}},
                                 .bound = {.lower = 1.5, .upper = 1.5}},
                                {.function = {.linear = {1.0, 1e-5}, .quadratic = {}},
                                 .bound = {.lower = 1.51, .upper = 1.51}}};
    return {{.linear = {0.0, 0.0}, .quadratic = kIdentity}, kFree, rows, Structure::Diagonal};
}

Quadratic merged()
{
    const std::vector<Bound> variables{{.lower = -9.076990504998543, .upper = -1.1633973676509815},
                                       {.lower = -7.462781446457397, .upper = -5.915736162757465},
                                       {.lower = 4.458217987640197, .upper = 4.458217987640197}};
    const std::vector<Row> rows{
        {.function = {.linear = {0.36695508863506299, 0.14746994863010379, 0.0}, .quadratic = {}},
         .bound = {.lower = -kInfinity, .upper = -3.662438294809263}},
        {.function = {.linear = {9.2743488978971964, -7.7231490271839576, 0.0}, .quadratic = {}},
         .bound = {.lower = -24.346188492250114, .upper = -24.346188492250114}},
        {.function = {.linear = {-24.88635968147122, 17.695839963577427, -0.13951662540874457},
                      .quadratic = {}},
         .bound = {.lower = 82.74803001619894, .upper = 82.74803001619894}},
        {.function = {.linear = {16479.332417606875, 52915.576093384931, 0.0}, .quadratic = {}},
         .bound = {.lower = -440274.46014973015, .upper = -440274.46014973015}}};
    const Function objective{.linear = {-2.6853871984783506, -0.21054273835986487, 0.0},
                             .quadratic = {}};
    return {objective, variables, rows};
}

Quadratic clash()
{
    const std::vector<Bound> variables(2, {.lower = 0.0, .upper = 10.0});
    const std::vector<Row> rows{{.function = {.linear = {1.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = 3.0, .upper = 3.0}},
                                {.function = {.linear = {1.0, -1.0}, .quadratic = {}},
                                 .bound = {.lower = 1.0, .upper = 1.0}},
                                {.function = {.linear = {3.0, 2.0}, .quadratic = {}},
                                 .bound = {.lower = 9.0, .upper = 9.0}}};
    return {{.linear = {-1.0, -1.0}, .quadratic = {}}, variables, rows};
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

Quadratic tables()
{
    constexpr std::size_t kWidth = 12;
    constexpr std::size_t kFlows = 8;
    const std::vector<Real> targets{3.0, 0.0, 0.0, 1.0};
    Function objective{.linear = std::vector<Real>(kWidth),
                       .quadratic = std::vector<Real>(kWidth * kWidth)};
    std::vector<Row> rows;
    for (std::size_t k = 0; k < kFlows; ++k)
    {
        const std::size_t half = k / 4 * 4;
        const std::size_t left = half + k / 2 % 2;
        const std::size_t right = half + 2 + k % 2;
        Function function{.linear = std::vector<Real>(kWidth),
                          .quadratic = std::vector<Real>(kWidth * kWidth)};
        function.linear[kFlows + k % 4] = -1.0;
        function.quadratic[left * kWidth + right] = 1.0;
        function.quadratic[right * kWidth + left] = 1.0;
        rows.push_back({.function = function, .bound = {.lower = 0.0, .upper = 0.0}});
        objective.quadratic[k * kWidth + k] = 0.1;
        objective.linear[k] = -0.1;
    }
    for (std::size_t k = 0; k < targets.size(); ++k)
    {
        const std::size_t flow = kFlows + k;
        objective.quadratic[flow * kWidth + flow] = 1.0;
        objective.linear[flow] = -targets[k];
    }
    const std::vector<Bound> variables(kWidth, {.lower = 0.0, .upper = 10.0});
    return {objective, variables, rows};
}

Quadratic flat()
{
    const std::vector<Bound> variables(2, {.lower = -kInfinity, .upper = kInfinity});
    return {{.linear = {0.0, 0.0}, .quadratic = {1.0, 0.0, 0.0, 0.0}}, variables, {}};
}

Quadratic inexact()
{
    const std::vector<Bound> variables(2, {.lower = -kInfinity, .upper = kInfinity});
    const Row row{.function = {.linear = {0.1, 0.2}, .quadratic = {}},
                  .bound = {.lower = 0.3, .upper = 0.3, .own = {.absolute = 0.0, .relative = 0.0}}};
    return {{.linear = {0.0, 0.0}, .quadratic = {}}, variables, std::vector<Row>{row}};
}

Quadratic faint()
{
    constexpr Real kFaint = 1e-7;
    constexpr Real kBand = 1e-12;
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity}};
    const Row row{.function = {.linear = {-2.0 * kFaint}, .quadratic = {2.0 * kFaint}},
                  .bound = {.lower = -kInfinity,
                            .upper = -kFaint - 2.0 * kBand,
                            .own = {.absolute = kBand, .relative = 0.0}}};
    return {{.linear = {1e-3}, .quadratic = {}}, variables, std::vector<Row>{row}};
}

Quadratic receding(Real side)
{
    const Function product{.linear = {0.0, 0.0}, .quadratic = {0.0, 1.0, 1.0, 0.0}};
    const std::vector<Row> rows{{.function = product, .bound = {.lower = 1.0, .upper = 1.0}},
                                {.function = {.linear = {0.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = -kInfinity, .upper = side}}};
    const std::vector<Bound> variables(2, {.lower = -kInfinity, .upper = kInfinity});
    return {{.linear = {0.0, 0.0}, .quadratic = {}}, variables, rows};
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
