#include "contract.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "environment.hpp"
#include "failure.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/bricks.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/correct/fixed.hpp"
#include "ipm/correct/inertia.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/kkt/augmented.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/kkt/normal.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/residual.hpp"
#include "linalg/sparse/pattern.hpp"
#include "pair.hpp"
#include "quadratic.hpp"
#include "spans.hpp"
#include "sparse.hpp"
#include "spy.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Tolerances;
using biyos::ipm::Augmented;
using biyos::ipm::Blocks;
using biyos::ipm::Correction;
using biyos::ipm::Delta;
using biyos::ipm::Fixed;
using biyos::ipm::Form;
using biyos::ipm::Inertial;
using biyos::ipm::Iterate;
using biyos::ipm::Kkt;
using biyos::ipm::measure;
using biyos::ipm::Newton;
using biyos::ipm::Normal;
using biyos::ipm::Problem;
using biyos::ipm::Residuals;
using biyos::ipm::Values;
using biyos::linalg::Hints;
using biyos::linalg::Inertia;
using biyos::linalg::Inverse;
using biyos::linalg::LinearSolver;
using biyos::linalg::Operator;
using biyos::linalg::Part;
using biyos::linalg::Pattern;
using biyos::linalg::Refinement;
using biyos::linalg::Refining;
using biyos::linalg::Report;
using biyos::linalg::Residual;
using biyos::linalg::Target;
using biyos::linalg::Tile;
using biyos::test::Bound;
using biyos::test::brick_name;
using biyos::test::covered;
using biyos::test::failure;
using biyos::test::Function;
using biyos::test::identity;
using biyos::test::kTall;
using biyos::test::linalg_env;
using biyos::test::Pair;
using biyos::test::Quadratic;
using biyos::test::registered;
using biyos::test::Row;
using biyos::test::Spans;
using biyos::test::spans;
using biyos::test::Spy;
using biyos::test::Structure;
using biyos::test::top;

using Reals = std::vector<Real>;

constexpr Real kMu = 0.1;
constexpr Real kTarget = 1e-10;
constexpr Real kAgree = 1e-9;
constexpr Real kProbe = -2.0;
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Delta kDelta{.w = Fixed::kDelta, .c = Fixed::kDelta};
constexpr Delta kStrong{.w = 1e-2, .c = 1e-2};
constexpr Delta kPrimal{.w = Fixed::kDelta, .c = 0.0};
constexpr Delta kLift{.w = 7.0, .c = 1e-3};
constexpr Delta kSmall{.w = 1e-2, .c = 1e-3};
constexpr Refining::Settings kSettings{.target = kTarget, .ratio = 0.5, .cap = 10};
constexpr Inertia kCurved{.positive = 0, .negative = 1, .zero = 0};
constexpr Inertia kDeficient{.positive = 0, .negative = 0, .zero = 1};

Reals diagonal_of(const Reals &diagonal)
{
    const std::size_t n = diagonal.size();
    Reals matrix(n * n, 0.0);
    for (std::size_t i = 0; i < n; ++i)
    {
        matrix[i * n + i] = diagonal[i];
    }
    return matrix;
}

struct Spec
{
    Function objective;
    std::vector<Bound> variables;
    std::vector<Row> rows;
    Structure structure = Structure::Diagonal;
};

Spec separable(const Reals &quadratic)
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 4.0},
                                       {.lower = -kInfinity, .upper = kInfinity},
                                       {.lower = -kInfinity, .upper = 3.0}};
    const std::vector<Row> rows{{.function = {.linear = {1.0, 1.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = 2.0, .upper = 2.0}},
                                {.function = {.linear = {0.0, 1.0, -1.0}, .quadratic = {}},
                                 .bound = {.lower = -1.0, .upper = 4.0}},
                                {.function = {.linear = {1.0, 0.0, 2.0}, .quadratic = {}},
                                 .bound = {.lower = -kInfinity, .upper = 4.0}}};
    return {.objective = {.linear = {1.0, -2.0, 0.5}, .quadratic = quadratic},
            .variables = variables,
            .rows = rows,
            .structure = Structure::Diagonal};
}

