#include "cones/kinds.hpp"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/text/text.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "counting.hpp"
#include "failure.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/form/slices.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/recovery.hpp"
#include "ipm/restore/feasibility.hpp"
#include "ipm/restore/restore.hpp"
#include "ipm/restore/unrestored.hpp"
#include "ipm/solve.hpp"
#include "problems.hpp"
#include "quadratic.hpp"
#include "shaped.hpp"
#include "solver/bricks.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace
{

using biyos::Band;
using biyos::Claim;
using biyos::ConeKind;
using biyos::Deadline;
using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Factory;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Offset;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::Stopping;
using biyos::TerminationStatus;
using biyos::text_of;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Tolerances;
using biyos::ipm::Accepted;
using biyos::ipm::Barrier;
using biyos::ipm::Blocks;
using biyos::ipm::Entry;
using biyos::ipm::Exit;
using biyos::ipm::Extent;
using biyos::ipm::Feasibility;
using biyos::ipm::Form;
using biyos::ipm::Globalization;
using biyos::ipm::Goal;
using biyos::ipm::Iterate;
using biyos::ipm::Lengths;
using biyos::ipm::Measures;
using biyos::ipm::Outcome;
using biyos::ipm::Probe;
using biyos::ipm::Problem;
using biyos::ipm::reached;
using biyos::ipm::Recorder;
using biyos::ipm::Residuals;
using biyos::ipm::Restoration;
using biyos::ipm::Setup;
using biyos::ipm::Slice;
using biyos::ipm::Subproblem;
using biyos::ipm::Trial;
using biyos::ipm::Unrestored;
using biyos::ipm::Values;
using biyos::stopping::Check;
using biyos::stopping::check_of;
using biyos::stopping::kComplementarity;
using biyos::stopping::kFeasibility;
using biyos::stopping::Policy;
using biyos::stopping::restoration_slots_of;
using biyos::stopping::Verdict;
using biyos::test::Bound;
using biyos::test::circle;
using biyos::test::cone;
using biyos::test::Counting;
using biyos::test::equality;
using biyos::test::failure;
using biyos::test::faint;
using biyos::test::Function;
using biyos::test::Quadratic;
using biyos::test::receding;
using biyos::test::Row;
using biyos::test::Shaped;
using biyos::test::tables;

constexpr Band kStrict{.absolute = 0.0, .relative = 0.0};
constexpr Real kExact = 1e-12;
constexpr Real kClose = 1e-9;
constexpr Real kStep = 1e-4;
constexpr Real kNear = 1e-6;
constexpr Real kMu = 0.1;
constexpr Real kPinned = 1.0;
constexpr Real kSolution = 1e-7;
constexpr Real kCentred = 0.1;
constexpr Real kLowered = 1e-3;
constexpr Real kFar = 1e6;
constexpr Real kAway = 1e5;
constexpr Real kShrink = 0.9;
constexpr Real kLoose = 1e-2;
constexpr Real kMissed = 5e-3;
constexpr Real kThin = 2e-4;
constexpr int kLeaving = 3;
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

using Events = std::vector<Event>;
using Texts = std::vector<std::string>;

const std::string kLineSearch = "the line search found no acceptable step";
const std::string kInertia = "the KKT matrix has the wrong inertia";
const std::string kStopped = "the restoration phase stopped without an acceptable point";
const std::string kStalls = "the violation stops falling before a stationary point";
const std::string kStarts = "restoration starts";
const std::string kEnds = "restoration ends";
const std::vector<Real> kCorner{3.0, 3.0};
const std::vector<Real> kAside{-1.0, 0.5};
const std::vector<Real> kSteep{1.5, -0.2, 0.3, 0.1, 0.4, 0.2};
const std::vector<Real> kGentle{0.25, -0.2, 0.3, 0.1, 0.4, 0.2};

Quadratic mixed()
{
    const std::vector<Bound> variables{{.lower = kPinned, .upper = kPinned},
                                       {.lower = 0.0, .upper = 2.0},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{
        {.function = {.linear = {0.0, 0.0, 1.0},
                      .quadratic = {0.0, 0.0, 1.0, 0.0, 2.0, 0.0, 1.0, 0.0, 0.0}},
         .bound = {.lower = 3.0, .upper = 3.0}},
        {.function = {.linear = {0.0, 1.0, -1.0}, .quadratic = {}},
         .bound = {.lower = -kInfinity, .upper = 1.0}}};
    return {{.linear = {1.0, 1.0, 1.0}, .quadratic = {}}, variables, rows};
}

Quadratic pushed()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = kInfinity},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {1.0, 0.0}, .quadratic = {}},
                                 .bound = {.lower = 5.0, .upper = 5.0}}};
    return {{.linear = {1.0, 0.0}, .quadratic = {0.0, 0.0, 0.0, 1.0}}, variables, rows};
}

Quadratic trailing()
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {1.0, 0.0}, .quadratic = {}},
                                 .bound = {.lower = 3.0, .upper = 3.0}},
                                {.function = {.linear = {1.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = 0.0, .upper = 10.0}}};
    return {{.linear = {1.0, 1.0}, .quadratic = {}}, variables, rows};
}

Quadratic disc(Real lower = -kInfinity)
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{
        {.function = {.linear = {0.0, 0.0}, .quadratic = {2.0, 0.0, 0.0, 2.0}},
         .bound = {.lower = lower, .upper = 1.0}}};
    return {{.linear = {1.0, 2.0}, .quadratic = {}}, variables, rows};
}

Quadratic shell()
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const Function square{.linear = {0.0, 0.0}, .quadratic = {2.0, 0.0, 0.0, 2.0}};
    const std::vector<Row> rows{
        {.function = square, .bound = {.lower = -kInfinity, .upper = 1.0}},
        {.function = square, .bound = {.lower = 1.0 + kMissed, .upper = kInfinity}}};
    return {{.linear = {1.0, 2.0}, .quadratic = {}}, variables, rows};
}

Quadratic single()
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{
        {.function = {.linear = {1.0}, .quadratic = {}}, .bound = {.lower = 0.0, .upper = 0.0}}};
    return {{.linear = {0.0}, .quadratic = {}}, variables, rows};
}

Quadratic distant()
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{
        {.function = {.linear = {1.0}, .quadratic = {}}, .bound = {.lower = kFar, .upper = kFar}}};
    return {{.linear = {0.0}, .quadratic = {}}, variables, rows};
}

