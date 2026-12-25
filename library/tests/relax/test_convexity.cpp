#include "biyos/biyos.h"
#include "builders.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "environment.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "quadratics.hpp"
#include "random.hpp"
#include "relax/convexity.hpp"
#include "relax/extended/relaxation.hpp"
#include "samples.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <random>
#include <span>
#include <vector>

namespace
{

using biyos::bounded;
using biyos::Complement;
using biyos::ConeKind;
using biyos::Curvature;
using biyos::Deadline;
using biyos::Env;
using biyos::Evaluation;
using biyos::Family;
using biyos::Index;
using biyos::kInfinity;
using biyos::kNoRoot;
using biyos::Lookup;
using biyos::Member;
using biyos::Model;
using biyos::Objective;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Real;
using biyos::SpecialOrderedSetKind;
using biyos::Tolerances;
using biyos::Variable;
using biyos::VariableKind;
using biyos::relax::Convexity;
using biyos::relax::Relaxation;
using biyos::relax::relaxation_of;
using biyos::test::add_expression;
using biyos::test::add_function;
using biyos::test::add_objective;
using biyos::test::add_row;
using biyos::test::continuous;
using biyos::test::difference;
using biyos::test::draw_model;
using biyos::test::Engine;
using biyos::test::kCross;
using biyos::test::kSquare;
using biyos::test::near_singular;
using biyos::test::Quadratic;
using biyos::test::shifted;
using biyos::test::square;

constexpr Real kDrawLimit = 10.0;
constexpr Real kSlack = 1e-9;
constexpr int kDraws = 400;
constexpr int kTrials = 40;
constexpr int kModels = 200;
constexpr Index kWide = 2000;
constexpr unsigned kSeed = 1711;
constexpr std::array kWeights{0.25, 0.5, 0.75};

Model plane(Real lower, Real upper)
{
    Model model;
    model.add_variables(std::array{continuous(lower, upper), continuous(lower, upper)});
    return model;
}

Model lines()
{
    Model model = plane(-1.0, 1.0);
    add_function(model, {{.variable = 0, .coefficient = 1.0}}, {});
    add_function(model, {{.variable = 1, .coefficient = 1.0}}, {});
    return model;
}

Offset unary(Model &model, int op, Index variable)
{
    const std::array x{model.add_variable_node(variable)};
    return model.add_node(op, x, {});
}

Offset cube(Model &model, Index variable)
{
    const std::array x{model.add_variable_node(variable)};
    return model.add_node(BIYOS_OP_CPOW, x, std::array{3.0});
}

Quadratic form(Real xx, Real xy, Real yy)
{
    return {{.row = 0, .column = 0, .coefficient = xx},
            {.row = 0, .column = 1, .coefficient = xy},
            {.row = 1, .column = 1, .coefficient = yy}};
}

Quadratic separated(Real last)
{
    Quadratic terms = near_singular(1);
    for (Index j = 2; j < kWide; ++j)
    {
        terms.push_back({.row = j, .column = j, .coefficient = 1.0});
    }
    terms.back().coefficient = last;
    return terms;
}

Model bilinear()
{
    Model model = plane(-1.0, 1.0);
    const Offset root = square(model, shifted(model, 0));
    add_row(model, add_expression(model, root, kCross), -1.0, 2.0);
    add_row(model, add_function(model, {}, kCross), 0.5, 0.5);
    add_row(model, add_function(model, {}, kSquare), 0.5, 0.5);
    add_row(model, add_function(model, {}, form(1.0, 0.5, 1.0)), 0.25, 1.0);
    add_objective(model, add_function(model, {}, form(1.0, 1.0, -1.0)), ObjectiveSense::Maximize);
    return model;
}

bool proved(const Objective &objective, Curvature curvature) noexcept
{
    return objective.sense == ObjectiveSense::Minimize ? is_convex(curvature)
                                                       : is_concave(curvature);
}

Real clipped(Real bound) noexcept
{
    return (std::max)(-kDrawLimit, (std::min)(kDrawLimit, bound));
}

std::vector<Real> mixed(const std::vector<Real> &a, const std::vector<Real> &b, Real t)
{
    std::vector<Real> mix(a.size());
    for (std::size_t j = 0; j < a.size(); ++j)
    {
        mix[j] = t * a[j] + (1.0 - t) * b[j];
    }
    return mix;
}

class ConvexityTest : public testing::Test
{
  protected:
    Convexity convexity(const Model &model)
    {
        biyos::TimingTree tree;
        const Lookup lookup(env_->options());
        const Deadline deadline(lookup, env_->clock(), env_->interrupt());
        return Convexity(model, env_->registry(), lookup, {env_->stream(), tree}, deadline);
    }

