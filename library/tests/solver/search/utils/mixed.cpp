#include "mixed.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "model/model.hpp"
#include "models.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <span>
#include <utility>
#include <vector>

namespace biyos::test
{

namespace
{

void add_linear(std::span<const Real> coefficients, std::vector<LinearTerm> &terms)
{
    for (std::size_t j = 0; j < coefficients.size(); ++j)
    {
        if (!identical(coefficients[j], 0.0))
        {
            terms.push_back({.variable = to_index(j), .coefficient = coefficients[j]});
        }
    }
}

void add_squares(std::span<const Real> coefficients, std::vector<QuadraticTerm> &terms)
{
    for (std::size_t j = 0; j < coefficients.size(); ++j)
    {
        if (!identical(coefficients[j], 0.0))
        {
            const Index column = to_index(j);
            terms.push_back({.row = column, .column = column, .coefficient = coefficients[j]});
        }
    }
}

void add_function(const Mixed &mixed, std::size_t function, Model &model)
{
    const bool objective = function == 0;
    const std::span<const Real> linear =
        objective ? std::span(mixed.linear) : std::span(mixed.rows[function - 1].linear);
    const std::span<const Real> squares =
        objective ? std::span(mixed.squares) : std::span(mixed.rows[function - 1].squares);
    std::vector<LinearTerm> terms;
    add_linear(linear, terms);
    const std::array<Offset, 2> starts{0, to_offset(terms.size())};
    model.add_functions(std::array{0.0}, starts, std::move(terms));
    std::vector<QuadraticTerm> products;
    add_squares(squares, products);
    if (!products.empty())
    {
        const std::array<Offset, 2> spans{0, to_offset(products.size())};
        model.add_quadratic_terms(std::array{to_index(function)}, spans, std::move(products));
    }
}

}

Variable integer(Real lower, Real upper) noexcept
{
    return {.kind = VariableKind::Integer, .lower = lower, .upper = upper};
}

Variable binary() noexcept
{
    return {.kind = VariableKind::Binary, .lower = 0.0, .upper = 1.0};
}

Mixed bowl()
{
    return {.columns = {integer(0.0, 4.0), continuous(0.0, 4.0)},
            .linear = {-2.8, -4.6},
            .squares = {1.0, 1.0},
            .rows = {{.linear = {1.0, 1.0}, .squares = {}, .lower = -kInfinity, .upper = 5.0}},
            .sense = ObjectiveSense::Minimize};
}

Mixed sliding(Real slide, Real price)
{
    return {.columns = {integer(0.0, 4.0), continuous(0.0, 200.0)},
            .linear = {price - 2.0 - 2.0 * slide, -price},
            .squares = {1.0, 0.0},
            .rows = {{.linear = {-1.0, 1.0}, .squares = {}, .lower = -kInfinity, .upper = 100.0}},
            .sense = ObjectiveSense::Minimize};
}

Mixed bent()
{
    Mixed mixed = sliding();
    mixed.linear = {-0.99 - 2.0 * kSlide, 0.0};
    mixed.squares = {1.0, -0.005};
    return mixed;
}

Mixed stepped(Mixed mixed)
{
    mixed.columns.insert(mixed.columns.end(), {binary(), binary()});
    mixed.linear.insert(mixed.linear.end(), {1.0, 1.5});
    mixed.squares.insert(mixed.squares.end(), {0.0, 0.0});
    mixed.rows.push_back(
        {.linear = {0.0, 0.0, 2.0, 2.0}, .squares = {}, .lower = 1.2, .upper = kInfinity});
    return mixed;
}

Mixed negated(Mixed mixed)
{
    std::ranges::transform(mixed.linear, mixed.linear.begin(), std::negate());
    std::ranges::transform(mixed.squares, mixed.squares.begin(), std::negate());
    mixed.sense = ObjectiveSense::Maximize;
    return mixed;
}

Model built(const Mixed &mixed)
{
    Model model;
    model.add_variables(mixed.columns);
    for (std::size_t function = 0; function <= mixed.rows.size(); ++function)
    {
        add_function(mixed, function, model);
    }
    std::vector<Constraint> constraints;
    for (std::size_t i = 0; i < mixed.rows.size(); ++i)
    {
        const Mixed::Row &row = mixed.rows[i];
        constraints.push_back(
            {.function = to_index(i + 1), .lower = row.lower, .upper = row.upper});
    }
    model.add_constraints(constraints);
    add_objective(model, 0, mixed.sense);
    return model;
}

Model relaxed(Model model, std::span<const Real> lower, std::span<const Real> upper)
{
    std::vector<Index> indices;
    std::vector<Variable> columns;
    for (std::size_t j = 0; j < lower.size(); ++j)
    {
        indices.push_back(to_index(j));
        columns.push_back(continuous(lower[j], upper[j]));
    }
    model.set_variables(indices, columns);
    return model;
}

}