Quadratic rounded()
{
    const Function objective{.linear = {0.0, 1.0}, .quadratic = {}};
    const std::vector<Bound> variables{
        {.lower = 300.0, .upper = 300.0, .own = {.absolute = 0.0, .relative = 1.0}},
        {.lower = -kInfinity, .upper = 0.0, .own = kStrict}};
    const Row row{.function = {.linear = {-4e4 / 0.99, 0.0}, .quadratic = {}},
                  .bound = {.lower = -11050333.333333334, .upper = kInfinity, .own = kStrict}};
    const std::vector<Row> rows{row};
    return {objective, variables, rows};
}

Quadratic cancelling()
{
    const Function objective{.linear = {1.0, 0.0}, .quadratic = {}};
    const std::vector<Bound> variables(2, {.lower = 0.0, .upper = kInfinity});
    const Row row{.function = {.linear = {0.1, 0.2}, .quadratic = {}},
                  .bound = {.lower = 0.3, .upper = 0.3, .own = kStrict}};
    const std::vector<Row> rows{row};
    return {objective, variables, rows};
}

Quadratic unreachable()
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {0.0}, .quadratic = {2.0}},
                                 .bound = {.lower = -1.0, .upper = -1.0}}};
    return {{.linear = {1.0}, .quadratic = {}}, variables, rows};
}

Quadratic beyond()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 1.0},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{
        {.function = {.linear = {1.0, 1.0}, .quadratic = {}},
         .bound = {.lower = 4.0, .upper = kInfinity}},
        {.function = {.linear = {1.0, -1.0}, .quadratic = {}},
         .bound = {.lower = 0.0, .upper = kInfinity}},
    };
    return {{.linear = {5.0, 1.0}, .quadratic = {}}, variables, rows};
}

struct Gate
{
    bool open = true;
    int augments = 0;
};

class Refused final : public Globalization
{
  public:
    explicit Refused(Gate &gate) : gate_(gate) {}

  private:
    void do_prepare(const Setup &) override {}
    std::optional<Accepted> do_accept(Trial &, Lengths, Real) override { return std::nullopt; }
    bool do_acceptable(const Measures &, Real) const noexcept override { return gate_.open; }
    void do_augment(const Measures &) override { ++gate_.augments; }
    void do_reset() noexcept override {}

    Gate &gate_;
};

class Leaving final : public Globalization
{
  private:
    void do_prepare(const Setup &) override {}
    std::optional<Accepted> do_accept(Trial &, Lengths lengths, Real) override
    {
        if (++turns_ == kLeaving)
        {
            return Accepted{.lengths = lengths};
        }
        return std::nullopt;
    }
    bool do_acceptable(const Measures &, Real) const noexcept override { return false; }
    void do_reset() noexcept override {}

    int turns_ = 0;
};

std::unique_ptr<Globalization> make_leaving(const Lookup &)
{
    return std::make_unique<Leaving>();
}

Factory<Globalization> refused(Gate &gate)
{
    return [&gate](const Lookup &) { return std::make_unique<Refused>(gate); };
}

class Lowered final : public Restoration
{
  public:
    explicit Lowered(Real mu) : mu_(mu) {}

  private:
    Problem *do_prepare(Form &form, Timing timing) override
    {
        return feasibility_.prepare(form, timing);
    }

    Real do_start(const Entry &entry, Iterate &inner) override
    {
        feasibility_.start(entry, inner);
        return mu_;
    }

    void do_recover(const Iterate &inner,
                    std::span<Real> x,
                    std::span<Real> s,
                    Timing timing) override
    {
        feasibility_.recover(inner, x, s, timing);
    }

    void do_multipliers(const Iterate &inner, Iterate &outer) override
    {
        feasibility_.multipliers(inner, outer);
    }

    Feasibility feasibility_;
    Real mu_;
};

Factory<Restoration> lowered(Real mu)
{
    return [mu](const Lookup &) { return std::make_unique<Lowered>(mu); };
}

class Counted final : public Barrier
{
  public:
    explicit Counted(Index &restorations) : restorations_(restorations) {}

    Real start() const noexcept override { return kStart; }

  private:
    Real do_update(Real mu, const Subproblem &subproblem, Probe &) noexcept override
    {
        return decrease(mu, subproblem);
    }

    Real do_restored(Real mu) noexcept override
    {
        ++restorations_;
        return mu;
    }

    Index &restorations_;
};

Factory<Barrier> counted(Index &restorations)
{
    return [&restorations](const Lookup &) { return std::make_unique<Counted>(restorations); };
}

Texts texts(const Events &events, EventLevel level)
{
    Texts found;
    for (const Event &event : events)
    {
        if (event.level == level)
        {
            found.push_back(event.text);
        }
    }
    return found;
}

std::string field(const Event &event, std::string_view name)
{
    for (const biyos::Field &entry : event.fields)
    {
        if (entry.name == name)
        {
            return entry.value;
        }
    }
    return {};
}

Events inside(const Events &log)
{
    Events found;
    bool restoring = false;
    for (const Event &event : log)
    {
        if (event.kind == EventKind::Message)
        {
            restoring = event.text == kStarts || (restoring && event.text != kEnds);
        }
        else if (restoring)
        {
            found.push_back(event);
        }
    }
    return found;
}

Events returned(const Events &log)
{
    Events found;
    for (std::size_t k = 1; k < log.size(); ++k)
    {
        if (log[k].kind == EventKind::Iteration && log[k - 1].text == kEnds)
        {
            found.push_back(log[k]);
        }
    }
    return found;
}

std::size_t timed(const TimingTree &tree, std::string_view name)
{
    std::size_t count = 0;
    for (const TimingTree::Node &node : tree.nodes())
    {
        if (node.name == name)
        {
            count += to_size(node.count);
        }
    }
    return count;
}

std::vector<Real> dense_jacobian(Problem &problem, std::span<const Real> y)
{
    const auto &pattern = problem.jacobian_pattern();
    const std::size_t height = to_size(pattern.height());
    std::vector<Real> values(to_size(pattern.entries()));
    std::vector<Real> dense(height * y.size());
    problem.jacobian(y, values);
    for (std::size_t j = 0; j < y.size(); ++j)
    {
        for (Offset k = pattern.starts()[j]; k < pattern.starts()[j + 1]; ++k)
        {
            const std::size_t at = to_size(k);
            dense[to_size(pattern.rows()[at]) * y.size() + j] = values[at];
        }
    }
    return dense;
}