    Curvature curvature(const Model &model, Index function)
    {
        return convexity(model).curvature(function);
    }

    Curvature sine_curvature(const Variable &variable)
    {
        Model model;
        model.add_variables(std::array{variable});
        return curvature(model, add_expression(model, unary(model, BIYOS_OP_SIN, 0), {}));
    }

    std::vector<Real> values(Evaluation &evaluation, const Model &model, const std::vector<Real> &x)
    {
        std::vector<Real> f(biyos::to_size(model.n_functions()));
        evaluation.values(Lookup(env_->options()), x, f);
        return f;
    }

    std::vector<Real> drawn(const Model &model)
    {
        std::vector<Real> x;
        for (Index j = 0; j < model.n_variables(); ++j)
        {
            const Variable &variable = model.variable(j);
            std::uniform_real_distribution<Real> uniform(clipped(variable.lower),
                                                         clipped(variable.upper));
            x.push_back(uniform(random_));
        }
        return x;
    }

    bool violates(const Model &model, Index function, Real bend)
    {
        Evaluation evaluation(model, env_->stream(), env_->pool());
        const auto k = biyos::to_size(function);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const std::vector<Real> a = drawn(model);
            const std::vector<Real> b = drawn(model);
            const Real fa = values(evaluation, model, a)[k];
            const Real fb = values(evaluation, model, b)[k];
            for (const Real t : kWeights)
            {
                const Real chord = t * fa + (1.0 - t) * fb;
                const Real middle = values(evaluation, model, mixed(a, b, t))[k];
                if (bend * (middle - chord) > kSlack * (1.0 + std::abs(chord)))
                {
                    return true;
                }
            }
        }
        return false;
    }

    void expect_sound(const Model &model)
    {
        const Convexity verdict = convexity(model);
        for (Index f = 0; f < model.n_functions(); ++f)
        {
            const Curvature curvature = verdict.curvature(f);
            if (biyos::is_convex(curvature))
            {
                EXPECT_FALSE(violates(model, f, 1.0)) << "convex " << f;
            }
            if (biyos::is_concave(curvature))
            {
                EXPECT_FALSE(violates(model, f, -1.0)) << "concave " << f;
            }
        }
    }

    Relaxation relaxed(const Model &user)
    {
        biyos::TimingTree tree;
        const Lookup lookup(env_->options());
        return relaxation_of(user, env_->registry(), lookup, {env_->stream(), tree});
    }

    void expect_proved(const Model &model)
    {
        const Convexity verdict = convexity(model);
        for (Index i = 0; i < model.n_constraints(); ++i)
        {
            const auto [function, lower, upper] = model.constraint(i);
            EXPECT_TRUE(!bounded(lower) || verdict.sides(i).lower) << "lower " << i;
            EXPECT_TRUE(!bounded(upper) || verdict.sides(i).upper) << "upper " << i;
        }
        for (Index i = 0; i < model.n_objectives(); ++i)
        {
            const Objective &objective = model.objective(i);
            const Curvature curvature = verdict.curvature(objective.function);
            EXPECT_TRUE(proved(objective, curvature)) << "objective " << i;
        }
    }

    std::unique_ptr<Env> env_ = biyos::test::linalg_env();
    std::mt19937 random_{20261222};
};

TEST_F(ConvexityTest, Search)
{
    Model model = plane(-1.0, 1.0);
    const Index saddle = add_function(model, {}, form(0.0, 1.0, 0.0));
    EXPECT_TRUE(violates(model, saddle, 1.0));
    EXPECT_TRUE(violates(model, saddle, -1.0));
}

