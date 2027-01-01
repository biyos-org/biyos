#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "held.hpp"
#include "ipm/block/block.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/block/orthant.hpp"
#include "ipm/form/form.hpp"
#include "linalg/sparse/pattern.hpp"
#include "quadratic.hpp"
#include "shaped.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::kEpsilon;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Offset;
using biyos::Options;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::Tolerances;
using biyos::ipm::Blocks;
using biyos::ipm::Duals;
using biyos::ipm::Form;
using biyos::ipm::Orthant;
using biyos::ipm::Relaxed;
using biyos::ipm::Selection;
using biyos::test::Bound;
using biyos::test::held;
using biyos::test::Quadratic;
using biyos::test::Row;
using biyos::test::Shaped;

using Reals = std::vector<Real>;

constexpr Real kFloor = 1e-20;

Quadratic mixed()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 1.0},
                                       {.lower = -kInfinity, .upper = kInfinity},
                                       {.lower = -kInfinity, .upper = 2.0}};
    const std::vector<Row> rows{{.function = {.linear = {1.0, 1.0, 0.0}, .quadratic = {}},
                                 .bound = {.lower = 1.0, .upper = kInfinity}},
                                {.function = {.linear = {0.0, 1.0, -1.0}, .quadratic = {}},
                                 .bound = {.lower = 0.0, .upper = 0.0}}};
    return {{.linear = {0.0, 0.0, 0.0}, .quadratic = {}}, variables, rows};
}

Quadratic thin()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 1e-6},
                                       {.lower = 0.0, .upper = 1.0},
                                       {.lower = -kInfinity, .upper = 2.0}};
    const std::vector<Row> rows{{.function = {.linear = {1.0, 1.0, 0.0}, .quadratic = {}},
                                 .bound = {.lower = 1.0, .upper = 1.0 + 1e-6}},
                                {.function = {.linear = {0.0, 1.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = 0.0, .upper = kInfinity}}};
    return {{.linear = {0.0, 0.0, 0.0}, .quadratic = {}}, variables, rows};
}

class OrthantTest : public testing::Test
{
  protected:
    Env env;
    Options options{env};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    Quadratic problem = mixed();
    Form form = Form::build(problem, Lookup(options), timing);
    Orthant orthant{form};
    const Relaxed &relaxed = form.relaxed();
};

}

TEST_F(OrthantTest, Selection)
{
    const Selection &selection = orthant.selection();
    EXPECT_EQ(selection.columns, (std::vector<Index>{0, 0, 2, 3}));
    EXPECT_EQ(selection.signs, (Reals{1.0, -1.0, -1.0, 1.0}));
    EXPECT_EQ(
        selection.offsets,
        (Reals{relaxed.x.lower[0], relaxed.x.upper[0], relaxed.x.upper[2], relaxed.s.lower[0]}));
}

TEST_F(OrthantTest, Absent)
{
    EXPECT_EQ(orthant.size(), 4);
    EXPECT_EQ(orthant.degree(), 4);
    const Reals w{1.0, 2.0, 3.0, 4.0};
    const Duals duals = orthant.duals(w);
    EXPECT_EQ(held(duals.zl), (Reals{1.0}));
    EXPECT_EQ(held(duals.zu), (Reals{2.0, 3.0}));
    EXPECT_EQ(held(duals.vl), (Reals{4.0}));
    EXPECT_TRUE(duals.vu.empty());
}

TEST_F(OrthantTest, Select)
{
    const Reals x{0.5, 7.0, -1.0};
    const Reals s{3.0};
    Reals u(4);
    select(orthant.selection(), x, s, u);
    EXPECT_EQ(u[0], 0.5 - relaxed.x.lower[0]);
    EXPECT_EQ(u[1], -(0.5 - relaxed.x.upper[0]));
    EXPECT_EQ(u[2], -(-1.0 - relaxed.x.upper[2]));
    EXPECT_EQ(u[3], 3.0 - relaxed.s.lower[0]);
}

TEST_F(OrthantTest, Apply)
{
    const Reals dx{0.5, 7.0, -1.0};
    const Reals ds{3.0};
    Reals du(4);
    apply(orthant.selection(), dx, ds, du);
    EXPECT_EQ(du, (Reals{0.5, -0.5, 1.0, 3.0}));
}

TEST_F(OrthantTest, Transposed)
{
    const Reals w{1.0, 2.0, 3.0, 4.0};
    Reals x{10.0, 10.0, 10.0};
    Reals s{10.0};
    subtract_transposed(orthant.selection(), w, x, s);
    EXPECT_EQ(x, (Reals{11.0, 10.0, 13.0}));
    EXPECT_EQ(s, (Reals{6.0}));
}