std::vector<Real> lagrangian(Problem &problem,
                             std::span<const Real> y,
                             Real weight,
                             std::span<const Real> lambda)
{
    std::vector<Real> gradient(y.size());
    problem.gradient(y, gradient);
    const std::vector<Real> jacobian = dense_jacobian(problem, y);
    for (std::size_t j = 0; j < y.size(); ++j)
    {
        gradient[j] *= weight;
        for (std::size_t i = 0; i < lambda.size(); ++i)
        {
            gradient[j] += lambda[i] * jacobian[i * y.size() + j];
        }
    }
    return gradient;
}

std::vector<Real> shifted(std::span<const Real> y, std::size_t j, Real step)
{
    std::vector<Real> moved(y.begin(), y.end());
    moved[j] += step;
    return moved;
}

class RestorationTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.registry().add<Globalization>("refused", {}, refused(gate));
        env.registry().add<Globalization>("leaving", {}, make_leaving);
        env.registry().add<Barrier>("counted", {}, counted(restorations));
        env.registry().add<Restoration>("lowered", {}, lowered(kLowered));
        env.registry().add<Restoration>("broken", {}, lowered(kNan));
        env.events().add_hook(EventKind::Iteration, EventLevel::Info, keep(iterations));
        env.events().add_hook(EventKind::Message, EventLevel::Debug, keep(messages));
        env.events().add_hook(EventKind::Iteration, EventLevel::Info, keep(log));
        env.events().add_hook(EventKind::Message, EventLevel::Debug, keep(log));
        options.set_string(Option::IpmGlobalize, "filter");
        options.set_string(Option::IpmCorrect, "inertia");
    }

    static biyos::Hook keep(Events &events)
    {
        return [&events](const Event &event) { events.push_back(event); };
    }

    Outcome solve(Problem &problem,
                  const std::vector<Real> &start,
                  const char *restore,
                  Exit *referee = nullptr)
    {
        options.set_string(Option::IpmRestore, restore);
        iterations.clear();
        messages.clear();
        log.clear();
        tree = TimingTree();
        Form form = Form::build(problem, lookup, timing);
        const Deadline deadline(lookup, env.clock(), env.interrupt());
        return biyos::ipm::solve(form,
                                 {.start = start},
                                 env.registry(),
                                 lookup,
                                 Stopping::Kkt,
                                 deadline,
                                 timing,
                                 referee);
    }

    void expect_kept(Problem &problem)
    {
        options.set_string(Option::IpmGlobalize, "leaving");
        options.set_double(Option::FeasAbs, kLoose);
        const Outcome outcome = solve(problem, {std::sqrt(1.0 + kMissed), 0.0}, "feasibility");
        const std::vector<Real> &x = outcome.iterate.x;
        EXPECT_NEAR(x[0] * x[0] + x[1] * x[1], 1.0 + kMissed, kThin);
        EXPECT_EQ(texts(messages, EventLevel::Debug), (Texts{kStarts, kEnds}));
    }

    std::vector<Real> recovered(Problem &problem, std::vector<Real> x, std::vector<Real> s)
    {
        Form form = Form::build(problem, lookup, timing);
        Feasibility feasibility;
        const Form inner_form = Form::build(*feasibility.prepare(form, timing), lookup, timing);
        Iterate inner(inner_form.counts(), Blocks(inner_form).size());
        inner.x = std::move(x);
        inner.s = std::move(s);
        std::vector<Real> outer_x(to_size(form.counts().variables));
        std::vector<Real> outer_s(to_size(form.counts().slacks));
        feasibility.recover(inner, outer_x, outer_s, timing);
        return outer_s;
    }

    Env env;
    Options options{env};
    Lookup lookup{options};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    Events iterations;
    Events messages;
    Events log;
    Gate gate;
    Index restorations = 0;
};

}

TEST_F(RestorationTest, Unprepared)
{
    Quadratic problem = circle();
    Form form = Form::build(problem, lookup, timing);
    Iterate point(form.counts(), Blocks(form).size());
    std::vector<Real> x(point.x.size());
    std::vector<Real> s(point.s.size());
    Unrestored none;
    EXPECT_EQ(failure([&] { none.start({.point = point, .residual = {}, .mu = 1.0}, point); }),
              "internal error: restore: start before prepare");
    EXPECT_EQ(failure([&] { none.recover(point, x, s, timing); }),
              "internal error: restore: recover before prepare");
}

TEST_F(RestorationTest, None)
{
    Quadratic problem = circle();
    Form form = Form::build(problem, lookup, timing);
    Unrestored none;
    EXPECT_EQ(none.prepare(form, timing), nullptr);
    Iterate point(form.counts(), Blocks(form).size());
    EXPECT_NEAR(none.start({.point = point, .residual = {}, .mu = kMu}, point), kMu, kExact);
}

TEST_F(RestorationTest, Shape)
{
    Quadratic problem = mixed();
    Form form = Form::build(problem, lookup, timing);
    Feasibility feasibility;
    Problem &elastic = *feasibility.prepare(form, timing);
    EXPECT_EQ(elastic.shape().variables, 6);
    EXPECT_EQ(elastic.shape().rows, 2);
    const auto variables = elastic.variable_bounds();
    EXPECT_EQ(std::vector<Real>(variables.lower.begin(), variables.lower.end()),
              (std::vector<Real>{0.0, -kInfinity, 0.0, 0.0, 0.0, 0.0}));
    EXPECT_EQ(std::vector<Real>(variables.upper.begin(), variables.upper.end()),
              (std::vector<Real>{2.0, kInfinity, kInfinity, kInfinity, kInfinity, kInfinity}));
    EXPECT_EQ(variables.own[5].absolute, 0.0);
    EXPECT_EQ(variables.own[5].relative, 0.0);
    EXPECT_TRUE(std::isnan(variables.own[0].absolute));
    const auto rows = elastic.row_bounds();
    EXPECT_EQ(std::vector<Real>(rows.lower.begin(), rows.lower.end()),
              (std::vector<Real>{3.0, -kInfinity}));
    EXPECT_EQ(std::vector<Real>(rows.upper.begin(), rows.upper.end()),
              (std::vector<Real>{3.0, 1.0}));
    EXPECT_EQ(Form::build(elastic, lookup, timing).counts().slacks, 1);
}

TEST_F(RestorationTest, Extents)
{
    Shaped shaped;
    shaped.edges = {{.lower = 0.0}};
    Form form = Form::build(shaped, lookup, timing);
    Feasibility feasibility;
    const Problem &elastic = *feasibility.prepare(form, timing);
    const std::vector<Extent> extents = elastic.extents(elastic.variable_bounds());
    ASSERT_EQ(extents.size(), 3U);
    EXPECT_EQ(extents[0].lower, 0.0);
    EXPECT_EQ(extents[1].lower, -kInfinity);
}