TEST_F(ConvexityTest, Sides)
{
    Model model = plane(1.0, 2.0);
    const Index affine = add_function(model, {{.variable = 0, .coefficient = 1.0}}, {});
    const Index convex = add_expression(model, unary(model, BIYOS_OP_EXP, 0), {});
    const Index concave = add_expression(model, unary(model, BIYOS_OP_LOG, 0), {});
    const Index unknown = add_expression(model, unary(model, BIYOS_OP_COS, 0), {});
    for (const Index function : {affine, convex, concave, unknown})
    {
        add_row(model, function, 0.0, 1.0);
    }
    const Convexity verdict = convexity(model);
    EXPECT_TRUE(verdict.sides(0).lower && verdict.sides(0).upper);
    EXPECT_TRUE(!verdict.sides(1).lower && verdict.sides(1).upper);
    EXPECT_TRUE(verdict.sides(2).lower && !verdict.sides(2).upper);
    EXPECT_TRUE(!verdict.sides(3).lower && !verdict.sides(3).upper);
    EXPECT_FALSE(verdict.convex());
    expect_sound(model);
}

TEST_F(ConvexityTest, Quadratic)
{
    Model model = plane(-1.0, 1.0);
    const Index bowl = add_function(model, {}, form(1.0, 0.5, 1.0));
    const Index dome = add_function(model, {}, form(-1.0, 0.5, -1.0));
    const Index saddle = add_function(model, {}, form(0.0, 1.0, 0.0));
    const Index tight = add_function(model, {}, form(1.0, 1.5, 1.0));
    const Index loose = add_function(model, {}, form(1.0, 2.5, 1.0));
    const Convexity verdict = convexity(model);
    EXPECT_EQ(verdict.curvature(bowl), Curvature::Convex);
    EXPECT_EQ(verdict.curvature(dome), Curvature::Concave);
    EXPECT_EQ(verdict.curvature(saddle), Curvature::Unknown);
    EXPECT_EQ(verdict.curvature(tight), Curvature::Convex);
    EXPECT_EQ(verdict.curvature(loose), Curvature::Unknown);
    expect_sound(model);
}

TEST_F(ConvexityTest, Components)
{
    Model model;
    model.add_variables(std::vector(biyos::to_size(kWide), continuous(-1.0, 1.0)));
    Quadratic joined = separated(1.0);
    joined.push_back({.row = kWide - 2, .column = kWide - 1, .coefficient = 3.0});
    const Index bowl = add_function(model, {}, separated(1.0));
    const Index padded = add_function(model, {}, separated(0.0));
    const Index opposite = add_function(model, {}, separated(-1.0));
    const Index indefinite = add_function(model, {}, joined);
    add_objective(model, bowl, ObjectiveSense::Minimize);
    const Convexity verdict = convexity(model);
    EXPECT_TRUE(verdict.convex());
    EXPECT_EQ(verdict.curvature(bowl), Curvature::Convex);
    EXPECT_EQ(verdict.curvature(padded), Curvature::Convex);
    EXPECT_EQ(verdict.curvature(opposite), Curvature::Unknown);
    EXPECT_EQ(verdict.curvature(indefinite), Curvature::Unknown);
}

TEST_F(ConvexityTest, Singular)
{
    Model model = plane(-1.0, 1.0);
    const Index valley = add_function(model, {}, form(1.0, -2.0, 1.0));
    EXPECT_EQ(curvature(model, valley), Curvature::Unknown);
    expect_sound(model);
}

TEST_F(ConvexityTest, Mixed)
{
    Model model = plane(-1.0, 1.0);
    const Index sum = add_expression(model, unary(model, BIYOS_OP_EXP, 0), form(1.0, 0.0, 1.0));
    const Index cancel = add_expression(model, unary(model, BIYOS_OP_EXP, 0), form(-1.0, 0.0, 0.0));
    EXPECT_EQ(curvature(model, sum), Curvature::Convex);
    EXPECT_EQ(curvature(model, cancel), Curvature::Unknown);
    expect_sound(model);
}

TEST_F(ConvexityTest, Equality)
{
    Model linear = plane(1.0, 2.0);
    add_row(linear, add_function(linear, {{.variable = 0, .coefficient = 1.0}}, {}), 1.0, 1.0);
    EXPECT_TRUE(convexity(linear).convex());
    Model curved = plane(1.0, 2.0);
    add_row(curved, add_expression(curved, unary(curved, BIYOS_OP_EXP, 0), {}), 1.0, 1.0);
    EXPECT_FALSE(convexity(curved).convex());
}

