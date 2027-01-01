#include "far.hpp"

#include "biyos/biyos.h"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "equilibrium.hpp"
#include "formula.hpp"
#include "model/expressions/callbacks.hpp"
#include "model/model.hpp"
#include "models.hpp"

#include <array>
#include <cmath>
#include <span>
#include <vector>

namespace biyos::test
{

namespace
{

void attach(Model &model,
            Index variable,
            const auto &value,
            const auto &slope,
            const auto &curvature)
{
    const std::array<Index, 1> objective{0};
    const std::array inputs{variable};
    const Index callback = model.add_callback(objective, inputs, nullptr);
    model.set_callback_function(callback, value);
    model.set_callback_jacobian(callback, objective, inputs, slope);
    model.set_callback_hessian(callback, inputs, inputs, curvature);
}

}

Scene::Scene(const Steep &steep)
{
    const Index x = add(continuous(0.0, 10.0), 1.0);
    const Index y = add(continuous(0.0, 10.0), 1.0);
    earn(x, steep.slope);
    earn(y, 2.0 * steep.slope);
    limit({.function = {.linear = {{.variable = x, .coefficient = 1.0},
                                   {.variable = y, .coefficient = 1.0}}},
           .lower = 1.0});
    for (Index k = 0; k < steep.fixed; ++k)
    {
        add(continuous(1.0, 1.0), 1.0);
    }
}

Index Scene::add(const Variable &variable, Real start)
{
    problem_.variables.push_back(variable);
    start_.push_back(start);
    return to_index(start_.size()) - 1;
}

Index Scene::free(Real start)
{
    return add(continuous(-kInfinity, kInfinity), start);
}

void Scene::earn(Index variable, Real weight)
{
    problem_.objective.linear.push_back({.variable = variable, .coefficient = weight});
}

void Scene::limit(const Row &row)
{
    problem_.rows.push_back(row);
}

void Scene::relate(const Relation &relation)
{
    problem_.relations.push_back(relation);
}

void Scene::apart(Real size)
{
    const Index a = add(continuous(2.0 * size, 4.0 * size), 3.0 * size);
    const Index b = add(continuous(0.0, size), 0.5 * size);
    limit({.function = {.linear = {{.variable = a, .coefficient = 1.0},
                                   {.variable = b, .coefficient = -1.0}}}});
}

void Scene::balance(Real size)
{
    const Index a = add(continuous(2.0 * size, 4.0 * size), 3.0 * size);
    const Index b = add(continuous(0.0, size), 0.5 * size);
    const Index c = add(continuous(size, 4.0 * size), 2.5 * size);
    limit({.function = {.linear = {{.variable = a, .coefficient = 1.0},
                                   {.variable = b, .coefficient = -1.0},
                                   {.variable = c, .coefficient = -1.0}}},
           .upper = 0.0});
}

Model Scene::model() const
{
    return model_of(problem_);
}

const std::vector<Real> &Scene::start() const noexcept
{
    return start_;
}

void add_wells(Model &model, Index function, Index variable)
{
    const Offset w = model.add_variable_node(variable);
    const Offset node = affine(model,
                               0.0,
                               {power(model, w, 4.0), power(model, w, 3.0), power(model, w, 2.0)},
                               {0.25, -4.0 / 3.0, 1.5});
    model.attach_expressions(std::array{function}, std::array{node});
}

void add_logarithm(Model &model, Index function, Index variable)
{
    const Offset t = model.add_variable_node(variable);
    const Offset node = affine(model, 0.0, {t, unary(model, BIYOS_OP_LOG, t)}, {1.0, -1.0});
    model.attach_expressions(std::array{function}, std::array{node});
}

void add_root(Model &model, Index function, Index variable)
{
    const Offset t = model.add_variable_node(variable);
    const Offset node = unary(model, BIYOS_OP_SQRT, affine(model, 1.0, {t}, {-1.0}));
    model.attach_expressions(std::array{function}, std::array{node});
}

void add_power(Model &model, Index variable, Real exponent)
{
    const auto value = [exponent](const Request &request, std::span<Real> out, void *)
    {
        const Real x = request.x[0];
        out[0] = (x - 2.0) * (x - 2.0) + std::pow(std::abs(x), exponent);
        return 0;
    };
    const auto slope = [exponent](const Request &request, std::span<Real> out, void *)
    {
        const Real x = request.x[0];
        out[0] = 2.0 * (x - 2.0);
        out[0] += std::copysign(exponent * std::pow(std::abs(x), exponent - 1.0), x);
        return 0;
    };
    const auto curvature = [exponent](const Request &request, std::span<Real> out, void *)
    {
        const Real power = std::pow(std::abs(request.x[0]), exponent - 2.0);
        out[0] = request.w[0] * (2.0 + exponent * (exponent - 1.0) * power);
        return 0;
    };
    attach(model, variable, value, slope, curvature);
}

void add_outputs(Model &model, Index variable, const std::array<Real, 3> &outputs)
{
    const auto constant = [](Real output)
    {
        return [output](const Request &, std::span<Real> out, void *)
        {
            out[0] = output;
            return 0;
        };
    };
    attach(model, variable, constant(outputs[0]), constant(outputs[1]), constant(outputs[2]));
}

}