TEST_F(OrthantTest, Gaps)
{
    const Reals u{0.5, 2.0, 4.0, 1.0};
    const Reals w{2.0, 0.25, 3.0, 0.0};
    Reals out(4);
    orthant.gaps(u, w, 0.5, out);
    EXPECT_EQ(out, (Reals{0.5, 0.0, 11.5, -0.5}));
    EXPECT_EQ(orthant.complementarity(u, w), 13.5);
}

TEST_F(OrthantTest, Noise)
{
    const Reals &offsets = orthant.selection().offsets;
    const Reals u{0.5, 2.0, 4.0, 1.0};
    const Reals w{2.0, 0.25, 3.0, 0.0};
    Reals out(4);
    orthant.rounding(u, w, out);
    for (std::size_t k = 0; k < out.size(); ++k)
    {
        EXPECT_DOUBLE_EQ(out[k], Tolerances::roundoff((std::abs(offsets[k]) + u[k]) * w[k]));
    }
    EXPECT_GT(out[2], 0.0);
}

TEST_F(OrthantTest, Widen)
{
    Reals x{0.5, 7.0, -1.0};
    const Reals before = orthant.selection().offsets;
    EXPECT_EQ(orthant.widen(x, Reals{0.0, kFloor, 0.5 * kFloor, 1.0}, kFloor), 2);
    const Reals &after = orthant.selection().offsets;
    EXPECT_EQ(after[0], before[0] - Tolerances::bound_move(before[0]));
    EXPECT_EQ(after[1], before[1]);
    EXPECT_EQ(after[2], before[2] + Tolerances::bound_move(before[2]));
    EXPECT_EQ(after[3], before[3]);
    EXPECT_EQ(x, (Reals{0.5, 7.0, -1.0}));
}

TEST_F(OrthantTest, Edge)
{
    constexpr Real kHigh = 14.7;
    Shaped shaped;
    shaped.upper = {kHigh};
    shaped.edges = {{.lower = 0.0, .upper = kHigh}};
    const Form held = Form::build(shaped, Lookup(options), timing);
    Orthant edged(held);
    const Reals before = edged.selection().offsets;
    Reals x{0.0};
    EXPECT_EQ(edged.widen(x, Reals{0.0, kHigh, 1.0, 1.0}, kFloor), 0);
    EXPECT_EQ(x[0], kFloor);
    x[0] = kHigh;
    EXPECT_EQ(edged.widen(x, Reals{kHigh, 0.0, 1.0, 1.0}, kFloor), 0);
    EXPECT_EQ(x[0], std::nextafter(kHigh, 0.0));
    EXPECT_EQ(edged.selection().offsets, before);
}

TEST_F(OrthantTest, Once)
{
    Reals x{0.5, 7.0, -1.0};
    const Reals gaps{0.0, 0.0, 0.0, 0.0};
    EXPECT_EQ(orthant.widen(x, gaps, kFloor), 4);
    const Reals moved = orthant.selection().offsets;
    EXPECT_EQ(orthant.widen(x, gaps, kFloor), 0);
    EXPECT_EQ(orthant.selection().offsets, moved);
}

TEST_F(OrthantTest, Loosened)
{
    Reals x{0.5, 0.5, 0.5};
    const Reals gaps{0.0, 0.0, 0.0, 0.0};
    orthant.widen(x, gaps, kFloor);
    const Reals widened = orthant.selection().offsets;
    orthant.loosen(form);
    EXPECT_EQ(orthant.selection().offsets, widened);
    Reals s{1.0};
    ASSERT_TRUE(form.loosen(x, Reals{1.0 - 5e-7, 0.0}, s, Tolerances(Lookup(options))));
    orthant.loosen(form);
    const Reals &offsets = orthant.selection().offsets;
    EXPECT_EQ(Reals(offsets.begin(), offsets.begin() + 3),
              Reals(widened.begin(), widened.begin() + 3));
    EXPECT_EQ(offsets[3], relaxed.s.lower[0]);
    EXPECT_LT(offsets[3], widened[3]);
    EXPECT_EQ(orthant.widen(x, gaps, kFloor), 1);
    EXPECT_LT(offsets[3], relaxed.s.lower[0]);
}

TEST_F(OrthantTest, Tightened)
{
    Reals x{0.5, 0.5, 0.5};
    const Reals gaps{0.0, 0.0, 0.0, 0.0};
    orthant.widen(x, gaps, kFloor);
    const Reals widened = orthant.selection().offsets;
    orthant.tighten(form);
    EXPECT_EQ(orthant.selection().offsets, widened);
    Reals s{1.0};
    const Reals none{0.0, 0.0, 0.0};
    const Reals rows{1e6};
    const Reals lambda{1e6, 0.0};
    ASSERT_TRUE(form.tighten(x, s, {.x = none, .s = rows, .lambda = lambda, .absorbed = 1e-4}));
    orthant.tighten(form);
    const Reals &offsets = orthant.selection().offsets;
    EXPECT_EQ(Reals(offsets.begin(), offsets.begin() + 3),
              Reals(widened.begin(), widened.begin() + 3));
    EXPECT_EQ(offsets[3], relaxed.s.lower[0]);
    EXPECT_GT(offsets[3], widened[3]);
    EXPECT_EQ(orthant.widen(x, gaps, kFloor), 1);
}

