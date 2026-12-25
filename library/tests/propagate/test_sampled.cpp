#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/text/text.hpp"
#include "expr/graph/node.hpp"
#include "fixture.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "operators.hpp"
#include "propagate/fbbt.hpp"
#include "random.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Band;
using biyos::Env;
using biyos::Evaluation;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::Offset;
using biyos::Operator;
using biyos::Real;
using biyos::text_of;
using biyos::Tolerances;
using biyos::Variable;
using biyos::VariableKind;
using biyos::test::Box;
using biyos::test::box_of;
using biyos::test::Engine;
using biyos::test::FbbtTest;
using biyos::test::pick;
using biyos::test::unit;

using Point = std::vector<Real>;
using Nodes = std::array<Offset, 3>;

constexpr Index kVariables = 3;
constexpr int kModels = 12;
constexpr int kPoints = 300;
constexpr int kDraws = 60;
constexpr int kTries = 8;
constexpr Real kReach = 4.0;
constexpr std::array kExponents{2.0, 3.0, 0.5, 1.5, -1.0, -2.0};
constexpr std::array kSigned{0.5, 1.5, 2.0, 3.0};
constexpr std::array kKinks{-2.0, -0.5, 1.0, 3.0};
constexpr std::array kHeights{1.0, -1.0, 0.5, 2.0};
constexpr std::array kHalves{0.0, 0.5, -0.5};
constexpr std::array kSteps{0.0, 0.5, 2.0, 8.0, -0.5, -2.0, -8.0};

Real spread(Engine &engine)
{
    return kReach * (2.0 * unit(engine) - 1.0);
}

Real shifted(Engine &engine, const Tolerances &tolerances, std::span<const Real> steps, Real bound)
{
    if (!std::isfinite(bound))
    {
        return bound;
    }
    return bound + steps[pick(engine, steps.size())] * tolerances.allowance(bound, Band{});
}

Variable integer_of(Engine &engine, const Tolerances &tolerances, Real lower, Real upper)
{
    if (std::floor(upper) >= std::ceil(lower) && pick(engine, 2) == 0)
    {
        return biyos::test::integer(lower, upper);
    }
    const Real first = shifted(engine, tolerances, kHalves, std::round(lower));
    const Real last = shifted(engine, tolerances, kHalves, std::round(upper));
    return biyos::test::integer(first, last);
}

Variable column_of(Engine &engine, const Tolerances &tolerances)
{
    Real lower = spread(engine);
    Real upper = spread(engine);
    if (lower > upper)
    {
        std::swap(lower, upper);
    }
    lower = pick(engine, 6) == 0 ? -kInfinity : lower;
    upper = pick(engine, 6) == 0 ? kInfinity : upper;
    return pick(engine, 3) == 0 ? integer_of(engine, tolerances, lower, upper)
                                : biyos::test::continuous(lower, upper);
}

Offset condition(Model &model, int op, Offset left, Offset right)
{
    return model.add_node(op, std::array{left, right}, {});
}

Offset conditions(Model &model, int op, const Nodes &x)
{
    const Offset less = condition(model, BIYOS_OP_LT, x[0], x[1]);
    const Offset more = condition(model, BIYOS_OP_GE, x[1], x[2]);
    return model.add_node(op, std::array{less, more}, {});
}

Offset unary(Model &model, int op, const Nodes &x)
{
    return model.add_node(op, std::span(x).first(1), {});
}

Offset binary(Model &model, int op, const Nodes &x)
{
    return model.add_node(op, std::span(x).first(2), {});
}

Offset exponent(Model &model, int op, const Nodes &x, Engine &engine)
{
    const bool sign = op == BIYOS_OP_SPOW;
    const Real power =
        sign ? kSigned[pick(engine, kSigned.size())] : kExponents[pick(engine, kExponents.size())];
    return model.add_node(op, std::span(x).first(1), std::array{power});
}

Offset root_of(Model &model, Operator op, const Nodes &x, Engine &engine)
{
    const int code = static_cast<int>(op);
    switch (op)
    {
    case Operator::Constant:
        return model.add_node(code, {}, std::array{spread(engine)});
    case Operator::Variable:
        return x[0];
    case Operator::Sum:
        return model.add_node(
            code,
            x,
            std::array{spread(engine), spread(engine), spread(engine), spread(engine)});
    case Operator::Product:
        return model.add_node(code, x, std::array{spread(engine)});
    case Operator::ConstantPower:
    case Operator::SignPower:
        return exponent(model, code, x, engine);
    case Operator::Max:
    case Operator::Min:
        return model.add_node(code, x, {});
    case Operator::And:
    case Operator::Or:
        return conditions(model, code, x);
    case Operator::Not:
        return model.add_node(code, std::array{condition(model, BIYOS_OP_LT, x[0], x[1])}, {});
    case Operator::If:
        return model.add_node(code,
                              std::array{condition(model, BIYOS_OP_LT, x[0], x[1]), x[1], x[2]},
                              {});
    case Operator::PiecewiseLinear:
        return model.add_piecewise(model.add_piecewise_linear(kKinks, kHeights), x[0]);
    case Operator::Division:
    case Operator::Power:
    case Operator::Atan2:
    case Operator::LessEqual:
    case Operator::GreaterEqual:
    case Operator::Equal:
    case Operator::Less:
    case Operator::Greater:
    case Operator::NotEqual:
        return binary(model, code, x);
    case Operator::Negation:
    case Operator::Exp:
    case Operator::Log:
    case Operator::Sqrt:
    case Operator::Sin:
    case Operator::Cos:
    case Operator::Tan:
    case Operator::Abs:
    case Operator::Asin:
    case Operator::Acos:
    case Operator::Atan:
    case Operator::Sinh:
    case Operator::Cosh:
    case Operator::Tanh:
    case Operator::Asinh:
    case Operator::Acosh:
    case Operator::Atanh:
    case Operator::Entropy:
    case Operator::Erf:
        return unary(model, code, x);
    }
    return x[0];
}

