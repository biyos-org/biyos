#include "builders.hpp"

#include "biyos/biyos.h"
#include "core/numbers.hpp"
#include "expr/forms/terms.hpp"
#include "model/model.hpp"

#include <array>
#include <vector>

namespace biyos::test
{

Variable continuous(Real lower, Real upper) noexcept
{
    return {.kind = VariableKind::Continuous, .lower = lower, .upper = upper};
}

Model plane()
{
    Model model;
    model.add_variables(std::array{continuous(-1.0, 1.0), continuous(-1.0, 1.0)});
    return model;
}

Index add_function(Model &model, const Linear &linear, const Quadratic &quadratic)
{
    const Index function = model.n_functions();
    const std::array<Index, 1> functions{function};
    const std::array<Offset, 2> linear_starts{0, to_offset(linear.size())};
    model.add_functions(std::array{0.0}, linear_starts, linear);
    const std::array<Offset, 2> quadratic_starts{0, to_offset(quadratic.size())};
    model.add_quadratic_terms(functions, quadratic_starts, quadratic);
    return function;
}

Index add_expression(Model &model, Offset root, const Quadratic &quadratic)
{
    const Index function = add_function(model, {}, quadratic);
    model.attach_expressions(std::array{function}, std::array{root});
    return function;
}

Offset leaf(Model &model, Index variable)
{
    return model.add_variable_node(variable);
}

Offset sum(Model &model, Real constant, const Addends &addends)
{
    std::vector<Offset> nodes;
    std::vector<Real> payload{constant};
    for (const auto &[node, coefficient] : addends)
    {
        nodes.push_back(node);
        payload.push_back(coefficient);
    }
    return model.add_node(BIYOS_OP_SUM, nodes, payload);
}

Offset shifted(Model &model, Index variable)
{
    return sum(model, 1.0, {{leaf(model, variable), 1.0}});
}

Offset product(Model &model, const std::vector<Offset> &factors, Real scale)
{
    return model.add_node(BIYOS_OP_PROD, factors, std::array{scale});
}

Offset power(Model &model, Offset node, Real exponent)
{
    return model.add_node(BIYOS_OP_CPOW, std::array{node}, std::array{exponent});
}

Offset square(Model &model, Offset node)
{
    return power(model, node, 2.0);
}

Offset difference(Model &model, Offset left, Offset right)
{
    return sum(model, 0.0, {{left, 1.0}, {right, -1.0}});
}

void add_row(Model &model, Index function, Real lower, Real upper)
{
    model.add_constraints(
        std::array{Constraint{.function = function, .lower = lower, .upper = upper}});
}

void add_objective(Model &model, Index function, ObjectiveSense sense)
{
    Objective objective = default_objective(function, 0);
    objective.sense = sense;
    model.add_objectives(std::array{objective});
}

}