TEST_F(ConvexityTest, Bounds)
{
    for (const int op : {BIYOS_OP_EXP, BIYOS_OP_LOG})
    {
        SCOPED_TRACE(op);
        Model below = plane(1.0, 2.0);
        add_row(below, add_expression(below, unary(below, op, 0), {}), 1.0, kInfinity);
        Model above = plane(1.0, 2.0);
        add_row(above, add_expression(above, unary(above, op, 0), {}), -kInfinity, 1.0);
        const bool exp = op == BIYOS_OP_EXP;
        EXPECT_EQ(convexity(below).convex(), !exp);
        EXPECT_EQ(convexity(above).convex(), exp);
    }
}

TEST_F(ConvexityTest, Free)
{
    Model model = plane(-2.0, 2.0);
    add_row(model, add_expression(model, unary(model, BIYOS_OP_SIN, 0), {}), -kInfinity, kInfinity);
    EXPECT_TRUE(convexity(model).convex());
}

TEST_F(ConvexityTest, Objective)
{
    for (const ObjectiveSense sense : {ObjectiveSense::Minimize, ObjectiveSense::Maximize})
    {
        Model bowl = plane(-1.0, 1.0);
        add_function(bowl, {}, form(0.0, 1.0, 0.0));
        add_objective(bowl, add_function(bowl, {}, form(1.0, 0.0, 1.0)), sense);
        Model dome = plane(-1.0, 1.0);
        add_objective(dome, add_function(dome, {}, form(-1.0, 0.0, -1.0)), sense);
        const bool minimized = sense == ObjectiveSense::Minimize;
        EXPECT_EQ(convexity(bowl).objective(), minimized);
        EXPECT_EQ(convexity(dome).objective(), !minimized);
        EXPECT_EQ(convexity(bowl).convex(), minimized);
    }
    EXPECT_TRUE(convexity(plane(-1.0, 1.0)).convex());
}

TEST_F(ConvexityTest, Objectives)
{
    Model model = lines();
    add_objective(model, 0, ObjectiveSense::Minimize);
    EXPECT_TRUE(convexity(model).objective());
    add_objective(model, 1, ObjectiveSense::Minimize);
    EXPECT_FALSE(convexity(model).objective());
    EXPECT_FALSE(convexity(model).convex());
}

TEST_F(ConvexityTest, Boxes)
{
    Model model;
    model.add_variables(std::array{continuous(0.5, 1.0), continuous(-1.0, 1.0)});
    const Index bent = add_expression(model, unary(model, BIYOS_OP_SIN, 0), {});
    const Index wavy = add_expression(model, unary(model, BIYOS_OP_SIN, 1), {});
    EXPECT_EQ(curvature(model, bent), Curvature::Concave);
    EXPECT_EQ(curvature(model, wavy), Curvature::Unknown);
}

TEST_F(ConvexityTest, Tolerance)
{
    Model model = plane(0.5, 1.0);
    const Index strict = add_expression(model, unary(model, BIYOS_OP_SIN, 0), {});
    const Index loose = add_expression(model, unary(model, BIYOS_OP_SIN, 1), {});
    EXPECT_EQ(curvature(model, loose), Curvature::Concave);
    model.set_tolerances(Family::Variable,
                         std::array<Index, 1>{1},
                         std::array{1.0},
                         std::array{0.0});
    EXPECT_EQ(curvature(model, strict), Curvature::Concave);
    EXPECT_EQ(curvature(model, loose), Curvature::Unknown);
}

TEST_F(ConvexityTest, Timed)
{
    const Model model = lines();
    biyos::TimingTree tree;
    const Lookup lookup(env_->options());
    const Deadline deadline(lookup, env_->clock(), env_->interrupt());
    const Convexity verdict(model, env_->registry(), lookup, {env_->stream(), tree}, deadline);
    ASSERT_FALSE(tree.nodes().empty());
    EXPECT_EQ(tree.nodes().front().name, "convexity");
    EXPECT_EQ(tree.nodes().front().count, 1);
}

