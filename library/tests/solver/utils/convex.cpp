#include "convex.hpp"

#include "biyos/biyos.h"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "formula.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "random.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <utility>
#include <vector>

namespace biyos::test
{

namespace
{

constexpr std::size_t kColumns = 3;
constexpr std::size_t kRows = 3;
constexpr std::size_t kTerms = 2;
constexpr Real kClear = 0.1;
constexpr Real kSlack = 1e-9;

using Vector = std::array<Real, kColumns>;

enum class Shape
{
    Exp,
    Square,
    Barrier,
    Entropy,
    Abs,
    Hinge,
};

constexpr std::array kShapes{Shape::Exp,
                             Shape::Square,
                             Shape::Barrier,
                             Shape::Entropy,
                             Shape::Abs,
                             Shape::Hinge};

struct Term
{
    Shape shape;
    Real weight;
    Vector slopes;
    Real shift;
};

using Curve = std::array<Term, kTerms>;

Real between(Engine &engine, Real lower, Real upper)
{
    return lower + (upper - lower) * unit(engine);
}

Real argument_of(const Term &term, const Vector &x)
{
    return std::inner_product(x.begin(), x.end(), term.slopes.begin(), term.shift);
}

Real value_of(const Term &term, const Vector &x)
{
    const Real u = argument_of(term, x);
    switch (term.shape)
    {
    case Shape::Exp:
        return term.weight * std::exp(u);
    case Shape::Square:
        return term.weight * u * u;
    case Shape::Barrier:
        return -term.weight * std::log(u);
    case Shape::Entropy:
        return term.weight * u * std::log(u);
    case Shape::Abs:
        return term.weight * std::abs(u);
    case Shape::Hinge:
        return term.weight * (std::max)(u, 0.0);
    }
    return 0.0;
}

Real slope_of(const Term &term, const Vector &x)
{
    const Real u = argument_of(term, x);
    switch (term.shape)
    {
    case Shape::Exp:
        return term.weight * std::exp(u);
    case Shape::Square:
        return term.weight * 2.0 * u;
    case Shape::Barrier:
        return -term.weight / u;
    case Shape::Entropy:
        return term.weight * (std::log(u) + 1.0);
    case Shape::Abs:
        return std::copysign(term.weight, u);
    case Shape::Hinge:
        return u > 0.0 ? term.weight : 0.0;
    }
    return 0.0;
}

Offset body_of(Model &model, const Term &term, Offset u)
{
    switch (term.shape)
    {
    case Shape::Exp:
        return unary(model, BIYOS_OP_EXP, u);
    case Shape::Square:
        return power(model, u, 2.0);
    case Shape::Barrier:
        return unary(model, BIYOS_OP_NEG, unary(model, BIYOS_OP_LOG, u));
    case Shape::Entropy:
        return unary(model, BIYOS_OP_ENT, u);
    case Shape::Abs:
        return unary(model, BIYOS_OP_ABS, u);
    case Shape::Hinge:
        return combined(model, BIYOS_OP_MAX, {u, constant(model, 0.0)});
    }
    return u;
}

bool positive(Shape shape)
{
    return shape == Shape::Barrier || shape == Shape::Entropy;
}

Term draw_term(Engine &engine)
{
    Term term{
        .shape = kShapes[pick(engine, kShapes.size())],
        .weight = between(engine, 0.1, 2.0),
        .slopes = {},
        .shift = between(engine, -1.0, 1.0),
    };
    Real reach = kClear;
    for (Real &slope : term.slopes)
    {
        slope = between(engine, -1.0, 1.0);
        reach += kReach * std::abs(slope);
    }
    term.shift = positive(term.shape) ? reach + unit(engine) : term.shift;
    return term;
}

Curve draw_curve(Engine &engine)
{
    Curve curve;
    for (Term &term : curve)
    {
        term = draw_term(engine);
    }
    return curve;
}

Real value_of(const Curve &curve, const Vector &x)
{
    return value_of(curve[0], x) + value_of(curve[1], x);
}

void add_slopes(const Curve &curve, const Vector &x, Real factor, Vector &total)
{
    for (const Term &term : curve)
    {
        const Real slope = factor * slope_of(term, x);
        for (std::size_t j = 0; j < kColumns; ++j)
        {
            total[j] += slope * term.slopes[j];
        }
    }
}

Offset root_of(Model &model, const Curve &curve, Real sign, Nodes x)
{
    std::array<Offset, kTerms> bodies{};
    for (std::size_t k = 0; k < kTerms; ++k)
    {
        const Term &term = curve[k];
        const auto &a = term.slopes;
        const Offset u = affine(model, term.shift, {x[0], x[1], x[2]}, {a[0], a[1], a[2]});
        bodies[k] = body_of(model, term, u);
    }
    return affine(model,
                  0.0,
                  {bodies[0], bodies[1]},
                  {sign * curve[0].weight, sign * curve[1].weight});
}

class Builder
{
  public:
    explicit Builder(Engine &engine) : engine_(engine), edge_(pick(engine, 2 * kColumns))
    {
        model_.add_variables(std::vector(kColumns, continuous(-kReach, kReach)));
        for (std::size_t j = 0; j < kColumns; ++j)
        {
            nodes_.push_back(model_.add_variable_node(to_index(j)));
            const Real x = between(engine_, -kReach, kReach);
            x_[j] = j == edge_ ? std::copysign(kReach, x) : x;
        }
    }