TEST_F(OrthantTest, Centrality)
{
    const Reals u{0.5, 2.0, 4.0, 1.0};
    const Reals w{2.0, 0.25, 3.0, 0.5};
    EXPECT_EQ(orthant.centrality(u, w, 2.0), 0.25);
    EXPECT_EQ(orthant.centrality(u, w, 0.5), 1.0);
    EXPECT_EQ(orthant.centrality(Reals{}, Reals{}, 1.0), kInfinity);
    const Reals nan{2.0, std::numeric_limits<Real>::quiet_NaN(), 3.0, 0.5};
    EXPECT_TRUE(std::isnan(orthant.centrality(u, nan, 2.0)));
}

TEST_F(OrthantTest, Scale)
{
    const Reals u{0.5, 2.0, 4.0, 1.0};
    const Reals w{2.0, 0.25, 3.0, 0.0};
    Reals values(4);
    orthant.scale(u, w, values);
    EXPECT_EQ(values, (Reals{4.0, 0.125, 0.75, 0.0}));
    const biyos::linalg::Pattern &pattern = orthant.pattern();
    EXPECT_EQ(pattern.size(), 4);
    EXPECT_EQ(held(pattern.starts()), (std::vector<Offset>{0, 1, 2, 3, 4}));
    EXPECT_EQ(held(pattern.rows()), (std::vector<Index>{0, 1, 2, 3}));
}

TEST_F(OrthantTest, Right)
{
    const Reals u{0.5, 2.0, 4.0, 1.0};
    const Reals w{2.0, 0.25, 3.0, 0.0};
    Reals out(4);
    orthant.right_side(u, w, 0.5, out);
    EXPECT_EQ(out, (Reals{1.0, 0.0, 2.875, -0.5}));
}

TEST_F(OrthantTest, Barrier)
{
    const Reals u{1.0, 2.0, 4.0, 0.5};
    EXPECT_DOUBLE_EQ(orthant.barrier(u), -std::log(4.0));
    EXPECT_DOUBLE_EQ(Blocks(form).barrier(u), -std::log(4.0));
    EXPECT_EQ(orthant.barrier(Reals{}), 0.0);
}

TEST_F(OrthantTest, Magnitude)
{
    const Reals u{1.0, 2.0, 4.0, 0.5};
    const Reals &offsets = orthant.selection().offsets;
    Real expected = std::log(16.0);
    for (std::size_t k = 0; k < u.size(); ++k)
    {
        expected += (std::abs(offsets[k]) + u[k]) / u[k];
    }
    EXPECT_DOUBLE_EQ(orthant.magnitude(u), expected);
    EXPECT_DOUBLE_EQ(Blocks(form).magnitude(u), expected);
    EXPECT_EQ(orthant.magnitude(Reals{}), 0.0);
}

TEST_F(OrthantTest, Rounding)
{
    const std::vector<Bound> variables{{.lower = 4.5, .upper = kInfinity},
                                       {.lower = -kInfinity, .upper = -300.0}};
    Quadratic model{{.linear = {0.0, 0.0}, .quadratic = {}}, variables, std::vector<Row>{}};
    const Form near = Form::build(model, Lookup(options), timing);
    const Orthant sides{near};
    const Reals x{near.relaxed().x.lower[0] + 1e-11, near.relaxed().x.upper[1] - 1e-9};
    const Reals rounded{std::nextafter(x[0], 0.0), std::nextafter(x[1], 0.0)};
    Reals u(2);
    Reals moved(2);
    select(sides.selection(), x, Reals{}, u);
    select(sides.selection(), rounded, Reals{}, moved);
    const Real change = sides.barrier(moved) - sides.barrier(u);
    EXPECT_GT(change, 1e3 * kEpsilon * std::abs(sides.barrier(u)));
    EXPECT_LE(change, kEpsilon * sides.magnitude(u));
}

TEST_F(OrthantTest, Slope)
{
    const Reals u{1.0, 2.0, 4.0, 0.5};
    const Reals du{1.0, -2.0, 2.0, 0.25};
    EXPECT_EQ(orthant.slope(u, du), -1.0);
    EXPECT_EQ(Blocks(form).slope(u, du), -1.0);
    constexpr Real kStep = 1e-6;
    Reals ahead(u.size());
    Reals behind(u.size());
    for (std::size_t k = 0; k < u.size(); ++k)
    {
        ahead[k] = u[k] + kStep * du[k];
        behind[k] = u[k] - kStep * du[k];
    }
    const Real difference = (orthant.barrier(ahead) - orthant.barrier(behind)) / (2.0 * kStep);
    EXPECT_NEAR(difference, orthant.slope(u, du), 1e-8);
}