Spec unconstrained()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 4.0},
                                       {.lower = -kInfinity, .upper = 3.0}};
    return {.objective = {.linear = {1.0, -2.0}, .quadratic = diagonal_of({2.0, 1.0})},
            .variables = variables,
            .rows = {},
            .structure = Structure::Diagonal};
}

Spec isolated()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 4.0},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    return {.objective = {.linear = {1.0, -2.0}, .quadratic = {}},
            .variables = variables,
            .rows = {},
            .structure = Structure::Diagonal};
}

Spec stray()
{
    const std::vector<Row> rows{
        {.function = {.linear = {1.0, 0.0}, .quadratic = {}},
         .bound = {.lower = 2.0, .upper = 2.0}},
    };
    Spec spec = isolated();
    spec.rows = rows;
    return spec;
}

Spec distant()
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {1.0}, .quadratic = {}},
                                 .bound = {.lower = -kInfinity, .upper = 1e300}}};
    return {.objective = {.linear = {1.0}, .quadratic = {1.0}},
            .variables = variables,
            .rows = rows,
            .structure = Structure::Diagonal};
}

class Counting final : public LinearSolver
{
  public:
    explicit Counting(Inertia inertia) : inertia_(inertia) {}

    Capabilities capabilities() const noexcept override
    {
        Capabilities capabilities{};
        capabilities.inertia = true;
        return capabilities;
    }

  private:
    void do_analyse(const Pattern &, const Hints &, Report &, Timing) override {}
    void do_factor(std::span<const Real>, Report &report, Timing, const biyos::Deadline *) override
    {
        report.inertia = inertia_;
        report.claim = Report::Claim::Exact;
    }
    void do_solve(Part, Tile<Real>, Timing) override {}
    bool do_improve() override { return false; }

    Inertia inertia_;
};

struct Products
{
    Reals applied;
    Reals magnitude;
    Reals scales;
};

class Recording final : public Refining
{
  public:
    Recording(Products &products, Refinement::Outcome outcome)
        : products_(products), outcome_(outcome)
    {
    }

  private:
    void reserve(Index, Index) override {}
    Refinement do_refine(const Operator &a,
                         const Inverse &,
                         std::span<const Real>,
                         std::span<Real> x,
                         const Settings &,
                         Residual &residual,
                         Timing) override
    {
        const Reals probe(x.size(), kProbe);
        products_.applied.assign(x.size(), 0.0);
        products_.magnitude.assign(x.size(), 0.0);
        a.apply(probe, {.values = products_.applied, .magnitudes = products_.magnitude});
        const Reals zero(x.size(), 0.0);
        Reals unit = zero;
        unit.front() = 1.0;
        products_.scales = zero;
        residual.measure(a, zero, unit);
        residual.scales(zero, products_.scales);
        return {.steps = 0, .backward = {}, .outcome = outcome_};
    }

    Products &products_;
    Refinement::Outcome outcome_;
};

void expect_agree(std::span<const Real> expected, std::span<const Real> actual)
{
    ASSERT_EQ(expected.size(), actual.size());
    Real scale = 1.0;
    for (const Real value : expected)
    {
        scale = (std::max)(scale, 1.0 + std::abs(value));
    }
    for (std::size_t k = 0; k < expected.size(); ++k)
    {
        EXPECT_NEAR(actual[k], expected[k], kAgree * scale) << "component " << k;
    }
}

void expect_refused(const Report &report, const Inertia &inertia)
{
    EXPECT_EQ(report.claim, Report::Claim::None);
    EXPECT_EQ(report.inertia, inertia);
    EXPECT_TRUE(report.zeros.empty());
}