TEST_F(RestorationTest, Affine)
{
    Quadratic bent = tables();
    Form curved = Form::build(bent, lookup, timing);
    EXPECT_FALSE(Feasibility().prepare(curved, timing)->affine());
    Quadratic straight = equality();
    Form flat = Form::build(straight, lookup, timing);
    EXPECT_TRUE(Feasibility().prepare(flat, timing)->affine());
}

TEST_F(RestorationTest, Cones)
{
    Shaped shaped;
    cone(shaped);
    Form form = Form::build(shaped, lookup, timing);
    Feasibility feasibility;
    const Form inner = Form::build(*feasibility.prepare(form, timing), lookup, timing);
    const auto outer = form.slices();
    const auto slices = inner.slices();
    ASSERT_EQ(slices.size(), outer.size());
    const std::vector<std::vector<Index>> columns{{1, 9, 0}, {1, 1, 8}, {0, 1, 9}, {}};
    for (std::size_t k = 0; k < slices.size(); ++k)
    {
        EXPECT_EQ(slices[k].kind, outer[k].kind);
        EXPECT_EQ(slices[k].parameters, outer[k].parameters);
        EXPECT_EQ(slices[k].selection.columns, columns[k]) << "cone " << k;
        EXPECT_EQ(slices[k].selection.signs, outer[k].selection.signs);
        EXPECT_EQ(slices[k].selection.offsets, outer[k].selection.offsets);
    }
}

TEST_F(RestorationTest, Derivatives)
{
    constexpr Real kWeight = 2.0;
    Quadratic problem = mixed();
    Form form = Form::build(problem, lookup, timing);
    Feasibility feasibility;
    Problem &elastic = *feasibility.prepare(form, timing);
    const Form inner_form = Form::build(elastic, lookup, timing);
    Iterate point(form.counts(), Blocks(form).size());
    Iterate inner(inner_form.counts(), Blocks(inner_form).size());
    point.x = {0.5, -2.0};
    const std::vector<Real> residual{0.2, -0.4};
    const Real mu = feasibility.start({.point = point, .residual = residual, .mu = kMu}, inner);
    EXPECT_NEAR(mu, 0.4, kExact);
    const std::vector<Real> y{0.7, -0.2, 0.3, 0.1, 0.4, 0.2};
    const std::vector<Real> lambda{1.5, -0.5};
    std::vector<Real> gradient(y.size());
    std::vector<Real> rows(2);
    const auto &pattern = elastic.hessian_pattern();
    std::vector<Real> hessian(to_size(pattern.entries()));
    elastic.gradient(y, gradient);
    elastic.rows(y, rows);
    elastic.hessian(y, kWeight, lambda, hessian);
    const std::vector<Real> jacobian = dense_jacobian(elastic, y);
    EXPECT_NEAR(gradient[0], std::sqrt(mu) * (y[0] - 0.5), kNear);
    EXPECT_NEAR(gradient[1], std::sqrt(mu) * 0.25 * (y[1] + 2.0), kNear);
    EXPECT_NEAR(rows[0], 0.49 - 0.4 - 0.3 + 0.4, kNear);
    for (std::size_t j = 0; j < y.size(); ++j)
    {
        const std::vector<Real> ahead = shifted(y, j, kStep);
        const std::vector<Real> behind = shifted(y, j, -kStep);
        const Real slope = (elastic.objective(ahead) - elastic.objective(behind)) / (2.0 * kStep);
        EXPECT_NEAR(slope, gradient[j], kNear);
        std::vector<Real> rows_ahead(2);
        std::vector<Real> rows_behind(2);
        elastic.rows(ahead, rows_ahead);
        elastic.rows(behind, rows_behind);
        for (std::size_t i = 0; i < rows.size(); ++i)
        {
            const Real change = (rows_ahead[i] - rows_behind[i]) / (2.0 * kStep);
            EXPECT_NEAR(change, jacobian[i * y.size() + j], kNear);
        }
        const std::vector<Real> forward = lagrangian(elastic, ahead, kWeight, lambda);
        const std::vector<Real> backward = lagrangian(elastic, behind, kWeight, lambda);
        for (Offset k = pattern.starts()[j]; k < pattern.starts()[j + 1]; ++k)
        {
            const std::size_t i = to_size(pattern.rows()[to_size(k)]);
            const Real change = (forward[i] - backward[i]) / (2.0 * kStep);
            EXPECT_NEAR(change, hessian[to_size(k)], kNear);
        }
    }
}

TEST_F(RestorationTest, Scale)
{
    Quadratic problem = mixed();
    Form form = Form::build(problem, lookup, timing);
    Feasibility feasibility;
    Form inner_form = Form::build(*feasibility.prepare(form, timing), lookup, timing);
    Values values = inner_form.values();
    inner_form.evaluate(kSteep, values, timing);
    EXPECT_EQ(values.restoration, 3.0 * Feasibility::kPenalty);
    inner_form.evaluate(kGentle, values, timing);
    EXPECT_EQ(values.restoration, 2.0 * Feasibility::kPenalty);
    Values outer = form.values();
    form.evaluate(kAside, outer, timing);
    EXPECT_FALSE(outer.restoration);
}

TEST_F(RestorationTest, Recorded)
{
    Quadratic problem = mixed();
    Form form = Form::build(problem, lookup, timing);
    Feasibility feasibility;
    Form inner_form = Form::build(*feasibility.prepare(form, timing), lookup, timing);
    const Blocks blocks(inner_form);
    Iterate inner(inner_form.counts(), blocks.size());
    inner.x = kSteep;
    Values values = inner_form.values();
    inner_form.evaluate(inner.x, values, timing);
    std::vector<Real> trial(values.jacobian.size());
    inner_form.jacobian_at(kGentle, trial);
    const Residuals residuals(inner_form.counts(), blocks.size());
    Recorder recorder(inner_form, blocks, Tolerances(lookup));
    const auto record = recorder.record(values, inner, residuals, timing);
    EXPECT_EQ(record.scales.restoration, 3.0 * Feasibility::kPenalty);
}