TEST_F(OrthantTest, Recover)
{
    const Reals sigma{4.0, 0.125, 0.75, 0.0};
    const Reals right{1.0, 0.0, 2.875, -0.5};
    const Reals du{1.0, 2.0, -1.0, 0.5};
    Reals dw(4);
    orthant.recover(sigma, right, du, dw);
    EXPECT_EQ(dw, (Reals{-5.0, -0.25, -2.125, 0.5}));
}

TEST_F(OrthantTest, Step)
{
    const Reals u{1.0, 2.0, 0.75, 3.0};
    const Reals du{-0.5, 1.0, -0.25, 0.0};
    const Real alpha = orthant.step(u, du, 1.0);
    EXPECT_EQ(alpha, 2.0);
    EXPECT_EQ(u[0] + alpha * du[0], 0.0);
    EXPECT_GT(u[2] + alpha * du[2], 0.0);
    EXPECT_EQ(orthant.dual_step(u, du, 1.0), 2.0);
    const Reals up{1.0, 0.0, 2.0, 0.5};
    EXPECT_EQ(orthant.step(u, up, 1.0), kInfinity);
    EXPECT_EQ(orthant.dual_step(u, up, 1.0), kInfinity);
}

TEST_F(OrthantTest, Fraction)
{
    const Reals u{1.0, 2.0, 0.75, 3.0};
    const Reals du{-0.5, 1.0, -0.5, 0.0};
    EXPECT_EQ(orthant.step(u, du, 0.75), 1.125);
    EXPECT_EQ(orthant.dual_step(u, du, 0.75), 1.125);
    EXPECT_EQ(orthant.dual_step(u, du, 0.5), 0.75);
}

TEST_F(OrthantTest, Nan)
{
    const Real nan = std::numeric_limits<Real>::quiet_NaN();
    const Reals u{1.0, 2.0, 0.75, 3.0};
    EXPECT_TRUE(std::isnan(orthant.step(u, Reals{nan, -1.0, 0.0, 1.0}, 1.0)));
    EXPECT_TRUE(std::isnan(orthant.dual_step(u, Reals{-1.0, 0.0, 1.0, nan}, 1.0)));
}

TEST_F(OrthantTest, Interior)
{
    EXPECT_TRUE(orthant.interior(Reals{1.0, 2.0, 1e-300, 3.0}));
    EXPECT_FALSE(orthant.interior(Reals{1.0, 0.0, 1.0, 3.0}));
    EXPECT_FALSE(orthant.interior(Reals{1.0, 2.0, -1.0, 3.0}));
    EXPECT_TRUE(orthant.dual_interior(Reals{1.0, 2.0, 1e-300, 3.0}));
    EXPECT_FALSE(orthant.dual_interior(Reals{1.0, 2.0, 1.0, 0.0}));
}

TEST_F(OrthantTest, Reset)
{
    const Reals u{1.0, 2.0, 4.0, 0.5};
    Reals w{1e6, 0.25, 1e-9, 2.0};
    const Real mu = 0.5;
    const Real deviation = 10.0;
    orthant.reset(u, mu, deviation, w);
    EXPECT_EQ(w, (Reals{5.0, 0.25, 0.0125, 2.0}));
    for (std::size_t k = 0; k < w.size(); ++k)
    {
        EXPECT_LE(w[k], deviation * mu / u[k]);
        EXPECT_GE(w[k], mu / (deviation * u[k]));
    }
}

TEST_F(OrthantTest, Least)
{
    Quadratic model = thin();
    const Form narrow = Form::build(model, Lookup(options), timing);
    const Real mu = 0.1;
    const Real column = mu / (narrow.relaxed().x.upper[0] - narrow.relaxed().x.lower[0]);
    const Real row = mu / (narrow.relaxed().s.upper[0] - narrow.relaxed().s.lower[0]);
    const Real wide = mu / (narrow.relaxed().x.upper[1] - narrow.relaxed().x.lower[1]);
    EXPECT_EQ(Blocks(narrow).least(narrow, mu),
              (Reals{column, wide, column, wide, 0.0, row, 0.0, row}));
}

TEST_F(OrthantTest, Set)
{
    const Blocks blocks(form);
    EXPECT_EQ(blocks.count(), 1);
    EXPECT_EQ(blocks.size(), 4);
    const Reals w{1.0, 2.0, 3.0, 4.0};
    EXPECT_EQ(held(blocks.duals(w).zu), (Reals{2.0, 3.0}));
    EXPECT_EQ(held(blocks.slice(std::span<const Real>(w), 0)), w);
}