TEST_F(ConvexityTest, Late)
{
    Model model = plane(0.0, 1.0);
    const Index line = add_function(model, {{.variable = 0, .coefficient = 1.0}}, {});
    const Index bowl = add_function(model, {}, form(1.0, 0.0, 1.0));
    EXPECT_EQ(curvature(model, bowl), Curvature::Convex);
    biyos::TimingTree tree;
    const Lookup lookup(env_->options());
    const Deadline deadline(lookup, env_->clock(), env_->interrupt());
    env_->interrupt().request();
    const Convexity verdict(model, env_->registry(), lookup, {env_->stream(), tree}, deadline);
    EXPECT_EQ(verdict.curvature(line), Curvature::Affine);
    EXPECT_EQ(verdict.curvature(bowl), Curvature::Unknown);
}

TEST_F(ConvexityTest, Integer)
{
    for (const Index integer : {0, 1})
    {
        SCOPED_TRACE(integer);
        std::array variables{continuous(0.0, 3.0), continuous(0.0, 3.0)};
        variables[biyos::to_size(integer)].kind = VariableKind::Integer;
        Model model;
        model.add_variables(variables);
        const Index line = add_function(model, {{.variable = 0, .coefficient = 1.0}}, {});
        add_objective(model, line, ObjectiveSense::Minimize);
        EXPECT_TRUE(convexity(model).objective());
        EXPECT_FALSE(convexity(model).convex());
    }
}

TEST_F(ConvexityTest, Zero)
{
    for (const VariableKind kind : {VariableKind::SemiContinuous, VariableKind::SemiInteger})
    {
        for (const Real sign : {-1.0, 1.0})
        {
            SCOPED_TRACE(sign);
            const Real near = sign * 3.2;
            const Real far = sign * 6.2;
            Variable variable = continuous((std::min)(near, far), (std::max)(near, far));
            EXPECT_NE(sine_curvature(variable), Curvature::Unknown);
            variable.kind = kind;
            EXPECT_EQ(sine_curvature(variable), Curvature::Unknown);
        }
    }
}

TEST_F(ConvexityTest, Cancelled)
{
    Model model;
    model.add_variables(std::array{continuous(1e-6, kInfinity)});
    const Offset steep =
        model.add_piecewise_linear(std::array{-2e-23, 0.0, 1.0}, std::array{-1e6, 0.0, 1.0});
    const Offset node = model.add_piecewise(steep, model.add_variable_node(0));
    const Index bent = add_expression(model, node, {});
    add_row(model, bent, -kInfinity, 1.0);
    const Tolerances tolerances{Lookup(env_->options())};
    ASSERT_TRUE(tolerances.satisfies_lower(-1e-23, 1e-6));
    EXPECT_FALSE(convexity(model).sides(0).upper);
}

TEST_F(ConvexityTest, Tilted)
{
    for (const Real drop : {1e-6, 1e-9, 1e-13, 1e-15})
    {
        SCOPED_TRACE(drop);
        Model model = plane(-kInfinity, kInfinity);
        const Index nearly = add_function(model, {}, form(1.0, 2.0, 1.0 - drop));
        EXPECT_EQ(curvature(model, nearly), Curvature::Unknown);
    }
}

TEST_F(ConvexityTest, Scaled)
{
    Model model = plane(-1.0, 1.0);
    const Index wide = add_function(model, {}, form(1e8, 0.0, 1e-8));
    const Index tipped = add_function(model, {}, form(1e8, 2.001, 1e-8));
    const Index edge = add_function(model, {}, form(1e8, 2.0 * (1.0 + 1e-7), 1e-8));
    EXPECT_EQ(curvature(model, wide), Curvature::Convex);
    EXPECT_EQ(curvature(model, tipped), Curvature::Unknown);
    EXPECT_EQ(curvature(model, edge), Curvature::Unknown);
    expect_sound(model);
}

TEST_F(ConvexityTest, Shared)
{
    Model model = plane(-1.0, 1.0);
    const Offset x = model.add_variable_node(0);
    const Offset y = model.add_variable_node(1);
    const Offset sum = model.add_node(BIYOS_OP_SUM, std::array{x, y}, std::array{0.0, 1.0, 1.0});
    const Offset gap = difference(model, x, y);
    const Offset product = difference(model, square(model, sum), square(model, gap));
    const Offset twice = model.add_node(BIYOS_OP_PROD, std::array{sum, sum}, std::array{1.0});
    const Index hidden = add_expression(model, product, {});
    const Index shared = add_expression(model, twice, {});
    EXPECT_EQ(curvature(model, hidden), Curvature::Unknown);
    EXPECT_NE(curvature(model, shared), Curvature::Concave);
    expect_sound(model);
}