TEST_F(RestorationTest, Charged)
{
    constexpr Real kProduct = 1e-10;
    constexpr Real kGap = 1e-12;
    Quadratic problem = disc();
    Form form = Form::build(problem, lookup, timing);
    Feasibility feasibility;
    Form inner_form = Form::build(*feasibility.prepare(form, timing), lookup, timing);
    const Blocks blocks(inner_form);
    Iterate inner(inner_form.counts(), blocks.size());
    inner.x = {0.5, 0.0, 1.0, 1.0};
    inner.s = {1.0 - kGap};
    std::vector<Real> u(to_size(blocks.size()));
    blocks.select(inner.x, inner.s, u);
    for (std::size_t i = 0; i < u.size(); ++i)
    {
        inner.w[i] = kProduct / u[i];
    }
    Values values = inner_form.values();
    inner_form.evaluate(inner.x, values, timing);
    const Residuals residuals(inner_form.counts(), blocks.size());
    Recorder recorder(inner_form, blocks, Tolerances(lookup));
    const auto record = recorder.record(values, inner, residuals, timing);
    Policy policy(env.registry(), lookup, restoration_slots_of(Stopping::Kkt));
    const Check &complementarity = check_of(policy.decide(record, timing), kComplementarity);
    EXPECT_EQ(complementarity.verdict, Verdict::Failed);
    EXPECT_GT(complementarity.value, *record.complementarity);
}

TEST_F(RestorationTest, Reweighted)
{
    Quadratic problem = mixed();
    Form form = Form::build(problem, lookup, timing);
    Feasibility feasibility;
    Problem &elastic = *feasibility.prepare(form, timing);
    const Form inner_form = Form::build(elastic, lookup, timing);
    Iterate point(form.counts(), Blocks(form).size());
    Iterate inner(inner_form.counts(), Blocks(inner_form).size());
    point.x = {0.5, -2.0};
    const std::vector<Real> residual{0.2, -0.4};
    const Real mu = feasibility.start({.point = point, .residual = residual, .mu = kMu}, inner);
    const std::vector<Real> y{0.7, -0.2, 0.3, 0.1, 0.4, 0.2};
    std::vector<Real> gradient(y.size());
    std::vector<Real> hessian(to_size(elastic.hessian_pattern().entries()));
    std::vector<Real> bare(hessian.size());
    const std::vector<Real> lambda{0.0, 0.0};
    EXPECT_TRUE(elastic.weighted());
    EXPECT_FALSE(elastic.reweight({.mu = mu}, y));
    EXPECT_TRUE(elastic.reweight({.mu = kLowered}, y));
    EXPECT_FALSE(elastic.reweight({.mu = kLowered}, y));
    elastic.gradient(y, gradient);
    elastic.hessian(y, 1.0, lambda, hessian);
    elastic.hessian(y, 0.0, lambda, bare);
    const Real zeta = std::sqrt(kLowered);
    EXPECT_NEAR(gradient[0], zeta * (y[0] - 0.5), kExact);
    EXPECT_NEAR(gradient[1], zeta * 0.25 * (y[1] + 2.0), kExact);
    const auto starts = elastic.hessian_pattern().starts();
    EXPECT_NEAR(hessian[to_size(starts[0])] - bare[to_size(starts[0])], zeta, kExact);
    EXPECT_NEAR(hessian[to_size(starts[1])] - bare[to_size(starts[1])], zeta * 0.25, kExact);
    const Real proximity = 0.5 * zeta * (0.04 + 0.25 * 3.24);
    EXPECT_NEAR(elastic.objective(y), Feasibility::kPenalty + proximity, kClose);
}

TEST_F(RestorationTest, Recentred)
{
    Quadratic problem = trailing();
    Form form = Form::build(problem, lookup, timing);
    Feasibility feasibility;
    Problem &elastic = *feasibility.prepare(form, timing);
    const Form inner_form = Form::build(elastic, lookup, timing);
    const Iterate point(form.counts(), Blocks(form).size());
    Iterate inner(inner_form.counts(), Blocks(inner_form).size());
    const std::vector<Real> residual{1.0, 0.0};
    EXPECT_EQ(feasibility.start({.point = point, .residual = residual, .mu = 1.0}, inner), 1.0);
    inner.x = {4.0, 0.5, 1.0, 1.0, 1.0, 1.0};
    feasibility.recentre(inner, kInfinity);
    EXPECT_TRUE(elastic.reweight({.mu = 1.0}, inner.x));
    EXPECT_FALSE(elastic.reweight({.mu = 1.0}, inner.x));
    std::vector<Real> gradient(inner.x.size());
    elastic.gradient(std::vector<Real>{5.0, 1.5, 0.0, 0.0, 0.0, 0.0}, gradient);
    EXPECT_NEAR(gradient[0], 1.0 / 16.0, kExact);
    EXPECT_NEAR(gradient[1], 1.0, kExact);
    feasibility.recentre(inner, kInfinity);
    feasibility.start({.point = point, .residual = residual, .mu = 1.0}, inner);
    EXPECT_FALSE(elastic.reweight({.mu = 1.0}, inner.x));
}