struct Model
{
    Model(std::unique_ptr<Problem> owned, const Lookup &lookup, Timing timing)
        : problem(std::move(owned)), form(Form::build(*problem, lookup, timing)), blocks(form),
          values(form.values()), hessian(to_size(form.hessian_pattern().entries())),
          iterate(form.counts(), blocks.size()), direction(form.counts(), blocks.size()),
          residuals(form.counts(), blocks.size())
    {
        iterate.x.assign(iterate.x.size(), 0.7);
        iterate.x[0] = 1.5;
        iterate.s.assign(iterate.s.size(), 1.1);
        iterate.lambda.assign(iterate.lambda.size(), 0.3);
        iterate.w.assign(iterate.w.size(), 0.6);
    }

    std::unique_ptr<Problem> problem;
    Form form;
    Blocks blocks;
    Values values;
    Reals hessian;
    Iterate iterate;
    Iterate direction;
    Residuals residuals;
};

class NormalTest : public testing::TestWithParam<std::string>
{
  protected:
    void SetUp() override { use(separable({})); }

    void use(const Spec &spec)
    {
        use(std::make_unique<Quadratic>(spec.objective, spec.variables, spec.rows, spec.structure));
    }

    void use(std::unique_ptr<Problem> problem)
    {
        model = std::make_unique<Model>(std::move(problem), lookup, timing);
        evaluate();
    }

    Offset factored(std::unique_ptr<Problem> problem)
    {
        use(std::move(problem));
        prepare(*solver);
        assemble(kDelta);
        return kkt.factor(timing).statistics.entries;
    }

    void add(std::vector<Index> columns)
    {
        model->blocks.add(std::make_unique<Pair>(std::move(columns), Reals{1.0, -1.0}));
        const Index size = model->blocks.size();
        model->iterate.w.resize(to_size(size), 0.6);
        model->direction.w.resize(to_size(size));
        model->residuals = Residuals(model->form.counts(), size);
        evaluate();
    }

    void evaluate()
    {
        Model &m = *model;
        m.form.evaluate(m.iterate.x, m.values, timing);
        Reals weights(m.iterate.lambda.size());
        std::ranges::transform(m.iterate.lambda, weights.begin(), std::negate<>());
        m.form.hessian(m.iterate.x, 1.0, weights, m.hessian, timing);
        measure(m.form, m.blocks, m.values, m.iterate, kMu, m.residuals, timing);
    }

    void prepare(LinearSolver &linear) { kkt.prepare(model->form, model->blocks, linear, timing); }

    bool assemble(Delta delta, Delta kept = {})
    {
        return kkt.assemble(model->iterate, model->values, model->hessian, delta, kept, timing);
    }

    Newton solved(Delta delta, Delta kept = {})
    {
        prepare(*solver);
        assemble(delta, kept);
        kkt.factor(timing);
        return kkt.solve(model->residuals, kMu, model->direction, timing);
    }

    void step(Kkt &system, Delta delta, Delta kept, Iterate &found)
    {
        const Model &m = *model;
        system.assemble(m.iterate, m.values, m.hessian, delta, kept, timing);
        system.factor(timing);
        system.solve(m.residuals, kMu, found, timing);
    }

    Iterate run(Kkt &system, Delta delta, Delta kept)
    {
        Model &m = *model;
        const std::unique_ptr<LinearSolver> own =
            env->registry().make<LinearSolver>(GetParam(), lookup);
        Iterate found(m.form.counts(), m.blocks.size());
        system.prepare(m.form, m.blocks, *own, timing);
        step(system, delta, kept, found);
        return found;
    }

    Iterate reference(Delta delta, Delta kept = {})
    {
        Augmented augmented(env->registry().make<Refining>("classic", lookup),
                            kSettings,
                            Tolerances(lookup));
        return run(augmented, delta, kept);
    }

    Iterate inverted(Kkt &system)
    {
        Model &m = *model;
        const std::unique_ptr<LinearSolver> own =
            env->registry().make<LinearSolver>(GetParam(), lookup);
        Iterate found(m.form.counts(), m.blocks.size());
        system.prepare(m.form, m.blocks, *own, timing);
        system.assemble(m.iterate, m.values, m.hessian, kStrong, {}, timing);
        system.factor(timing);
        std::ranges::fill(found.x, 1.0);
        std::ranges::fill(found.s, -0.5);
        std::ranges::fill(found.lambda, 2.0);
        system.invert(found, timing);
        return found;
    }

