#include "adapted.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/solve.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "lines.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/expressions/callbacks.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "presolve/engine.hpp"
#include "presolve/reduction.hpp"
#include "solver/bricks.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/lagrangian.hpp"
#include "solver/nlp/point.hpp"
#include "solver/nlp/presolved.hpp"
#include "solver/result.hpp"
#include "standing.hpp"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <vector>

namespace
{

using biyos::Band;
using biyos::Complement;
using biyos::Constraint;
using biyos::Env;
using biyos::Evaluation;
using biyos::Family;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::Request;
using biyos::Stopping;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Variable;
using biyos::ipm::Blocks;
using biyos::ipm::Extent;
using biyos::ipm::Form;
using biyos::presolve::Engine;
using biyos::presolve::Pass;
using biyos::presolve::Reduction;
using biyos::presolve::Stage;
using biyos::solver::Point;
using biyos::solver::nlp::Expansion;
using biyos::solver::nlp::Lagrangian;
using biyos::solver::nlp::Presolved;
using biyos::solver::nlp::Problem;
using biyos::test::adapted;
using biyos::test::add_objective;
using biyos::test::conic;
using biyos::test::continuous;
using biyos::test::expect_same;
using biyos::test::infeasible;
using biyos::test::kEdge;
using biyos::test::kStanding;
using biyos::test::overflowing;
using biyos::test::reduction_of;

using Reals = std::vector<Real>;
using Words = std::vector<std::uint64_t>;

const Reals kPoint{0.7, 1.3, -0.4};
const std::array<Index, 1> kRemoved{1};
constexpr Index kIterations = 3;
constexpr std::array<Index, 1> kFirst{0};
constexpr std::array<Index, 1> kLast{2};
constexpr Real kNaN = std::numeric_limits<Real>::quiet_NaN();
constexpr std::array kEmpty{
    Stage{.brick = "empty", .option = Option::PresolveEmpty, .pass = Pass::Closure}};

Words bits(std::span<const Real> values)
{
    Words words;
    for (const Real value : values)
    {
        words.push_back(std::bit_cast<std::uint64_t>(value));
    }
    return words;
}

Words bits(std::span<const Band> bands)
{
    Words words;
    for (const Band band : bands)
    {
        words.push_back(std::bit_cast<std::uint64_t>(band.absolute));
        words.push_back(std::bit_cast<std::uint64_t>(band.relative));
    }
    return words;
}

Model lines()
{
    Model model;
    model.add_variables(
        std::array{continuous(-5.0, 5.0), continuous(0.0, 4.0), continuous(-kInfinity, kInfinity)});
    model.add_functions(std::array{0.0, 0.0, 0.0, 0.0},
                        std::array<Offset, 5>{0, 2, 5, 7, 9},
                        {{.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 2.0},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 1.0},
                         {.variable = 2, .coefficient = 1.0},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 2, .coefficient = -1.0},
                         {.variable = 1, .coefficient = 2.0},
                         {.variable = 2, .coefficient = 1.0}});
    model.add_quadratic_terms(std::array<Index, 3>{0, 1, 2},
                              std::array<Offset, 4>{0, 1, 2, 3},
                              {{.row = 0, .column = 0, .coefficient = 1.0},
                               {.row = 1, .column = 1, .coefficient = 3.0},
                               {.row = 2, .column = 2, .coefficient = 5.0}});
    model.add_constraints(std::array{Constraint{.function = 1, .lower = 1.0, .upper = 3.0},
                                     Constraint{.function = 2, .lower = -1.0, .upper = 1.0},
                                     Constraint{.function = 3, .lower = 0.0, .upper = kInfinity}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model pinned()
{
    Model model = lines();
    model.set_variables(std::array<Index, 1>{2}, std::array{continuous(0.5, 0.5)});
    return model;
}

Model tightened()
{
    Model model = lines();
    model.set_variables(std::array<Index, 2>{0, 2},
                        std::array{continuous(-1.0, 2.0), continuous(-3.0, kInfinity)});
    model.set_constraints(std::array<Index, 1>{2},
                          std::array{Constraint{.function = 3, .lower = 0.5, .upper = 6.0}});
    model.set_tolerances(Family::Variable, kFirst, std::array{2e-3}, std::array{3e-4});
    model.set_tolerances(Family::Constraint, kLast, std::array{1e-3}, std::array{1e-4});
    return model;
}

Reduction removed(const Model &model)
{
    Reduction reduction = reduction_of(model);
    reduction.matrix.remove(kRemoved[0]);
    return reduction;
}

int watch(const Request &request, std::span<Real> out, void *data)
{
    static_cast<Reals *>(data)->assign(request.x.begin(), request.x.end());
    out[0] = request.x[0] * request.x[1];
    return 0;
}

Model watched(Reals &seen)
{
    Model model;
    model.add_variables(std::array{continuous(-1.0, 1.0), continuous(-1.0, 1.0)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 0, 2},
                        {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}});
    const std::array<Index, 1> covered{0};
    const Index callback = model.add_callback(covered, &seen);
    model.set_callback_function(callback, watch);
    model.add_constraints(std::array{Constraint{.function = 0, .lower = -1.0, .upper = 1.0},
                                     Constraint{.function = 1, .lower = -1.0, .upper = 1.0}});
    return model;
}

class Recorded final : public biyos::ipm::Problem
{
  public:
    explicit Recorded(biyos::ipm::Problem &inner) : inner_(inner) {}

    biyos::ipm::Shape shape() const override { return inner_.shape(); }
    biyos::ipm::Bounds variable_bounds() const override { return inner_.variable_bounds(); }
    biyos::ipm::Bounds row_bounds() const override { return inner_.row_bounds(); }
    biyos::ipm::MultiplierStarts multiplier_starts() const override
    {
        return inner_.multiplier_starts();
    }
    const biyos::linalg::Columns &jacobian_pattern() const override
    {
        return inner_.jacobian_pattern();
    }
    const biyos::linalg::Pattern &hessian_pattern() const override
    {
        return inner_.hessian_pattern();
    }
    Real objective(std::span<const Real> x) override { return inner_.objective(x); }
    void gradient(std::span<const Real> x, std::span<Real> g) override { inner_.gradient(x, g); }
    void rows(std::span<const Real> x, std::span<Real> values) override { inner_.rows(x, values); }
    void jacobian(std::span<const Real> x, std::span<Real> values) override
    {
        inner_.jacobian(x, values);
    }
    void hessian(std::span<const Real> x,
                 Real weight,
                 std::span<const Real> weights,
                 std::span<Real> values) override
    {
        inner_.hessian(x, weight, weights, values);
    }
    bool weighted() const override { return true; }
    bool reweight(const biyos::ipm::Standing &facts, std::span<const Real> x) override
    {
        slopes.assign(facts.slopes.begin(), facts.slopes.end());
        standing = facts;
        standing.slopes = slopes;
        point.assign(x.begin(), x.end());
        return true;
    }
    void follow(const biyos::ipm::Bounds &box) noexcept override { held = box; }
    std::vector<Extent> extents(const biyos::ipm::Bounds &box) const override
    {
        std::vector<Extent> reached(box.lower.size());
        reached.back().lower = box.lower.back();
        return reached;
    }

    Reals slopes;
    biyos::ipm::Standing standing;
    biyos::ipm::Bounds held;
    Reals point;

  private:
    biyos::ipm::Problem &inner_;
};

class PresolvedTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env_.registry(), env_.pool());
        engine_.emplace(env_.registry(), lookup_, kEmpty);
    }

    Problem adapt(const Model &model)
    {
        evaluation_.emplace(model, env_.stream(), env_.pool());
        return adapted(model, *evaluation_, lookup_);
    }

    const Engine &engine() const { return *engine_; }

    biyos::ipm::Iterate iterate(Form &form)
    {
        env_.options().set_int(Option::IterationLimit, kIterations);
        const biyos::Deadline deadline(lookup_, env_.clock(), env_.interrupt());
        const std::vector<Real> start(3, 0.0);
        return biyos::ipm::solve(form,
                                 {.start = start},
                                 env_.registry(),
                                 lookup_,
                                 Stopping::Kkt,
                                 deadline,
                                 timing_,
                                 nullptr)
            .iterate;
    }

    Env env_;
    Lookup lookup_{env_.options()};
    std::optional<Evaluation> evaluation_;
    std::optional<Engine> engine_;
    TimingTree tree_;
    Timing timing_{env_.stream(), tree_};
};