TEST_F(ConvexityTest, Partial)
{
    Model whole = plane(-1.0, 1.0);
    const Index wide = add_expression(whole, cube(whole, 0), {});
    EXPECT_EQ(curvature(whole, wide), Curvature::Unknown);
    Model half = plane(0.0, 1.0);
    const Index edge = add_expression(half, cube(half, 0), {});
    EXPECT_EQ(curvature(half, edge), Curvature::Unknown);
    Model inner = plane(0.5, 1.0);
    const Index inside = add_expression(inner, cube(inner, 0), {});
    EXPECT_EQ(curvature(inner, inside), Curvature::Convex);
    Model left = plane(-1.0, 0.0);
    const Index top = add_expression(left, cube(left, 0), {});
    EXPECT_EQ(curvature(left, top), Curvature::Unknown);
    Model outer = plane(-1.0, -0.5);
    const Index below = add_expression(outer, cube(outer, 0), {});
    EXPECT_EQ(curvature(outer, below), Curvature::Concave);
    expect_sound(whole);
    expect_sound(inner);
    expect_sound(outer);
}

TEST_F(ConvexityTest, Callback)
{
    Model model = plane(-1.0, 1.0);
    const Index plain = add_function(model, {{.variable = 0, .coefficient = 1.0}}, {});
    const Index served = add_function(model, {{.variable = 1, .coefficient = 1.0}}, {});
    model.add_callback(std::array{served}, nullptr);
    EXPECT_EQ(curvature(model, plain), Curvature::Affine);
    EXPECT_EQ(curvature(model, served), Curvature::Unknown);
    EXPECT_TRUE(convexity(model).convex());
    add_row(model, served, -kInfinity, 1.0);
    EXPECT_FALSE(convexity(model).convex());
}

TEST_F(ConvexityTest, Families)
{
    Model cone = lines();
    const std::array<Offset, 2> none{0, 0};
    cone.add_cones(std::array{ConeKind::Nonnegative},
                   std::array<Offset, 2>{0, 1},
                   std::array<Index, 1>{0},
                   none,
                   {});
    Model complement = lines();
    complement.add_complements(
        std::array{Complement{.function = 0, .lower = 0.0, .upper = kInfinity, .multiplier = 1}});
    Model set = lines();
    const std::array members{Member{.variable = 0, .weight = 1.0},
                             Member{.variable = 1, .weight = 2.0}};
    set.add_special_ordered_sets(std::array{SpecialOrderedSetKind::One},
                                 std::array<Offset, 2>{0, 2},
                                 members);
    EXPECT_TRUE(convexity(lines()).convex());
    EXPECT_FALSE(convexity(cone).convex());
    EXPECT_FALSE(convexity(complement).convex());
    EXPECT_FALSE(convexity(set).convex());
}

TEST_F(ConvexityTest, Draws)
{
    std::uniform_real_distribution<Real> coefficient(-1.0, 1.0);
    for (int trial = 0; trial < kTrials; ++trial)
    {
        SCOPED_TRACE(trial);
        Model model = plane(-2.0, 2.0);
        const Real xx = coefficient(random_);
        const Real yy = coefficient(random_);
        const Real xy = coefficient(random_);
        add_function(model, {}, form(xx, xy, yy));
        add_expression(model, unary(model, BIYOS_OP_EXP, 0), form(xx, xy, yy));
        add_expression(model, square(model, model.add_variable_node(1)), form(xx, xy, yy));
        expect_sound(model);
    }
}

TEST_F(ConvexityTest, Relaxation)
{
    const Model user = bilinear();
    EXPECT_FALSE(convexity(user).convex());
    EXPECT_TRUE(convexity(relaxed(user).model()).convex());
}

TEST_F(ConvexityTest, RelaxationDraws)
{
    Engine engine(kSeed);
    for (int trial = 0; trial < kModels; ++trial)
    {
        SCOPED_TRACE(trial);
        expect_proved(relaxed(draw_model(engine)).model());
    }
}

}