TEST_F(RestorationTest, Weighed)
{
    Quadratic problem = trailing();
    Form form = Form::build(problem, lookup, timing);
    Feasibility feasibility;
    Problem &elastic = *feasibility.prepare(form, timing);
    const Form inner_form = Form::build(elastic, lookup, timing);
    const Iterate point(form.counts(), Blocks(form).size());
    Iterate inner(inner_form.counts(), Blocks(inner_form).size());
    const std::vector<Real> residual{1.0, 0.0};
    const std::vector<Real> x{1.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    std::vector<Real> gradient(x.size());
    for (const auto &[excess, weight] :
         {std::pair{-4.0, 0.0}, {0.4, 0.1}, {2.0, 0.5}, {8.0, 1.0}, {0.4, 0.1}})
    {
        feasibility.recentre(inner, excess);
        EXPECT_TRUE(elastic.reweight({.mu = 1.0}, x));
        elastic.gradient(x, gradient);
        EXPECT_NEAR(gradient[0], weight, kExact) << excess;
    }
    feasibility.start({.point = point, .residual = residual, .mu = 1.0}, inner);
    elastic.reweight({.mu = 1.0}, x);
    elastic.gradient(x, gradient);
    EXPECT_NEAR(gradient[0], 1.0, kExact);
}

TEST_F(RestorationTest, Trial)
{
    Shaped problem;
    problem.trial_row = 2.0;
    Form form = Form::build(problem, lookup, timing);
    Feasibility feasibility;
    Problem &elastic = *feasibility.prepare(form, timing);
    const std::vector<Real> y{0.5, 0.25, 1.0};
    std::vector<Real> rows{0.0};
    EXPECT_EQ(elastic.trial(y, rows), elastic.objective(y));
    EXPECT_EQ(rows, std::vector<Real>{2.75});
    rows = {0.0};
    elastic.rows(y, rows);
    EXPECT_EQ(rows, std::vector<Real>{0.75});
}

TEST_F(RestorationTest, Overflow)
{
    Shaped problem;
    problem.trial_value = kInfinity;
    Form form = Form::build(problem, lookup, timing);
    Feasibility feasibility;
    Problem &elastic = *feasibility.prepare(form, timing);
    std::vector<Real> rows{0.0};
    EXPECT_EQ(elastic.trial(std::vector<Real>{0.5, 0.25, 1.0}, rows), kInfinity);
}

TEST_F(RestorationTest, Start)
{
    Quadratic problem = mixed();
    Form form = Form::build(problem, lookup, timing);
    Feasibility feasibility;
    const Form inner_form = Form::build(*feasibility.prepare(form, timing), lookup, timing);
    Iterate point(form.counts(), Blocks(form).size());
    Iterate inner(inner_form.counts(), Blocks(inner_form).size());
    point.x = {-1.0, 0.3};
    point.s = {5.0};
    point.w = {2000.0, 3.0, 4.0};
    inner.lambda = {9.0, 9.0};
    for (const auto &[residual, expected] : {std::pair{std::vector<Real>{0.5, -0.5}, 0.5},
                                             std::pair{std::vector<Real>{1e-5, 0.0}, kMu}})
    {
        const Real mu = feasibility.start({.point = point, .residual = residual, .mu = kMu}, inner);
        EXPECT_NEAR(mu, expected, kExact);
        EXPECT_GT(inner.x[0], form.relaxed().x.lower[0]);
        EXPECT_LT(inner.x[0], 0.0);
        EXPECT_NEAR(inner.x[1], 0.3, kNear);
        EXPECT_GT(inner.s[0], 1.0);
        EXPECT_LT(inner.s[0], form.relaxed().s.upper[0]);
        EXPECT_EQ(inner.lambda, (std::vector<Real>{0.0, 0.0}));
        EXPECT_NEAR(inner.w[0], Feasibility::kPenalty, kNear);
        EXPECT_NEAR(inner.w[5], 3.0, kNear);
        EXPECT_NEAR(inner.w[6], 4.0, kNear);
        for (std::size_t i = 0; i < residual.size(); ++i)
        {
            const Real p = inner.x[2 + i];
            const Real n = inner.x[4 + i];
            EXPECT_GT(p, 0.0);
            EXPECT_GT(n, 0.0);
            EXPECT_NEAR(p - n, residual[i], kExact);
            EXPECT_NEAR(inner.w[1 + i] * p, mu, kExact);
            EXPECT_NEAR(inner.w[3 + i] * n, mu, kExact);
            EXPECT_NEAR(mu / p + mu / n, 2.0 * Feasibility::kPenalty, kClose);
        }
    }
}

TEST_F(RestorationTest, Mapped)
{
    Quadratic problem = mixed();
    Form form = Form::build(problem, lookup, timing);
    Feasibility feasibility;
    const Form inner_form = Form::build(*feasibility.prepare(form, timing), lookup, timing);
    Iterate inner(inner_form.counts(), Blocks(inner_form).size());
    inner.x = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};
    inner.s = {7.0};
    std::vector<Real> x(2);
    std::vector<Real> s(1);
    TimingTree evaluated;
    feasibility.recover(inner, x, s, {env.stream(), evaluated});
    EXPECT_EQ(x, (std::vector<Real>{1.0, 2.0}));
    EXPECT_EQ(s, (std::vector<Real>{-1.0}));
    EXPECT_EQ(timed(evaluated, "evaluate"), 1U);
}

TEST_F(RestorationTest, Members)
{
    Quadratic problem = trailing();
    EXPECT_EQ(recovered(problem, {1.0, 2.0, 3.0, 4.0, 5.0, 6.0}, {7.0}), (std::vector<Real>{3.0}));
}

TEST_F(RestorationTest, Violated)
{
    Quadratic problem = mixed();
    EXPECT_EQ(recovered(problem, {2.0, -4.0, 3.0, 4.0, 5.0, 6.0}, {0.5}), (std::vector<Real>{0.5}));
}

TEST_F(RestorationTest, Below)
{
    Quadratic problem = trailing();
    EXPECT_EQ(recovered(problem, {-5.0, 1.0, 3.0, 4.0, 5.0, 6.0}, {0.5}), (std::vector<Real>{0.5}));
}

TEST_F(RestorationTest, Boundary)
{
    Quadratic problem = trailing();
    const Form form = Form::build(problem, lookup, timing);
    const Real lower = form.relaxed().s.lower[0];
    const Real upper = form.relaxed().s.upper[0];
    const Real low = lower + Tolerances::bound_move(lower);
    const Real high = upper - Tolerances::bound_move(upper);
    const std::vector<Real> kept{0.5};
    for (const Real row : {low, high})
    {
        EXPECT_EQ(recovered(problem, {row, 0.0, 3.0, 4.0, 5.0, 6.0}, kept), kept);
    }
}