Model model_of(Operator op, Engine &engine, const Tolerances &tolerances)
{
    Model model;
    for (Index j = 0; j < kVariables; ++j)
    {
        model.add_variables(std::array{column_of(engine, tolerances)});
    }
    Nodes x{};
    for (Index j = 0; j < kVariables; ++j)
    {
        x[biyos::to_size(j)] = model.add_variable_node(j);
    }
    const Offset root = root_of(model, op, x, engine);
    const biyos::test::Linear linear{{.variable = 2, .coefficient = spread(engine)}};
    const Index function = biyos::test::add_expression(model, root, linear);
    if (pick(engine, 2) == 0)
    {
        const Index column = biyos::to_index(pick(engine, 2));
        const biyos::test::Quadratic term{
            {.row = 0, .column = column, .coefficient = spread(engine)}};
        model.add_quadratic_terms(std::array{function}, std::array<Offset, 2>{0, 1}, term);
    }
    return model;
}

Real accepted(const Tolerances &tolerances, const Variable &column, Real whole)
{
    if (!tolerances.satisfies_lower(whole, column.lower))
    {
        return whole + 1.0;
    }
    return tolerances.satisfies_upper(whole, column.upper) ? whole : whole - 1.0;
}

Real inside(Engine &engine, const Tolerances &tolerances, const Variable &column)
{
    const Real lower = std::isfinite(column.lower) ? column.lower : -2.0 * kReach;
    const Real upper = std::isfinite(column.upper) ? column.upper : 2.0 * kReach;
    const Real value = lower + (upper - lower) * unit(engine);
    return column.kind == VariableKind::Integer ? accepted(tolerances, column, std::round(value))
                                                : value;
}

class Sampler
{
  public:
    Sampler(const Model &model,
            const Tolerances &tolerances,
            const Lookup &lookup,
            Evaluation &evaluation)
        : model_(model), tolerances_(tolerances), lookup_(lookup), evaluation_(evaluation),
          values_(biyos::to_size(model.n_functions()))
    {
    }

    Real value(const Point &x)
    {
        evaluation_.values(lookup_, x, values_, biyos::evaluation::Outputs::Unchecked);
        return values_[0];
    }

    bool feasible(const Point &x)
    {
        for (Index j = 0; j < model_.n_variables(); ++j)
        {
            const Variable &column = model_.variable(j);
            const Real at = x[biyos::to_size(j)];
            if (!tolerances_.satisfies(at, column.lower, column.upper, Band{}))
            {
                return false;
            }
        }
        const biyos::Constraint &row = model_.constraint(0);
        const Real f = value(x);
        return std::isfinite(f) && tolerances_.satisfies(f, row.lower, row.upper, Band{});
    }

  private:
    const Model &model_;
    const Tolerances &tolerances_;
    const Lookup &lookup_;
    Evaluation &evaluation_;
    std::vector<Real> values_;
};

std::optional<Point> reference(Engine &engine,
                               const Tolerances &tolerances,
                               const Model &model,
                               Sampler &sampler)
{
    for (int attempt = 0; attempt < kTries; ++attempt)
    {
        Point x;
        for (Index j = 0; j < model.n_variables(); ++j)
        {
            x.push_back(inside(engine, tolerances, model.variable(j)));
        }
        if (std::isfinite(sampler.value(x)))
        {
            return x;
        }
    }
    return std::nullopt;
}

Real value_at(Env &env, const Model &model, const Point &x)
{
    const Lookup lookup(env.options());
    const Tolerances tolerances(lookup);
    Evaluation evaluation(model, env.stream(), env.pool());
    return Sampler(model, tolerances, lookup, evaluation).value(x);
}

bool shift_sides(Model &model, Engine &engine, const Tolerances &tolerances, Real f)
{
    if (!std::isfinite(f))
    {
        return false;
    }
    const Real side = shifted(engine, tolerances, kSteps, f);
    const bool under = pick(engine, 2) == 0;
    biyos::test::add_row(model, 0, under ? -kInfinity : side, under ? side : kInfinity);
    return true;
}

