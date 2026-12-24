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

Offset square(Model &model, Offset node)
{
    return model.add_node(BIYOS_OP_CPOW, std::array{node}, std::array{2.0});
}

Offset difference(Model &model, Offset left, Offset right)
{
    return model.add_node(BIYOS_OP_SUM, std::array{left, right}, std::array{0.0, 1.0, -1.0});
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