    void expect_reference(Delta delta, Delta kept = {})
    {
        const Iterate expected = reference(delta, kept);
        const Iterate &direction = model->direction;
        expect_agree(expected.x, direction.x);
        expect_agree(expected.s, direction.s);
        expect_agree(expected.lambda, direction.lambda);
        expect_agree(expected.w, direction.w);
    }

    Products aimed(Refinement::Outcome outcome, Delta delta, Delta kept)
    {
        Products products;
        Normal system(std::make_unique<Recording>(products, outcome),
                      kSettings,
                      Tolerances(lookup),
                      std::nullopt);
        run(system, delta, kept);
        return products;
    }

    Products recorded(Refinement::Outcome outcome, Delta delta, Delta kept)
    {
        const Products normal = aimed(outcome, delta, kept);
        Products augmented;
        Augmented reference(std::make_unique<Recording>(augmented, outcome),
                            kSettings,
                            Tolerances(lookup));
        run(reference, delta, kept);
        expect_agree(augmented.applied, normal.applied);
        expect_agree(augmented.magnitude, normal.magnitude);
        expect_agree(augmented.scales, normal.scales);
        return normal;
    }

    void expect_renewed(Kkt &system, const Products &products)
    {
        Model &m = *model;
        system.prepare(m.form, m.blocks, *solver, timing);
        for (const Real change : {0.0, 3.0})
        {
            m.hessian.back() += change;
            step(system, kPrimal, {}, m.direction);
            const Products fresh = aimed(Refinement::Outcome::Converged, kPrimal, {});
            expect_agree(fresh.scales, products.scales);
        }
    }

    void expect_change(const Products &before, const Products &after, Delta delta)
    {
        const biyos::ipm::Counts counts = model->form.counts();
        const std::size_t primal = to_size(counts.variables + counts.slacks);
        ASSERT_EQ(before.applied.size(), after.applied.size());
        Reals shift(before.applied.size(), -delta.c * kProbe);
        Reals change(before.applied.size());
        std::fill_n(shift.begin(), primal, delta.w * kProbe);
        std::ranges::transform(after.applied, before.applied, change.begin(), std::minus<>());
        expect_agree(shift, change);
    }

    std::optional<Delta> corrected(Correction &correction)
    {
        correction.prepare(solver->capabilities(), kkt.definite());
        prepare(*solver);
        std::optional<Delta> delta = correction.first(kMu, 0.0);
        while (delta && assemble(*delta, correction.retained(*delta)))
        {
            ++factors;
            const Report &report = kkt.factor(timing);
            if (correction.accepts(report, kkt.expected()))
            {
                return delta;
            }
            delta = correction.retry(report, kkt.expected(), kMu);
        }
        return std::nullopt;
    }

    Inertia bordered(int dense)
    {
        env->options().set_int(Option::KktDense, dense);
        const std::unique_ptr<Kkt> normal = env->registry().make<Kkt>("normal", lookup);
        normal->prepare(model->form, model->blocks, *solver, timing);
        return normal->expected();
    }

    std::unique_ptr<Env> env = linalg_env();
    Lookup lookup{env->options()};
    int factors = 0;
    TimingTree tree;
    Timing timing{env->stream(), tree};
    std::unique_ptr<Model> model;
    std::unique_ptr<LinearSolver> solver = env->registry().make<LinearSolver>(GetParam(), lookup);
    Normal kkt{env->registry().make<Refining>("classic", lookup),
               kSettings,
               Tolerances(lookup),
               std::nullopt};
};

}

TEST_P(NormalTest, Linear)
{
    const Newton newton = solved(kPrimal);
    EXPECT_EQ(newton.delta.w, kPrimal.w);
    EXPECT_EQ(newton.inertia, kkt.expected());
    expect_reference(kPrimal);
}