TEST_F(RestorationTest, Recover)
{
    Quadratic problem = disc(1.0);
    const Outcome unrestored = solve(problem, kAside, "none");
    EXPECT_EQ(unrestored.report.status, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(texts(messages, EventLevel::Warning), Texts{kLineSearch});
    EXPECT_EQ(timed(tree, "recovery"), 0U);
    const Outcome restored = solve(problem, kAside, "feasibility");
    EXPECT_EQ(restored.report.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(restored.report.claim, Claim::Local);
    EXPECT_NEAR(restored.iterate.x[0], -1.0 / std::sqrt(5.0), kNear);
    EXPECT_NEAR(restored.iterate.x[1], -2.0 / std::sqrt(5.0), kNear);
    EXPECT_TRUE(texts(messages, EventLevel::Warning).empty());
    const Texts debug = texts(messages, EventLevel::Debug);
    ASSERT_FALSE(debug.empty());
    EXPECT_EQ(debug.size() % 2, 0U);
    for (std::size_t k = 0; k < debug.size(); ++k)
    {
        EXPECT_EQ(debug[k], k % 2 == 0 ? kStarts : kEnds);
    }
    EXPECT_EQ(timed(tree, "restore"), debug.size() / 2);
    EXPECT_EQ(timed(tree, "recovery"), 1U);
    ASSERT_EQ(iterations.size(), to_size(restored.iterations) + 1);
    for (std::size_t k = 0; k < iterations.size(); ++k)
    {
        EXPECT_EQ(field(iterations[k], "iter"), text_of(biyos::to_index(k)));
    }
    const Events inner = inside(log);
    ASSERT_FALSE(inner.empty());
    for (const Event &event : inner)
    {
        EXPECT_NE(field(event, "accept"), "none");
    }
    const Events back = returned(log);
    ASSERT_EQ(back.size(), debug.size() / 2);
    for (const Event &event : back)
    {
        EXPECT_EQ(field(event, "step"), "1");
    }
}

TEST_F(RestorationTest, Unneeded)
{
    Quadratic problem = disc();
    const Outcome outcome = solve(problem, kCorner, "none");
    EXPECT_EQ(outcome.report.status, TerminationStatus::LocallySolved);
    EXPECT_NEAR(outcome.iterate.x[0], -1.0 / std::sqrt(5.0), kSolution);
    EXPECT_NEAR(outcome.iterate.x[1], -2.0 / std::sqrt(5.0), kSolution);
    EXPECT_TRUE(texts(messages, EventLevel::Warning).empty());
}

TEST_F(RestorationTest, Return)
{
    options.set_string(Option::IpmGlobalize, "refused");
    Quadratic problem = pushed();
    solve(problem, {0.0, -5.0}, "feasibility");
    const Events back = returned(log);
    ASSERT_FALSE(back.empty());
    EXPECT_LT(std::stod(field(back.front(), "zstep")), 1.0);
    EXPECT_GT(std::stod(field(back.front(), "compl")),
              kCentred * std::stod(field(back.front(), "mu")));
    for (const Event &event : back)
    {
        EXPECT_EQ(field(event, "moved"), "0");
        EXPECT_EQ(field(event, "nonfinite"), "0");
    }
    EXPECT_EQ(to_size(gate.augments), back.size());
}

TEST_F(RestorationTest, Kept)
{
    options.set_string(Option::IpmGlobalize, "refused");
    Quadratic problem = pushed();
    solve(problem, {0.0, -5.0}, "feasibility");
    const Events back = returned(log);
    ASSERT_FALSE(back.empty());
    options.set_int(Option::IterationLimit, std::stoi(field(back.front(), "iter")));
    const Outcome left = solve(problem, {0.0, -5.0}, "feasibility");
    ASSERT_EQ(returned(log).size(), 1U);
    options.set_int(Option::IterationLimit, 0);
    const Outcome entered = solve(problem, {0.0, -5.0}, "feasibility");
    ASSERT_EQ(left.iterate.lambda.size(), 1U);
    ASSERT_EQ(entered.iterate.lambda.size(), 1U);
    EXPECT_DOUBLE_EQ(left.iterate.lambda[0], entered.iterate.lambda[0]);
}

TEST_F(RestorationTest, Shifted)
{
    options.set_string(Option::IpmGlobalize, "refused");
    options.set_string(Option::IpmBarrier, "counted");
    Quadratic problem = pushed();
    solve(problem, {0.0, -5.0}, "feasibility");
    const Events back = returned(log);
    ASSERT_FALSE(back.empty());
    EXPECT_EQ(to_size(restorations), back.size());
}

TEST_F(RestorationTest, Lowered)
{
    options.set_string(Option::IpmGlobalize, "refused");
    Quadratic problem = pushed();
    solve(problem, {0.0, -5.0}, "lowered");
    const Events inner = inside(log);
    ASSERT_FALSE(inner.empty());
    EXPECT_LE(std::stod(field(inner.front(), "mu")), kLowered);
}

TEST_F(RestorationTest, Loosened)
{
    Quadratic problem = shell();
    expect_kept(problem);
}

TEST_F(RestorationTest, LoosenedTarget)
{
    Quadratic problem = disc(1.0);
    expect_kept(problem);
}

TEST_F(RestorationTest, Distant)
{
    options.set_string(Option::IpmGlobalize, "refused");
    Quadratic problem = distant();
    solve(problem, {0.0}, "feasibility");
    const Events back = returned(log);
    ASSERT_FALSE(back.empty());
    EXPECT_LT(std::stod(field(back.front(), "primal")), kShrink * kFar);
}

TEST_F(RestorationTest, Closed)
{
    options.set_string(Option::IpmGlobalize, "refused");
    gate.open = false;
    Quadratic problem = disc();
    const Outcome outcome = solve(problem, kCorner, "feasibility");
    EXPECT_EQ(outcome.report.status, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(texts(messages, EventLevel::Warning), Texts{kStopped});
    EXPECT_EQ(texts(messages, EventLevel::Debug), (Texts{kStarts, kEnds}));
    EXPECT_EQ(gate.augments, 1);
}

TEST_F(RestorationTest, Infeasible)
{
    options.set_string(Option::IpmGlobalize, "refused");
    gate.open = false;
    Quadratic problem = unreachable();
    const Outcome outcome = solve(problem, {1.0}, "feasibility");
    EXPECT_EQ(outcome.report.status, TerminationStatus::LocallyInfeasible);
    EXPECT_EQ(outcome.report.claim, Claim::Local);
    EXPECT_EQ(check_of(outcome.report, kFeasibility).verdict, Verdict::Failed);
    EXPECT_NEAR(outcome.iterate.x[0], 0.0, kNear);
    EXPECT_TRUE(texts(messages, EventLevel::Warning).empty());
    EXPECT_EQ(texts(messages, EventLevel::Debug), (Texts{kStarts, kEnds}));
}

TEST_F(RestorationTest, Rounded)
{
    options.set_string(Option::IpmGlobalize, "refused");
    gate.open = false;
    Quadratic problem = rounded();
    const Outcome outcome = solve(problem, {300.0, 0.0}, "feasibility");
    EXPECT_EQ(outcome.report.status, TerminationStatus::LocallyInfeasible);
    EXPECT_EQ(outcome.report.claim, Claim::Local);
    EXPECT_TRUE(texts(messages, EventLevel::Warning).empty());
}

TEST_F(RestorationTest, Certificate)
{
    options.set_string(Option::IpmGlobalize, "refused");
    gate.open = false;
    Quadratic problem = beyond();
    const Outcome outcome = solve(problem, {0.5, 1.0}, "feasibility");
    EXPECT_EQ(outcome.report.status, TerminationStatus::LocallyInfeasible);
    const auto &[x, s, lambda, w] = outcome.iterate;
    EXPECT_NEAR(x[0], 1.0, kNear);
    for (const Real multiplier : {lambda[0], lambda[1], w[2], w[3], 0.5 * (w[1] - w[0])})
    {
        EXPECT_NEAR(multiplier / Feasibility::kPenalty, 1.0, kNear);
    }
}

TEST_F(RestorationTest, Limited)
{
    options.set_string(Option::IpmGlobalize, "refused");
    options.set_int(Option::IterationLimit, 2);
    gate.open = false;
    Quadratic problem = unreachable();
    const Outcome outcome = solve(problem, {1.0}, "feasibility");
    EXPECT_EQ(outcome.report.status, TerminationStatus::IterationLimit);
    EXPECT_EQ(outcome.report.claim, Claim::None);
    EXPECT_TRUE(texts(messages, EventLevel::Warning).empty());
}

TEST_F(RestorationTest, Nearest)
{
    options.set_string(Option::IpmGlobalize, "refused");
    gate.open = false;
    Quadratic problem = receding(0.0);
    Real least = kInfinity;
    for (Index limit = 0; limit < 16; ++limit)
    {
        options.set_int(Option::IterationLimit, limit);
        const Outcome outcome = solve(problem, {kAway, 1.0 / kAway}, "feasibility");
        const std::vector<Real> &x = outcome.iterate.x;
        const Real missed = (std::max)(std::abs(x[0] * x[1] - 1.0), x[1]);
        EXPECT_EQ(outcome.report.status, TerminationStatus::IterationLimit);
        EXPECT_LE(missed, 1.0 / kAway) << limit;
        least = (std::min)(least, missed);
    }
    EXPECT_LT(least, 0.5 / kAway);
}

TEST_F(RestorationTest, Stalled)
{
    options.set_string(Option::IpmGlobalize, "refused");
    gate.open = false;
    Quadratic problem = receding(0.0);
    const Outcome outcome = solve(problem, {kAway, 1.0 / kAway}, "lowered");
    EXPECT_EQ(outcome.report.status, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(outcome.report.claim, Claim::None);
    EXPECT_EQ(texts(messages, EventLevel::Warning), (Texts{kStalls, kStopped}));
    EXPECT_GT(timed(tree, "evidence"), 0U);
}

TEST_F(RestorationTest, Faint)
{
    options.set_string(Option::IpmGlobalize, "refused");
    gate.open = false;
    Quadratic problem = faint();
    const Outcome outcome = solve(problem, {0.0}, "feasibility");
    EXPECT_EQ(outcome.report.status, TerminationStatus::LocallyInfeasible);
    EXPECT_EQ(outcome.report.claim, Claim::Local);
}

TEST_F(RestorationTest, Unconfirmed)
{
    options.set_string(Option::IpmGlobalize, "refused");
    gate.open = false;
    Quadratic problem = single();
    EXPECT_EQ(solve(problem, {1.0}, "feasibility").report.status, TerminationStatus::LocallySolved);
    Counting refusing(0);
    const Outcome outcome = solve(problem, {1.0}, "feasibility", &refusing);
    EXPECT_EQ(outcome.report.status, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(outcome.report.claim, Claim::None);
    EXPECT_EQ(refusing.runs, 1);
    EXPECT_EQ(texts(messages, EventLevel::Warning), Texts{kStopped});
}

TEST_F(RestorationTest, Broken)
{
    options.set_string(Option::IpmGlobalize, "refused");
    gate.open = false;
    Quadratic problem = unreachable();
    const Outcome outcome = solve(problem, {1.0}, "broken");
    EXPECT_EQ(outcome.report.status, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(outcome.report.claim, Claim::None);
    const Texts warnings = texts(messages, EventLevel::Warning);
    ASSERT_FALSE(warnings.empty());
    EXPECT_EQ(warnings.back(), kStopped);
}

TEST_F(RestorationTest, Feasible)
{
    options.set_string(Option::IpmGlobalize, "refused");
    Quadratic problem = equality();
    const Outcome outcome = solve(problem, {1.0, 1.0}, "feasibility");
    EXPECT_EQ(outcome.report.status, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(outcome.report.claim, Claim::None);
    EXPECT_EQ(texts(messages, EventLevel::Warning), Texts{kLineSearch});
    EXPECT_TRUE(texts(messages, EventLevel::Debug).empty());
    EXPECT_EQ(timed(tree, "restore"), 0U);
    EXPECT_EQ(timed(tree, "recovery"), 0U);
}

TEST_F(RestorationTest, Cancelling)
{
    options.set_string(Option::IpmGlobalize, "refused");
    gate.open = false;
    Quadratic problem = cancelling();
    const Outcome outcome = solve(problem, {1.0, 1.0}, "feasibility");
    EXPECT_EQ(check_of(outcome.report, kFeasibility).verdict, Verdict::Failed);
    EXPECT_NE(outcome.report.status, TerminationStatus::LocallyInfeasible);
    EXPECT_TRUE(texts(messages, EventLevel::Debug).empty());
}

TEST_F(RestorationTest, Correction)
{
    options.set_string(Option::IpmCorrect, "fixed");
    Quadratic problem = circle();
    const Outcome unrestored = solve(problem, {0.0, 0.0}, "none");
    EXPECT_EQ(unrestored.report.status, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(texts(messages, EventLevel::Warning), Texts{kInertia});
    EXPECT_TRUE(texts(messages, EventLevel::Debug).empty());
    const Outcome restored = solve(problem, {0.0, 0.0}, "feasibility");
    EXPECT_EQ(restored.report.status, TerminationStatus::LocallySolved);
    EXPECT_TRUE(texts(messages, EventLevel::Warning).empty());
    EXPECT_NEAR(restored.iterate.x[0], 2.0 * std::numbers::sqrt2, kNear);
    EXPECT_NEAR(restored.iterate.x[1], 0.0, kNear);
    const Texts debug = texts(messages, EventLevel::Debug);
    ASSERT_FALSE(debug.empty());
    EXPECT_EQ(debug.front(), kStarts);
    EXPECT_GT(timed(tree, "restore"), 0U);
    EXPECT_GT(restored.iterations, unrestored.iterations);
}

TEST(RecoveryTest, Reached)
{
    Gate gate;
    Refused globalization(gate);
    globalization.prepare({});
    const Goal goal{.globalization = globalization, .theta = 1.0, .mu = kMu};
    EXPECT_TRUE(reached({.theta = 0.9, .objective = 1.0, .barrier = 1.0}, goal));
    EXPECT_FALSE(reached({.theta = 0.95, .objective = 1.0, .barrier = 1.0}, goal));
    EXPECT_FALSE(reached({.theta = 0.5, .objective = kNan, .barrier = 1.0}, goal));
    EXPECT_FALSE(reached({.theta = 0.5, .objective = 1.0, .barrier = kInfinity}, goal));
    gate.open = false;
    EXPECT_FALSE(reached({.theta = 0.5, .objective = 1.0, .barrier = 1.0}, goal));
}