TEST_F(PresolvedTest, KeptRows)
{
    const Model model = lines();
    Problem problem = adapt(model);
    const Reduction reduction = removed(model);
    Presolved presolved(problem, reduction, engine());
    EXPECT_EQ(presolved.shape().rows, 2);
    EXPECT_EQ(presolved.shape().variables, 3);
    Reals full(3);
    problem.rows(kPoint, full);
    Reals kept(2);
    presolved.rows(kPoint, kept);
    EXPECT_EQ(bits(kept), bits(std::array{full[0], full[2]}));
    const biyos::linalg::Columns &pattern = presolved.jacobian_pattern();
    EXPECT_EQ(pattern.height(), 2);
    EXPECT_EQ(std::vector(pattern.rows().begin(), pattern.rows().end()),
              (std::vector<Index>{0, 0, 1, 0, 1}));
    Reals entries(static_cast<std::size_t>(pattern.entries()));
    presolved.jacobian(kPoint, entries);
    Reals all(7);
    problem.jacobian(kPoint, all);
    EXPECT_EQ(bits(entries), bits(std::array{all[0], all[2], all[3], all[4], all[6]}));
}

TEST_F(PresolvedTest, DerivedBounds)
{
    const Model model = lines();
    Problem problem = adapt(model);
    const Reduction reduction = removed(tightened());
    Presolved presolved(problem, reduction, engine());
    const biyos::ipm::Bounds variables = presolved.variable_bounds();
    EXPECT_EQ(bits(variables.lower), bits(std::array{-1.0, 0.0, -3.0}));
    EXPECT_EQ(bits(variables.upper), bits(std::array{2.0, 4.0, kInfinity}));
    const biyos::ipm::Bounds rows = presolved.row_bounds();
    EXPECT_EQ(bits(rows.lower), bits(std::array{1.0, 0.5}));
    EXPECT_EQ(bits(rows.upper), bits(std::array{3.0, 6.0}));
    EXPECT_EQ(bits(variables.own), bits(std::array{2e-3, 3e-4, kNaN, kNaN, kNaN, kNaN}));
    EXPECT_EQ(bits(rows.own), bits(std::array{kNaN, kNaN, 1e-3, 1e-4}));
}