TEST_P(NormalTest, Separable)
{
    use(separable(diagonal_of({2.0, 0.0, 1.0})));
    solved(kPrimal);
    expect_reference(kPrimal);
}

TEST_P(NormalTest, Shifted)
{
    solved(kSmall);
    expect_reference(kSmall);
}

TEST_P(NormalTest, Distant)
{
    use(distant());
    model->iterate.lambda = {-1e-6};
    model->iterate.w = {1e-6};
    evaluate();
    solved({});
    EXPECT_GT(std::abs(model->direction.x[0]), 1.0);
    EXPECT_DOUBLE_EQ(model->direction.lambda[0], 1e-6);
}

TEST_P(NormalTest, Regularised)
{
    Spy spy;
    prepare(spy);
    ASSERT_TRUE(assemble({.w = 1.0, .c = 0.0}));
    kkt.factor(timing);
    const Reals plain = spy.values;
    ASSERT_TRUE(assemble({.w = 1.0, .c = 2.0}));
    kkt.factor(timing);
    ASSERT_EQ(spy.values.size(), plain.size());
    Real added = 0.0;
    for (std::size_t k = 0; k < plain.size(); ++k)
    {
        added += spy.values[k] - plain[k];
    }
    EXPECT_NEAR(added, 2.0 * static_cast<Real>(model->form.counts().rows), kAgree);
}

TEST_P(NormalTest, Folded)
{
    add({1, 1});
    solved(kDelta);
    expect_reference(kDelta);
}

TEST_P(NormalTest, Unconstrained)
{
    use(unconstrained());
    ASSERT_EQ(model->form.counts().rows, 0);
    solved(kDelta);
    expect_reference(kDelta);
}

TEST_P(NormalTest, Refined)
{
    const Refinement refinement = solved(kPrimal).refinement.value();
    EXPECT_EQ(refinement.outcome, Refinement::Outcome::Converged);
    EXPECT_LE(refinement.backward.worst(), kTarget);
}

TEST_P(NormalTest, Refine)
{
    solved(kPrimal);
    const Iterate first = model->direction;
    Iterate &direction = model->direction;
    const Refinement refinement =
        kkt.refine(model->residuals, kMu, direction, timing).refinement.value();
    EXPECT_EQ(refinement.outcome, Refinement::Outcome::Converged);
    expect_agree(first.x, direction.x);
    expect_agree(first.lambda, direction.lambda);
    expect_agree(first.w, direction.w);
}

TEST_P(NormalTest, Inverted)
{
    Augmented augmented(env->registry().make<Refining>("classic", lookup),
                        kSettings,
                        Tolerances(lookup));
    const Iterate expected = inverted(augmented);
    const Iterate found = inverted(kkt);
    expect_agree(expected.x, found.x);
    expect_agree(expected.s, found.s);
    expect_agree(expected.lambda, found.lambda);
}

TEST_P(NormalTest, Restart)
{
    for (const auto part : {&Iterate::x, &Iterate::s, &Iterate::lambda})
    {
        solved(kPrimal);
        const Iterate first = model->direction;
        Iterate &direction = model->direction;
        std::ranges::fill(direction.*part, 0.0);
        const Refinement refinement =
            kkt.refine(model->residuals, kMu, direction, timing).refinement.value();
        EXPECT_GT(refinement.steps, 0);
        expect_agree(first.*part, direction.*part);
    }
}

TEST_P(NormalTest, Kept)
{
    const Delta delta{.w = 1.0, .c = 0.0};
    solved(delta, delta);
    const Iterate first = model->direction;
    Iterate &direction = model->direction;
    std::ranges::fill(direction.x, 0.0);
    const Refinement refinement =
        kkt.refine(model->residuals, kMu, direction, timing).refinement.value();
    EXPECT_EQ(refinement.outcome, Refinement::Outcome::Converged);
    expect_agree(first.x, direction.x);
    expect_agree(first.lambda, direction.lambda);
}

TEST_P(NormalTest, Operator)
{
    use(separable(diagonal_of({-6.0, 0.0, 1.0})));
    recorded(Refinement::Outcome::Converged, kLift, {});
}

