#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/utils/trial.hpp"
#include "quadratic.hpp"
#include "spans.hpp"

#include <gtest/gtest.h>

#include <utility>
#include <vector>

namespace
{

using biyos::Env;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Options;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::Tolerances;
using biyos::ipm::Blocks;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Line;
using biyos::ipm::measure;
using biyos::ipm::Measures;
using biyos::ipm::Residuals;
using biyos::ipm::Slope;
using biyos::ipm::Values;
using biyos::ipm::Violation;
using biyos::test::Bound;
using biyos::test::Quadratic;
using biyos::test::Row;
using biyos::test::Spans;
using biyos::test::spans;

constexpr Real kStep = 1e-6;
constexpr Real kNear = 1e-6;

Quadratic sample()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = kInfinity},
                                       {.lower = 0.0, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {1.0, 2.0}, .quadratic = {}},
                                 .bound = {.lower = 2.0, .upper = 2.0}},
                                {.function = {.linear = {1.0, -1.0}, .quadratic = {}},
                                 .bound = {.lower = -kInfinity, .upper = 1.0}}};
    return Quadratic({.linear = {1.0, 3.0}, .quadratic = {1.0, 0.0, 0.0, 1.0}}, variables, rows);
}

Iterate start(const Form &form, const Blocks &blocks)
{
    Iterate iterate(form.counts(), blocks.size());
    iterate.x = {1.0, 2.0};
    iterate.s = {0.5};
    return iterate;
}

Iterate along(const Form &form, const Blocks &blocks)
{
    Iterate direction(form.counts(), blocks.size());
    direction.x = {0.5, -0.5};
    direction.s = {0.25};
    return direction;
}

struct Scene
{
    Scene(Form &form, const Blocks &blocks, const Violation &violation, Iterate at, Timing timing)
        : values(form.values()), iterate(std::move(at)), direction(along(form, blocks)),
          residuals(form.counts(), blocks.size()),
          line(form, blocks, violation, {values, iterate, direction, residuals}, timing)
    {
        form.evaluate(iterate.x, values, timing);
        measure(form, blocks, values, iterate, 0.0, residuals, timing);
    }

    Values values;
    Iterate iterate;
    Iterate direction;
    Residuals residuals;
    Line line;
};

class LineTest : public testing::Test
{
  protected:
    Env env;
    Options options{env};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    Quadratic problem = sample();
    Form form = Form::build(problem, Lookup(options), timing);
    Blocks blocks{form};
    Violation violation{form, Tolerances(Lookup(options))};
    Scene scene{form, blocks, violation, start(form, blocks), timing};
};

}

TEST_F(LineTest, Current)
{
    const Measures current = scene.line.current();
    EXPECT_DOUBLE_EQ(current.theta, 3.0 / violation.weights()[0] + 1.5 / violation.weights()[1]);
    EXPECT_DOUBLE_EQ(current.objective, 9.5);
}

TEST_F(LineTest, Moved)
{
    Iterate moved = start(form, blocks);
    move(moved, scene.direction, 0.5, 0.0);
    Scene there(form, blocks, violation, moved, timing);
    TimingTree timed;
    Line line(form,
              blocks,
              violation,
              {scene.values, scene.iterate, scene.direction, scene.residuals},
              {env.stream(), timed});
    const Measures trial = line.at(0.5);
    const Measures expected = there.line.current();
    EXPECT_DOUBLE_EQ(trial.theta, expected.theta);
    EXPECT_DOUBLE_EQ(trial.objective, expected.objective);
    EXPECT_DOUBLE_EQ(trial.barrier, expected.barrier);
    EXPECT_EQ(spans(timed, TimingTree::kNone), (Spans{{"evaluate", 1}}));
}

TEST_F(LineTest, Slope)
{
    const Slope slope = scene.line.slope();
    const Measures ahead = scene.line.at(kStep);
    const Measures behind = scene.line.at(-kStep);
    EXPECT_NEAR(slope.objective, (ahead.objective - behind.objective) / (2.0 * kStep), kNear);
    EXPECT_NEAR(slope.barrier, (ahead.barrier - behind.barrier) / (2.0 * kStep), kNear);
    EXPECT_DOUBLE_EQ(slope.objective, -1.5);
}