TEST_F(PresolvedTest, HessianWeights)
{
    const Model model = lines();
    Problem problem = adapt(model);
    const Reduction reduction = removed(model);
    Presolved presolved(problem, reduction, engine());
    const biyos::linalg::Pattern &pattern = presolved.hessian_pattern();
    Reals expected(static_cast<std::size_t>(pattern.entries()));
    problem.hessian(kPoint, 0.5, std::array{2.0, 0.0, -3.0}, expected);
    Reals values(expected.size(), 7.0);
    presolved.hessian(kPoint, 0.5, std::array{2.0, -3.0}, values);
    EXPECT_EQ(bits(values), bits(expected));
}

TEST_F(PresolvedTest, ForwardedStarts)
{
    Model model = lines();
    model.set_multiplier_starts(Family::Constraint,
                                std::array<Index, 3>{0, 1, 2},
                                std::array{0.25, 2.0, -1.5});
    model.set_multiplier_starts(Family::Variable,
                                std::array<Index, 3>{0, 1, 2},
                                std::array{0.5, -0.5, 1.0});
    Problem problem = adapt(model);
    Reduction reduction = removed(model);
    reduction.steps.push_back({.slot = 0, .row = kRemoved[0]});
    Presolved presolved(problem, reduction, engine());
    const biyos::ipm::MultiplierStarts starts = presolved.multiplier_starts();
    EXPECT_EQ(bits(starts.rows), bits(std::array{0.25, -1.5}));
    EXPECT_EQ(bits(starts.variables), bits(std::array{0.5 + 2.0, -0.5, 1.0 - 2.0}));
}