TEST_P(NormalTest, Stepped)
{
    use(separable(diagonal_of({-6.0, 0.0, 1.0})));
    const Delta kept{.w = 0.5, .c = 0.25};
    const Products plain = recorded(Refinement::Outcome::Stalled, kLift, {});
    const Products shifted = recorded(Refinement::Outcome::Stalled, kLift, kept);
    expect_change(plain, shifted, kept);
}

TEST_P(NormalTest, Settled)
{
    use(separable(diagonal_of({-6.0, 0.0, 1.0})));
    const Products plain = recorded(Refinement::Outcome::Stalled, kLift, {});
    const Products settled = recorded(Refinement::Outcome::Converged, kLift, {.w = 0.5, .c = 0.25});
    expect_change(plain, settled, {.w = kLift.w, .c = 0.0});
}

TEST_P(NormalTest, Convex)
{
    const Products plain = aimed(Refinement::Outcome::Converged, kPrimal, {});
    const Products bare = aimed(Refinement::Outcome::Converged, kSmall, {.w = 0.5, .c = 0.25});
    expect_change(plain, bare, {});
}

TEST_P(NormalTest, Stray)
{
    use(stray());
    solved(kLift);
    expect_reference(kLift);
}

TEST_P(NormalTest, Withdrawn)
{
    const Delta kept{.w = 0.5, .c = 0.25};
    const Products plain = recorded(Refinement::Outcome::Stalled, kPrimal, {});
    const Products withdrawn = recorded(Refinement::Outcome::Refused, kLift, kept);
    const Products direct = recorded(Refinement::Outcome::Stalled, kPrimal, kept);
    expect_change(plain, withdrawn, kept);
    expect_agree(direct.scales, withdrawn.scales);
}

TEST_P(NormalTest, Renewed)
{
    use(separable(diagonal_of({2.0, 0.0, 1.0})));
    Products products;
    Normal normal(std::make_unique<Recording>(products, Refinement::Outcome::Converged),
                  kSettings,
                  Tolerances(lookup),
                  std::nullopt);
    Augmented augmented(std::make_unique<Recording>(products, Refinement::Outcome::Converged),
                        kSettings,
                        Tolerances(lookup));
    expect_renewed(normal, products);
    expect_renewed(augmented, products);
}

TEST_P(NormalTest, Overflow)
{
    use(separable(diagonal_of({2.0, 0.0, 1.0})));
    prepare(*solver);
    const Real huge = (std::numeric_limits<Real>::max)();
    const Real tiny = std::numeric_limits<Real>::denorm_min();
    ASSERT_TRUE(assemble({.w = tiny, .c = kDelta.c}));
    expect_refused(kkt.factor(timing), kCurved);
    model->hessian[0] = huge;
    ASSERT_TRUE(assemble({.w = huge, .c = kDelta.c}));
    expect_refused(kkt.factor(timing), kCurved);
}

TEST_P(NormalTest, Hints)
{
    Spy spy;
    prepare(spy);
    EXPECT_EQ(spy.signs, (std::vector<std::int8_t>{1, 1, 1}));
    EXPECT_TRUE(spy.refined);
}

TEST_P(NormalTest, Unhinted)
{
    Spy spy;
    const Model &m = *model;
    Normal plain(env->registry().make<Refining>("none", lookup),
                 kSettings,
                 Tolerances(lookup),
                 std::nullopt);
    plain.prepare(m.form, m.blocks, spy, timing);
    EXPECT_FALSE(spy.refined);
}

TEST_P(NormalTest, Turned)
{
    Spy spy;
    Model &m = *model;
    Products products;
    Normal system(std::make_unique<Recording>(products, Refinement::Outcome::Refused),
                  kSettings,
                  Tolerances(lookup),
                  std::nullopt);
    system.prepare(m.form, m.blocks, spy, timing);
    ASSERT_TRUE(system.assemble(m.iterate, m.values, m.hessian, kDelta, kDelta, timing));
    EXPECT_EQ(spy.aimed(), Target::Other);
    system.factor(timing);
    system.solve(m.residuals, kMu, m.direction, timing);
    EXPECT_EQ(spy.aimed(), Target::Factored);
}

