#include "equilibrium.hpp"

#include "core/numbers.hpp"
#include "expr/forms/terms.hpp"
#include "model/model.hpp"
#include "models.hpp"

#include <array>
#include <cstddef>
#include <vector>

namespace biyos::test
{

namespace
{

Index add_function(Model &model, const Polynomial &polynomial)
{
    const Index function = model.n_functions();
    const std::array<Offset, 2> linear{0, static_cast<Offset>(polynomial.linear.size())};
    model.add_functions(std::array{polynomial.constant}, linear, polynomial.linear);
    if (!polynomial.quadratic.empty())
    {
        const std::array<Offset, 2> quadratic{0, static_cast<Offset>(polynomial.quadratic.size())};
        model.add_quadratic_terms(std::array{function}, quadratic, polynomial.quadratic);
    }
    return function;
}

void add_row(Model &model, const Row &row)
{
    const Index function = add_function(model, row.function);
    model.add_constraints(
        std::array{Constraint{.function = function, .lower = row.lower, .upper = row.upper}});
}

void add_relation(Model &model, const Relation &relation)
{
    const Index function = add_function(model, relation.function);
    const Index multiplier = add_function(model, relation.multiplier);
    model.add_complements(std::array{Complement{.function = function,
                                                .lower = relation.lower,
                                                .upper = relation.upper,
                                                .multiplier = multiplier}});
}

}

Polynomial variable(Index index)
{
    return {.linear = {{.variable = index, .coefficient = 1.0}}};
}

Polynomial distance(const std::vector<Real> &target)
{
    Polynomial squares;
    for (std::size_t j = 0; j < target.size(); ++j)
    {
        const Index index = to_index(j);
        squares.constant += target[j] * target[j];
        squares.linear.push_back({.variable = index, .coefficient = -2.0 * target[j]});
        squares.quadratic.push_back({.row = index, .column = index, .coefficient = 1.0});
    }
    return squares;
}

Model model_of(const Equilibrium &problem)
{
    Model model;
    model.add_variables(problem.variables);
    add_objective(model, add_function(model, problem.objective), problem.sense);
    for (const Row &row : problem.rows)
    {
        add_row(model, row);
    }
    for (const Relation &relation : problem.relations)
    {
        add_relation(model, relation);
    }
    return model;
}

}
