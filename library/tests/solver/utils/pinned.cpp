#include "pinned.hpp"

#include "biyos/biyos.h"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "equilibrium.hpp"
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

void cap(Model &model, Offset root, Real upper)
{
    model.attach_expressions(std::array<Index, 1>{1}, std::array{root});
    model.add_constraints(
        std::array{Constraint{.function = 1, .lower = -kInfinity, .upper = upper}});
    add_objective(model, 0, ObjectiveSense::Minimize);
}

}

std::vector<Variable> pinned_at(const std::vector<Real> &point)
{
    std::vector<Variable> variables;
    for (const Real value : point)
    {
        variables.push_back(continuous(value, value));
    }
    return variables;
}

Polynomial separable(const std::vector<Real> &linear, const std::vector<Real> &squares)
{
    Polynomial polynomial;
    for (std::size_t j = 0; j < linear.size(); ++j)
    {
        const Index index = to_index(j);
        polynomial.linear.push_back({.variable = index, .coefficient = linear[j]});
        polynomial.quadratic.push_back({.row = index, .column = index, .coefficient = squares[j]});
    }
    return polynomial;
}

Polynomial weighted(const std::vector<Real> &linear)
{
    Polynomial polynomial;
    for (std::size_t j = 0; j < linear.size(); ++j)
    {
        polynomial.linear.push_back({.variable = to_index(j), .coefficient = linear[j]});
    }
    return polynomial;
}

Row weighing(const std::vector<Real> &linear, Real lower, Real upper)
{
    return {.function = weighted(linear), .lower = lower, .upper = upper};
}

Equilibrium origin()
{
    return {
        .variables = pinned_at({0.0, 0.0, 0.0, 0.0}),
        .objective = separable(
            kSlopes,
            {1.3230967257644408, 1.4461814713188574, 1.1455968332959185, 1.1166738578355593}),
        .rows = {{.function = weighted({-0.29591905282247932,
                                        -0.97638716300907347,
                                        -0.70723962007617436,
                                        0.28014689746309673}),
                  .lower = -kInfinity,
                  .upper = 1.5573922581247575}},
    };
}

Equilibrium leaf(const std::vector<Real> &point)
{
    return {
        .variables = pinned_at(point),
        .objective = separable(
            {2.1582017089177343, 1.5939651652073878, -0.43220063308259427, -0.2583956831819183},
            {-0.14774904519654558, -1.5208350968898383, -1.4088498542653349, -1.1158826418439927}),
        .sense = ObjectiveSense::Maximize,
        .rows = {{.function = weighted(kPlane), .lower = kLevel, .upper = kLevel}},
    };
}

Equilibrium sum(const std::vector<Row> &rows)
{
    return {.variables = pinned_at({1.0, 1.0}), .objective = variable(0), .rows = rows};
}

Row above(Real side)
{
    return {.function = weighted({1.0, 1.0}), .lower = side, .upper = kInfinity};
}

Row below(Real side)
{
    return {.function = weighted({1.0, 1.0}), .lower = -kInfinity, .upper = side};
}

Row saddle(Real lower, Real upper)
{
    return {.function = separable({0.0, 0.0}, {1.0, -1.0}), .lower = lower, .upper = upper};
}

Model shaped(int operation, Real at, Real upper, const std::vector<Real> &values)
{
    Model model;
    model.add_variables(std::array{continuous(at, at)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 1, 1},
                        {{.variable = 0, .coefficient = 1.0}});
    const std::array x{model.add_variable_node(0)};
    cap(model, model.add_node(operation, x, values), upper);
    return model;
}

Model chained(const std::vector<int> &operations, Real factor, Real at, Real upper)
{
    Model model;
    model.add_variables(std::array{continuous(at, at)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 1, 1},
                        {{.variable = 0, .coefficient = 1.0}});
    const std::array x{model.add_variable_node(0)};
    Offset root = model.add_node(BIYOS_OP_SUM, x, std::array{0.0, factor});
    for (const int operation : operations)
    {
        root = model.add_node(operation, std::array{root}, {});
    }
    cap(model, root, upper);
    return model;
}

Model sloped(int operation, Real at)
{
    Model model;
    model.add_variables(std::array{continuous(at, at)});
    model.add_functions(std::array{0.0}, std::array<Offset, 2>{0, 0}, {});
    const std::array x{model.add_variable_node(0)};
    const std::array root{model.add_node(operation, x, {})};
    model.attach_expressions(std::array<Index, 1>{0}, root);
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model buried(Real at, Real light)
{
    Model model;
    model.add_variables(std::array{continuous(light, light), continuous(at, at)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 1, 1},
                        {{.variable = 0, .coefficient = 1.0}});
    const std::array x{model.add_variable_node(0), model.add_variable_node(1)};
    const Offset small = model.add_node(BIYOS_OP_ABS, std::array{x[0]}, {});
    const Offset large = model.add_node(BIYOS_OP_ABS, std::array{x[1]}, {});
    const Offset sum = model.add_node(BIYOS_OP_SUM,
                                      std::array{large, small, large},
                                      std::array{0.0, 1.0, 1.0, -1.0});
    cap(model, sum, 0.0);
    return model;
}

Model called(int *status, Real at)
{
    Model model = punctured(status);
    model.set_variables(std::array<Index, 1>{0}, std::array{continuous(at, at)});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model covered(Real upper)
{
    Model model = punctured(nullptr);
    add_objective(model, 0, ObjectiveSense::Minimize);
    model.add_constraints(
        std::array{Constraint{.function = 0, .lower = -kInfinity, .upper = upper}});
    return model;
}

Equilibrium matched(Real level, const std::vector<Row> &rows)
{
    Equilibrium problem = sum(rows);
    problem.relations = {{.function = variable(0), .lower = level, .upper = level}};
    return problem;
}

}