TEST_P(NormalTest, Expected)
{
    prepare(*solver);
    EXPECT_EQ(kkt.expected(), (Inertia{.positive = 3, .negative = 0, .zero = 0}));
    EXPECT_TRUE(kkt.definite());
}

TEST_P(NormalTest, Nondiagonal)
{
    Spec spec = separable(diagonal_of({2.0, 1.0, 1.0}));
    spec.structure = Structure::Dense;
    use(spec);
    EXPECT_EQ(failure([&] { prepare(*solver); }),
              "unsupported: option 'ipm_kkt': normal needs a diagonal Hessian, the penalty of "
              "complements included");
}

TEST_P(NormalTest, Coupled)
{
    add({1, 4});
    EXPECT_EQ(failure([&] { prepare(*solver); }),
              "unsupported: option 'ipm_kkt': normal needs a diagonal cone scaling");
}

TEST_P(NormalTest, Nonpositive)
{
    prepare(*solver);
    ASSERT_TRUE(assemble({}));
    expect_refused(kkt.factor(timing), kCurved);
}

TEST_P(NormalTest, Isolated)
{
    use(isolated());
    prepare(*solver);
    ASSERT_TRUE(assemble({}));
    expect_refused(kkt.factor(timing), kCurved);
}

TEST_P(NormalTest, Corrected)
{
    use(separable(diagonal_of({-6.0, 0.0, 1.0})));
    Inertial inertial;
    const std::optional<Delta> delta = corrected(inertial);
    ASSERT_TRUE(delta.has_value());
    EXPECT_GT(factors, 1);
    EXPECT_GT(delta->w, 0.0);
    EXPECT_EQ(delta->c, 0.0);
    kkt.solve(model->residuals, kMu, model->direction, timing);
    expect_reference(*delta, inertial.retained(*delta));
}

TEST_P(NormalTest, Ranked)
{
    Counting indefinite(Inertia{.positive = 2, .negative = 1, .zero = 0});
    prepare(indefinite);
    Inertial inertial;
    inertial.prepare(indefinite.capabilities(), kkt.definite());
    inertial.first(kMu, 0.0);
    assemble(kDelta);
    const Delta delta = *inertial.retry(kkt.factor(timing), kkt.expected(), kMu);
    EXPECT_DOUBLE_EQ(delta.c, Inertial::shift(kMu));
}

TEST_P(NormalTest, Raised)
{
    use(separable(diagonal_of({-6.0, 0.0, 1.0})));
    Fixed fixed;
    const std::optional<Delta> delta = corrected(fixed);
    ASSERT_TRUE(delta.has_value());
    EXPECT_GT(delta->w, kDelta.w);
    kkt.solve(model->residuals, kMu, model->direction, timing);
    expect_reference(*delta, fixed.retained(*delta));
}

TEST_P(NormalTest, Dense)
{
    const Offset plain = factored(identity(kTall));
    const Offset bordered = factored(covered(kTall, kTall));
    EXPECT_LE(bordered - plain, 2 * (kTall + 1));
    solved(kDelta);
    expect_reference(kDelta);
}

TEST_P(NormalTest, Rankless)
{
    use(covered(kTall, kTall - 1));
    Fixed fixed;
    const std::optional<Delta> delta = corrected(fixed);
    ASSERT_TRUE(delta.has_value());
    const Refinement refinement =
        kkt.solve(model->residuals, kMu, model->direction, timing).refinement.value();
    EXPECT_EQ(refinement.outcome, Refinement::Outcome::Converged);
    EXPECT_LE(refinement.backward.worst(), kTarget);
    expect_reference(*delta, fixed.retained(*delta));
}