void add_sides(Model &model, Engine &engine, Real f)
{
    const Real width = (1.0 + std::abs(f)) * unit(engine);
    const std::array<std::array<Real, 2>, 4> sides{
        {{f, f}, {f - width, f + width}, {f, kInfinity}, {-kInfinity, f}}};
    const std::array<Real, 2> side = sides[pick(engine, sides.size())];
    biyos::test::add_row(model, 0, side[0], side[1]);
}

Real near(Engine &engine, const Tolerances &tolerances, const Variable &column, Real bound)
{
    if (!std::isfinite(bound))
    {
        return inside(engine, tolerances, column);
    }
    if (column.kind == VariableKind::Integer)
    {
        return std::round(bound) + static_cast<Real>(pick(engine, 3)) - 1.0;
    }
    return shifted(engine, tolerances, kSteps, bound);
}

Real coordinate(Engine &engine,
                const Tolerances &tolerances,
                const Variable &column,
                Real lower,
                Real upper)
{
    const std::size_t choice = pick(engine, 3);
    if (choice == 0)
    {
        return near(engine, tolerances, column, lower);
    }
    if (choice == 1)
    {
        return near(engine, tolerances, column, upper);
    }
    return inside(engine, tolerances, column);
}

std::vector<Operator> operators()
{
    std::vector<Operator> all{Operator::PiecewiseLinear};
    for (int index = 0; index < biyos::test::n_operators(BIYOS_OP_CONST); ++index)
    {
        all.push_back(static_cast<Operator>(biyos::test::operator_code(BIYOS_OP_CONST, index)));
    }
    return all;
}

Point sample(Engine &engine, const Tolerances &tolerances, const Model &model, const Box &box)
{
    Point x(biyos::to_size(model.n_variables()));
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        const auto c = biyos::to_size(j);
        x[c] = coordinate(engine, tolerances, model.variable(j), box.lower[c], box.upper[c]);
    }
    return x;
}

int accepted_near(Env &env,
                  const Model &model,
                  const Tolerances &tolerances,
                  Engine &engine,
                  const Point &start)
{
    const Lookup lookup(env.options());
    Evaluation evaluation(model, env.stream(), env.pool());
    Sampler sampler(model, tolerances, lookup, evaluation);
    const Box bounds = box_of(model);
    int held = sampler.feasible(start) ? 1 : 0;
    for (int k = 0; k < kPoints; ++k)
    {
        held += sampler.feasible(sample(engine, tolerances, model, bounds)) ? 1 : 0;
    }
    return held;
}

std::optional<Index> outside(const Tolerances &tolerances, const Box &box, const Point &x)
{
    for (std::size_t c = 0; c < x.size(); ++c)
    {
        if (!tolerances.satisfies(x[c], box.lower[c], box.upper[c], Band{}))
        {
            return biyos::to_index(c);
        }
    }
    return std::nullopt;
}

}

TEST_F(FbbtTest, Sampled)
{
    Engine engine(20261224);
    const Lookup lookup(env_.options());
    const Tolerances tolerances = this->tolerances();
    int feasible = 0;
    for (const Operator op : operators())
    {
        for (int draw = 0; draw < kModels; ++draw)
        {
            Model model = model_of(op, engine, tolerances);
            Evaluation probe(model, env_.stream(), env_.pool());
            Sampler first(model, tolerances, lookup, probe);
            const std::optional<Point> start = reference(engine, tolerances, model, first);
            if (!start)
            {
                continue;
            }
            add_sides(model, engine, first.value(*start));
            Box box = box_of(model);
            ASSERT_FALSE(tighten(model, box).empty) << static_cast<int>(op);
            Evaluation evaluation(model, env_.stream(), env_.pool());
            Sampler sampler(model, tolerances, lookup, evaluation);
            for (int k = 0; k <= kPoints; ++k)
            {
                const Point x = k == 0 ? *start : sample(engine, tolerances, model, box);
                if (!sampler.feasible(x))
                {
                    continue;
                }
                ++feasible;
                const std::optional<Index> j = outside(tolerances, box, x);
                EXPECT_FALSE(j.has_value()) << "operator " << static_cast<int>(op) << " draw "
                                            << draw << " x" << j.value_or(-1);
            }
        }
    }
    EXPECT_GT(feasible, kModels * kPoints);
}

TEST_F(FbbtTest, Refuted)
{
    Engine engine(20261225);
    const Tolerances tolerances = this->tolerances();
    int refuted = 0;
    int feasible = 0;
    for (const Operator op : operators())
    {
        for (int draw = 0; draw < kDraws; ++draw)
        {
            SCOPED_TRACE("operator " + text_of(static_cast<int>(op)) + " draw " + text_of(draw));
            Model model = model_of(op, engine, tolerances);
            const Point start = sample(engine, tolerances, model, box_of(model));
            if (!shift_sides(model, engine, tolerances, value_at(env_, model, start)))
            {
                continue;
            }
            Box box = box_of(model);
            const bool empty = tighten(model, box).empty;
            const int held = accepted_near(env_, model, tolerances, engine, start);
            EXPECT_FALSE(empty && held > 0) << held;
            refuted += empty ? 1 : 0;
            feasible += held > 0 ? 1 : 0;
        }
    }
    EXPECT_GT(refuted, kDraws);
    EXPECT_GT(feasible, kDraws);
}
