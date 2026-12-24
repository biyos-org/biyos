#include "values.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "exact.hpp"
#include "expr/forms/terms.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "model/model.hpp"
#include "relax/extended/columns.hpp"

#include <cstddef>
#include <span>
#include <stdexcept>
#include <variant>
#include <vector>

namespace biyos::test
{

using relax::Columns;
using relax::Definition;
using relax::Form;
using relax::Pair;

namespace
{

Exact value_of(std::span<const LinearTerm> terms, const Point &x)
{
    Exact value;
    for (const LinearTerm &term : terms)
    {
        value += Exact(term.coefficient) * x[to_size(term.variable)];
    }
    return value;
}

Exact value_of(const Form &form, const Point &x)
{
    Exact value = value_of(form.terms, x);
    value += Exact(form.constant);
    return value;
}

Exact value_of(const Graph &graph, Offset node, const Point &x);

Exact sum_of(const Graph &graph, Offset node, const Point &x)
{
    Exact value(graph.constant(node));
    for (std::size_t k = 0; k < graph.children(node).size(); ++k)
    {
        const Exact child = value_of(graph, graph.children(node)[k], x);
        value += Exact(graph.coefficients(node)[k]) * child;
    }
    return value;
}

Exact product_of(const Graph &graph, Offset node, const Point &x)
{
    Exact value(graph.constant(node));
    for (const Offset child : graph.children(node))
    {
        value = value * value_of(graph, child, x);
    }
    return value;
}

Exact value_of(const Graph &graph, Offset node, const Point &x)
{
    const Operator op = graph.op(node);
    if (op == Operator::Constant)
    {
        return Exact(graph.constant(node));
    }
    if (op == Operator::Variable)
    {
        return x[to_size(graph.variable(node))];
    }
    if (op == Operator::Sum)
    {
        return sum_of(graph, node, x);
    }
    if (op == Operator::Product)
    {
        return product_of(graph, node, x);
    }
    const Exact child = value_of(graph, graph.children(node).front(), x);
    if (op == Operator::Negation)
    {
        return Exact(-1.0) * child;
    }
    if (op == Operator::ConstantPower)
    {
        return child * child;
    }
    throw std::logic_error("no exact value for this operator");
}

}

Exact value_of(const Model &model, Index function, const Point &x)
{
    Exact value = value_of(model.linear_terms(function, function + 1), x);
    value += Exact(model.constant(function));
    for (const QuadraticTerm &term : model.quadratic_terms(function, function + 1))
    {
        value += Exact(term.coefficient) * x[to_size(term.row)] * x[to_size(term.column)];
    }
    const Offset root = model.roots(function, function + 1).front();
    if (root != kNoRoot)
    {
        value += value_of(model.graph(), root, x);
    }
    return value;
}

Point lifted(const Columns &columns, std::span<const Real> users)
{
    Point x(users.begin(), users.end());
    for (const Definition &definition : columns.definitions())
    {
        const Pair *pair = std::get_if<Pair>(&definition);
        x.push_back(pair != nullptr ? x[to_size(pair->row)] * x[to_size(pair->column)]
                                    : value_of(std::get<Form>(definition), x));
    }
    return x;
}

bool within(const Exact &value, Real lower, Real upper)
{
    const auto above = [&](Real side)
    {
        Exact gap = value;
        gap += Exact(-side);
        return gap.sign();
    };
    return (!bounded(lower) || above(lower) >= 0) && (!bounded(upper) || above(upper) <= 0);
}

bool satisfied(const Model &model, Index row, const Point &point)
{
    const auto [function, lower, upper] = model.constraint(row);
    return within(value_of(model, function, point), lower, upper);
}

bool holds(const Model &model, Index first, const Point &point)
{
    bool held = true;
    for (Index row = first; row < model.n_constraints(); ++row)
    {
        held = held && satisfied(model, row, point);
    }
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        const Variable &column = model.variable(j);
        held = held && within(point[to_size(j)], column.lower, column.upper);
    }
    return held;
}

}