TEST_P(NormalTest, Bordered)
{
    use(covered(kTall, kTall));
    Spy spy;
    prepare(spy);
    std::vector<std::int8_t> signs(to_size(kTall + 1), 1);
    signs.back() = -1;
    EXPECT_EQ(spy.signs, signs);
    EXPECT_EQ(kkt.expected(), (Inertia{.positive = kTall, .negative = 1, .zero = 0}));
}

TEST_P(NormalTest, Threshold)
{
    biyos::ipm::add_bricks(env->registry());
    use(covered(kTall, kTall));
    EXPECT_EQ(bordered(-1), (Inertia{.positive = kTall, .negative = 1, .zero = 0}));
    EXPECT_EQ(bordered(kTall - 1), (Inertia{.positive = kTall, .negative = 1, .zero = 0}));
    EXPECT_EQ(bordered(kTall), (Inertia{.positive = kTall, .negative = 0, .zero = 0}));
    EXPECT_EQ(bordered(0), (Inertia{.positive = kTall, .negative = kTall + 1, .zero = 0}));
}

TEST_P(NormalTest, Counted)
{
    use(covered(kTall, kTall));
    Counting bordered(Inertia{.positive = kTall, .negative = 1, .zero = 0});
    prepare(bordered);
    assemble(kDelta);
    EXPECT_EQ(kkt.factor(timing).inertia, kkt.expected());
    Counting definite(Inertia{.positive = kTall + 1, .negative = 0, .zero = 0});
    prepare(definite);
    assemble(kDelta);
    expect_refused(kkt.factor(timing), kDeficient);
}

TEST_P(NormalTest, Negative)
{
    Counting definite(Inertia{.positive = 3, .negative = 0, .zero = 0});
    prepare(definite);
    assemble(kDelta);
    EXPECT_EQ(kkt.factor(timing).inertia, kkt.expected());
    Counting indefinite(Inertia{.positive = 2, .negative = 1, .zero = 0});
    prepare(indefinite);
    assemble(kDelta);
    expect_refused(kkt.factor(timing), kDeficient);
}

TEST_P(NormalTest, Infinite)
{
    use(separable(diagonal_of({2.0, 0.0, 1.0})));
    prepare(*solver);
    Model &m = *model;
    for (const Real bad : {kInfinity, kNan})
    {
        const Reals w = m.iterate.w;
        m.iterate.w[0] = bad;
        EXPECT_FALSE(assemble(kDelta));
        m.iterate.w = w;
        const Reals hessian = m.hessian;
        m.hessian[0] = bad;
        EXPECT_FALSE(assemble(kDelta));
        m.hessian = hessian;
        const Reals jacobian = m.values.jacobian;
        m.values.jacobian[0] = bad;
        EXPECT_FALSE(assemble(kDelta));
        m.values.jacobian = jacobian;
    }
    EXPECT_TRUE(assemble(kDelta));
    solved(kDelta);
    m.direction.x[0] = kNan;
    EXPECT_FALSE(kkt.refine(m.residuals, kMu, m.direction, timing).refinement);
    m.residuals.primal[0] = kInfinity;
    EXPECT_FALSE(solved(kDelta).refinement.has_value());
}

TEST_P(NormalTest, Timing)
{
    TimingTree timings;
    const Timing timed{env->stream(), timings};
    Model &m = *model;
    kkt.prepare(m.form, m.blocks, *solver, timed);
    for (int k = 0; k < 2; ++k)
    {
        kkt.assemble(m.iterate, m.values, m.hessian, kDelta, {}, timed);
        kkt.factor(timed);
        kkt.solve(m.residuals, kMu, m.direction, timed);
    }
    EXPECT_EQ(spans(timings, TimingTree::kNone),
              (Spans{{"prepare", 1}, {"assemble", 2}, {"factor", 2}, {"solve", 2}}));
    EXPECT_EQ(spans(timings, top(timings, "prepare")), (Spans{{"analyse", 1}}));
    EXPECT_TRUE(spans(timings, top(timings, "assemble")).empty());
}

INSTANTIATE_TEST_SUITE_P(Solvers,
                         NormalTest,
                         testing::ValuesIn(registered<LinearSolver, linalg_env>()),
                         brick_name);