TEST_F(PresolvedTest, Appended)
{
    Model model = lines();
    model.add_complements(
        std::array{Complement{.function = 2, .lower = 0.0, .upper = kInfinity, .multiplier = 3}});
    Problem problem = adapt(model);
    const Reduction reduction = removed(model);
    Presolved presolved(problem, reduction, engine());
    EXPECT_EQ(presolved.shape().rows, 4);
    EXPECT_EQ(presolved.shape().variables, 5);
    EXPECT_EQ(presolved.jacobian_pattern().height(), 4);
    const Reals x{0.7, 1.3, -0.4, 0.2, 0.9};
    Reals full(5);
    problem.rows(x, full);
    Reals kept(4);
    presolved.rows(x, kept);
    EXPECT_EQ(bits(kept), bits(std::array{full[0], full[2], full[3], full[4]}));
    const biyos::ipm::Bounds variables = presolved.variable_bounds();
    EXPECT_EQ(bits(variables.lower), bits(std::array{-5.0, 0.0, -kInfinity, 0.0, 0.0}));
    EXPECT_EQ(bits(variables.upper), bits(std::array{5.0, 4.0, kInfinity, kInfinity, kInfinity}));
    const biyos::ipm::Bounds rows = presolved.row_bounds();
    EXPECT_EQ(bits(rows.lower), bits(std::array{1.0, 0.0, 0.0, 0.0}));
    EXPECT_EQ(bits(rows.upper), bits(std::array{3.0, kInfinity, 0.0, 0.0}));
}

TEST_F(PresolvedTest, Trial)
{
    const Model model = overflowing();
    Problem problem = adapt(model);
    const Reduction reduction = reduction_of(model);
    Presolved presolved(problem, reduction, engine());
    EXPECT_EQ(presolved.trial(std::array{2.0 * kEdge}, {}), kInfinity);
}

TEST_F(PresolvedTest, Weighted)
{
    const Model model = lines();
    Problem problem = adapt(model);
    Recorded recorded(problem);
    EXPECT_FALSE(Presolved(problem, removed(model), engine()).weighted());
    EXPECT_TRUE(Presolved(recorded, removed(model), engine()).weighted());
}

TEST_F(PresolvedTest, Reweight)
{
    const Model model = lines();
    Problem problem = adapt(model);
    Recorded recorded(problem);
    const Reduction reduction = removed(model);
    Presolved presolved(recorded, reduction, engine());
    const Reals x{1.0, 2.0, 3.0};
    EXPECT_TRUE(presolved.reweight(kStanding, x));
    expect_same(recorded.standing, kStanding);
    EXPECT_EQ(recorded.point, x);
}

TEST_F(PresolvedTest, Followed)
{
    const Model model = lines();
    Problem problem = adapt(model);
    Recorded recorded(problem);
    const Reduction reduction = removed(model);
    Presolved presolved(recorded, reduction, engine());
    const biyos::ipm::Bounds box = presolved.variable_bounds();
    presolved.follow(box);
    EXPECT_EQ(recorded.held.lower.data(), box.lower.data());
    EXPECT_EQ(recorded.held.upper.data(), box.upper.data());
    EXPECT_EQ(recorded.held.own.data(), box.own.data());
}

TEST_F(PresolvedTest, Extents)
{
    const Model model = lines();
    Problem problem = adapt(model);
    Recorded recorded(problem);
    const Reduction reduction = removed(model);
    const Presolved presolved(recorded, reduction, engine());
    const std::vector<Extent> extents = presolved.extents(presolved.variable_bounds());
    ASSERT_EQ(extents.size(), to_size(presolved.shape().variables));
    EXPECT_EQ(extents.back().lower, presolved.variable_bounds().lower.back());
    EXPECT_EQ(extents.front().lower, -kInfinity);
}

TEST_F(PresolvedTest, Slopes)
{
    const Model model = lines();
    Problem problem = adapt(model);
    Recorded recorded(problem);
    const Reduction reduction = removed(pinned());
    Presolved presolved(recorded, reduction, engine());
    Form form = Form::build(presolved, lookup_, timing_);
    const std::array slopes{-3.0, 0.5};
    const std::array x{1.0, 2.0};
    EXPECT_TRUE(form.reweight({.slopes = slopes}, x));
    EXPECT_EQ(recorded.point, (Reals{1.0, 2.0, 0.5}));
    EXPECT_EQ(recorded.slopes, (Reals{-3.0, 0.5, 0.0}));
}

Model narrowed()
{
    Model model;
    model.add_variables(std::array{continuous(0.0, kInfinity), continuous(-1.0, 1.0)});
    model.add_functions(std::array{0.0, 0.0, 0.0},
                        std::array<Offset, 4>{0, 1, 3, 4},
                        {{.variable = 0, .coefficient = 2.0},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 2.0}});
    model.add_constraints(std::array{Constraint{.function = 0, .lower = 1.0, .upper = kInfinity},
                                     Constraint{.function = 1, .lower = -3.0, .upper = 3.0},
                                     Constraint{.function = 2, .lower = -kInfinity, .upper = 1.0}});
    return model;
}