    Drawn build(ObjectiveSense sense)
    {
        const Real sign = sense == ObjectiveSense::Minimize ? 1.0 : -1.0;
        const Curve curve = draw_curve(engine_);
        Vector residual{};
        add_slopes(curve, x_, 1.0, residual);
        const Index objective = add_function(curve, sign);
        for (std::size_t i = 0; i < kRows; ++i)
        {
            add_row(residual);
        }
        settle(residual);
        Real optimum = value_of(curve, x_);
        for (std::size_t j = 0; j < kColumns; ++j)
        {
            optimum -= residual[j] * x_[j];
            residual[j] *= -sign;
        }
        add_linear(objective, residual);
        add_objective(model_, objective, sense);
        return {
            .model = std::move(model_),
            .x = {x_.begin(), x_.end()},
            .rows = std::move(rows_),
            .optimum = optimum,
        };
    }

  private:
    Index add_function(const Curve &curve, Real sign)
    {
        const Index function = model_.n_functions();
        model_.add_functions(std::array{0.0}, std::array<Offset, 2>{0, 0}, {});
        model_.attach_expressions(std::array{function},
                                  std::array{root_of(model_, curve, sign, nodes_)});
        return function;
    }

    void add_row(Vector &residual)
    {
        const Curve curve = draw_curve(engine_);
        const bool convex = pick(engine_, 2) == 0;
        const Real price = between(engine_, 0.0, 2.0);
        const Real side = value_of(curve, x_) + kSlack;
        const Index function = add_function(curve, convex ? 1.0 : -1.0);
        model_.add_constraints(std::array{Constraint{
            .function = function,
            .lower = convex ? -kInfinity : -side,
            .upper = convex ? side : kInfinity,
        }});
        rows_.push_back(convex ? -price : price);
        add_slopes(curve, x_, price, residual);
    }

    void settle(Vector &residual)
    {
        if (edge_ < kColumns)
        {
            residual[edge_] += std::copysign(unit(engine_), x_[edge_]);
        }
    }

    void add_linear(Index objective, const Vector &costs)
    {
        for (std::size_t j = 0; j < kColumns; ++j)
        {
            model_.add_linear_terms(std::array{objective},
                                    std::array<Offset, 2>{0, 1},
                                    {{.variable = to_index(j), .coefficient = costs[j]}});
        }
    }

    Engine &engine_;
    std::size_t edge_;
    Model model_;
    std::vector<Offset> nodes_;
    Vector x_{};
    std::vector<Real> rows_;
};

}

Drawn draw_convex(Engine &engine, ObjectiveSense sense)
{
    return Builder(engine).build(sense);
}

}