TEST_F(PresolvedTest, Undone)
{
    const Model model = narrowed();
    Problem problem = adapt(model);
    Recorded recorded(problem);
    Engine full(env_.registry(), lookup_);
    const Reduction reduction = full.reduce(model, timing_);
    ASSERT_EQ(reduction.steps.size(), 2U);
    Presolved presolved(recorded, reduction, full);
    const Reals x{1.0, 0.0};
    EXPECT_TRUE(presolved.reweight({.slopes = std::array{4.0, 0.5}}, x));
    EXPECT_EQ(recorded.slopes, (Reals{0.0, 0.5}));
    EXPECT_TRUE(presolved.reweight({.slopes = std::array{-4.0, -0.5}}, x));
    EXPECT_EQ(recorded.slopes, (Reals{-4.0, 0.0}));
}

TEST_F(PresolvedTest, Cones)
{
    const Model model = conic();
    Problem problem = adapt(model);
    Engine full(env_.registry(), lookup_);
    const Reduction reduction = full.reduce(model, timing_);
    Presolved presolved(problem, reduction, full);
    const biyos::ipm::Bounds given = problem.variable_bounds();
    const biyos::ipm::Bounds variables = presolved.variable_bounds();
    EXPECT_EQ(bits(variables.lower), bits(given.lower));
    EXPECT_EQ(bits(variables.upper), bits(given.upper));
    EXPECT_EQ(presolved.shape().rows, problem.shape().rows);
    EXPECT_EQ(presolved.cones().data(), problem.cones().data());
    EXPECT_EQ(presolved.cones().size(), problem.cones().size());
}

TEST_F(PresolvedTest, Linear)
{
    const Model curved = lines();
    Problem nonlinear = adapt(curved);
    const Presolved bent(nonlinear, removed(curved), engine());
    EXPECT_FALSE(bent.linear());
    EXPECT_FALSE(bent.affine());
    const Model flat = infeasible();
    Problem linear = adapt(flat);
    const Presolved straight(linear, reduction_of(flat), engine());
    EXPECT_TRUE(straight.linear());
    EXPECT_TRUE(straight.affine());
}

TEST_F(PresolvedTest, FullPoints)
{
    Reals seen;
    const Model model = watched(seen);
    Problem problem = adapt(model);
    const Reduction reduction = removed(model);
    Presolved presolved(problem, reduction, engine());
    const Reals x{0.25, -0.75};
    Reals values(1);
    presolved.rows(x, values);
    EXPECT_EQ(bits(seen), bits(x));
    EXPECT_EQ(bits(values), bits(std::array{0.25 * -0.75}));
}

TEST_F(PresolvedTest, Scatter)
{
    const Model model = lines();
    Problem problem = adapt(model);
    const Reduction reduction = removed(model);
    Presolved presolved(problem, reduction, engine());
    Reals rows(3, 9.0);
    presolved.scatter(std::array{4.0, -2.0}, rows);
    EXPECT_EQ(bits(rows), bits(std::array{4.0, 0.0, -2.0}));
    EXPECT_EQ(presolved.original().rows, 3);
}

TEST_F(PresolvedTest, Expansion)
{
    const Model model = pinned();
    Problem problem = adapt(model);
    const Reduction reduction = removed(model);
    Presolved presolved(problem, reduction, engine());
    Form form = Form::build(presolved, lookup_, timing_);
    const biyos::ipm::Iterate solved = iterate(form);
    Reals x(to_size(form.counts().variables));
    Reals s(to_size(form.counts().slacks));
    Blocks(form).subtract_transposed(solved.w, x, s);
    Expansion expansion(form, presolved);
    const Point &point = expansion.point_of(solved);
    ASSERT_EQ(form.layout().rows.members, (std::vector<Index>{0, 1}));
    EXPECT_EQ(bits(point.rows), bits(std::array{-s[0], 0.0, -s[1]}));
    Lagrangian lagrangian(problem);
    EXPECT_EQ(bits(std::array{point.bounds[2]}),
              bits(std::array{lagrangian.residual(point.x, point.rows)[2]}));
}

}
