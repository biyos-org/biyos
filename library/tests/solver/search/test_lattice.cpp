#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/exact.hpp"
#include "core/numeric/limits.hpp"
#include "core/timing/timer.hpp"
#include "mixed.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "rig.hpp"
#include "solver/search/lattice.hpp"
#include "solver/search/node.hpp"
#include "tree/domain.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

using biyos::Complement;
using biyos::ExactSum;
using biyos::Index;
using biyos::kInfinity;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Real;
using biyos::Variable;
using biyos::VariableKind;
using biyos::solver::search::Lattice;
using biyos::solver::search::NodeResult;
using biyos::test::binary;
using biyos::test::built;
using biyos::test::continuous;
using biyos::test::integer;
using biyos::test::Mixed;
using biyos::test::Rig;

constexpr Real kLargest = (std::numeric_limits<Real>::max)();
constexpr Real kAbsent = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kFar = 0x1p50;
constexpr std::array kPresolve{true, false};
constexpr std::array kLower{0.0, 0.0};
constexpr std::array kUpper{4.0, 4.0};

struct Raise
{
    Lattice lattice;
    Real bound;
    Real expected;
};

constexpr std::array kRaises{
    Raise{.lattice = {.constant = 0.0, .step = 1.0}, .bound = 0.3, .expected = 1.0},
    Raise{.lattice = {.constant = 0.0, .step = 1.0}, .bound = 1.0, .expected = 1.0},
    Raise{.lattice = {.constant = 0.0, .step = 1.0},
          .bound = 0x1.0000000000001p+0,
          .expected = 2.0},
    Raise{.lattice = {.constant = 0.0, .step = 1.0},
          .bound = 0x1.fffffffffffffp-1,
          .expected = 1.0},
    Raise{.lattice = {.constant = 0.0, .step = 1.0}, .bound = -1.5, .expected = -1.0},
    Raise{.lattice = {.constant = 0.0, .step = 1.0}, .bound = -0x1p-1074, .expected = 0.0},
    Raise{.lattice = {.constant = 0.0, .step = 3.0}, .bound = 6.0, .expected = 6.0},
    Raise{.lattice = {.constant = 0.0, .step = 3.0}, .bound = 6.5, .expected = 9.0},
    Raise{.lattice = {.constant = 0.5, .step = 2.0}, .bound = 0.6, .expected = 2.5},
    Raise{.lattice = {.constant = 0.5, .step = 2.0}, .bound = -1.6, .expected = -1.5},
    Raise{.lattice = {.constant = 0.0, .step = 0x1p60}, .bound = 1.0, .expected = 0x1p60},
    Raise{.lattice = {.constant = 0.0, .step = kLargest}, .bound = 1.0, .expected = kLargest},
    Raise{.lattice = {.constant = 0.0, .step = 1.0}, .bound = kFar - 0.5, .expected = kFar},
    Raise{.lattice = {.constant = 0.0, .step = 0.0}, .bound = -2.0, .expected = 0.0},
    Raise{.lattice = {.constant = 2.5, .step = 0.0}, .bound = -kInfinity, .expected = 2.5},
    Raise{.lattice = {.constant = 2.5, .step = 0.0}, .bound = 2.5, .expected = 2.5}};

constexpr std::array kKept{
    Raise{.lattice = {.constant = 0.0, .step = 1.0}, .bound = kInfinity, .expected = kInfinity},
    Raise{.lattice = {.constant = 0.0, .step = 1.0}, .bound = -kInfinity, .expected = -kInfinity},
    Raise{.lattice = {.constant = 2.5, .step = 0.0}, .bound = 3.0, .expected = 3.0},
    Raise{.lattice = {.constant = 2.5, .step = 0.0}, .bound = kInfinity, .expected = kInfinity},
    Raise{.lattice = {.constant = 0.0, .step = 1.0}, .bound = kFar + 0.25, .expected = kFar + 0.25},
    Raise{.lattice = {.constant = 0.5, .step = 1.0}, .bound = 0x1p54, .expected = 0x1p54},
    Raise{.lattice = {.constant = 0.5, .step = 1.0}, .bound = -kLargest, .expected = -kLargest},
    Raise{.lattice = {.constant = -kLargest, .step = 1.0}, .bound = kLargest, .expected = kLargest},
    Raise{.lattice = {.constant = 0.0, .step = 1e308}, .bound = 1.2e308, .expected = 1.2e308},
    Raise{.lattice = {.constant = -1.7e308, .step = 1e308}, .bound = 2e307, .expected = 2e307}};

constexpr std::array kConstants{0.1, -0.1, 1.0 / 3.0, 1e15 + 0.125, -7.3, 1e-300};
constexpr std::array kSteps{1.0, 3.0, 7.0, 1e6, 0x1p60};
constexpr std::array kShares{-3.7, -1.0, -0.4, 0.0, 0.2, 1.0, 2.6, 12345.6};

Mixed costed(std::vector<Real> linear, std::vector<Variable> columns)
{
    return {.columns = std::move(columns),
            .linear = std::move(linear),
            .squares = {},
            .rows = {},
            .sense = ObjectiveSense::Minimize};
}

Mixed whole(std::vector<Real> linear)
{
    std::vector<Variable> columns(linear.size(), integer(0.0, 4.0));
    return costed(std::move(linear), std::move(columns));
}

Mixed covering()
{
    Mixed mixed = whole({6.0, 10.0});
    mixed.rows = {{.linear = {2.0, 2.0}, .squares = {}, .lower = 3.0, .upper = kInfinity}};
    return mixed;
}

Mixed packing()
{
    Mixed mixed = covering();
    mixed.rows = {{.linear = {2.0, 2.0}, .squares = {}, .lower = -kInfinity, .upper = 3.0}};
    mixed.sense = ObjectiveSense::Maximize;
    return mixed;
}

Model shifted(const Mixed &mixed, Real constant)
{
    Model model = built(mixed);
    model.set_constants(std::array{Index{0}}, std::array{constant});
    return model;
}

std::optional<Lattice> found(const Model &model,
                             Real sense = 1.0,
                             std::optional<Index> objective = 0)
{
    biyos::Env env;
    biyos::TimingTree tree;
    return biyos::solver::search::lattice_of(model, objective, sense, {env.stream(), tree});
}

void expect_lattice(const std::optional<Lattice> &lattice, Real constant, Real step)
{
    ASSERT_TRUE(lattice);
    EXPECT_EQ(lattice->constant, constant);
    EXPECT_EQ(lattice->step, step);
}

Variable column(VariableKind kind, Real lower, Real upper)
{
    return {.kind = kind, .lower = lower, .upper = upper};
}

int side(const Lattice &lattice, Real steps, Real value)
{
    ExactSum sum;
    sum.add(-value);
    sum.add(lattice.constant);
    sum.add_product(lattice.step, steps);
    return sum.sign();
}

void expect_next(const Lattice &lattice, Real bound)
{
    const Real raised = lattice.raised(bound);
    Real steps = std::floor((bound - lattice.constant) / lattice.step) - 2.0;
    while (side(lattice, steps, bound) < 0)
    {
        steps += 1.0;
    }
    EXPECT_GE(raised, bound);
    EXPECT_GE(side(lattice, steps, raised), 0);
    EXPECT_LT(side(lattice, steps, std::nextafter(raised, kInfinity)), 0);
    EXPECT_EQ(lattice.raised(raised), raised);
}

}

TEST(LatticeTest, Raised)
{
    for (const Raise &raise : kRaises)
    {
        SCOPED_TRACE(raise.bound);
        EXPECT_EQ(raise.lattice.raised(raise.bound), raise.expected);
    }
}

TEST(LatticeTest, Kept)
{
    for (const Raise &raise : kKept)
    {
        SCOPED_TRACE(raise.bound);
        EXPECT_EQ(raise.lattice.raised(raise.bound), raise.expected);
    }
    for (const Real step : {0.0, 1.0})
    {
        EXPECT_TRUE(std::isnan(Lattice{.constant = 0.5, .step = step}.raised(kAbsent)));
    }
}

TEST(LatticeTest, Next)
{
    for (const Real constant : kConstants)
    {
        for (const Real step : kSteps)
        {
            const Lattice lattice{.constant = constant, .step = step};
            for (const Real share : kShares)
            {
                const Real bound = std::fma(share, step, constant);
                SCOPED_TRACE(testing::Message() << constant << ' ' << step << ' ' << share);
                expect_next(lattice, bound);
                expect_next(lattice, std::nextafter(bound, kInfinity));
                expect_next(lattice, std::nextafter(bound, -kInfinity));
            }
        }
    }
}

TEST(LatticeTest, Coefficients)
{
    expect_lattice(found(built(whole({6.0, 10.0, 15.0}))), 0.0, 1.0);
    expect_lattice(found(built(whole({6.0, -10.0}))), 0.0, 2.0);
    expect_lattice(found(built(whole({-1.0}))), 0.0, 1.0);
    expect_lattice(found(built(whole({7.0}))), 0.0, 7.0);
    expect_lattice(found(built(whole({0x1p60, 0x1.8p56}))), 0.0, 0x1p55);
    expect_lattice(found(built(whole({kLargest}))), 0.0, kLargest);
    expect_lattice(found(built(costed({3.0}, {binary()}))), 0.0, 3.0);
    EXPECT_FALSE(found(built(whole({1.0, 0.5}))));
    EXPECT_FALSE(found(built(whole({2.0, 1.0000001}))));
}

TEST(LatticeTest, Constant)
{
    expect_lattice(found(shifted(whole({2.0}), 0.1)), 0.1, 2.0);
    expect_lattice(found(shifted(whole({2.0}), 0.1), -1.0), -0.1, 2.0);
}

TEST(LatticeTest, Flat)
{
    expect_lattice(found(shifted(whole({0.0, 0.0}), 2.5)), 2.5, 0.0);
    expect_lattice(found(built(whole({1.0})), 1.0, std::nullopt), 0.0, 0.0);
}

TEST(LatticeTest, Fixed)
{
    const Variable unit = integer(0.0, 4.0);
    expect_lattice(found(shifted(costed({2.0, 0.5}, {unit, continuous(1.5, 1.5)}), 1.0)),
                   1.75,
                   2.0);
    expect_lattice(found(built(costed({2.0, 0.5}, {unit, continuous(1.5, 1.5)})), -1.0),
                   -0.75,
                   2.0);
    EXPECT_FALSE(found(built(costed({2.0, 0.1}, {unit, continuous(0.1, 0.1)}))));
    EXPECT_FALSE(found(shifted(costed({2.0, 1.0}, {unit, continuous(0.1, 0.1)}), 0.2)));
    EXPECT_FALSE(found(built(costed({2.0, 1.0}, {unit, continuous(-0.0, 0.0)}))));
    EXPECT_FALSE(found(built(costed({2.0, 1.0}, {unit, continuous(1.0, 0x1.0000000000001p+0)}))));
}

TEST(LatticeTest, Kinds)
{
    const Variable unit = integer(0.0, 4.0);
    EXPECT_FALSE(found(built(costed({2.0, 2.0}, {unit, continuous(0.0, 4.0)}))));
    const Variable semi = column(VariableKind::SemiContinuous, 1.0, 4.0);
    EXPECT_FALSE(found(built(costed({2.0, 2.0}, {unit, semi}))));
    const Variable single = column(VariableKind::SemiContinuous, 2.0, 2.0);
    EXPECT_FALSE(found(built(costed({2.0, 2.0}, {unit, single}))));
    const Variable stepped = column(VariableKind::SemiInteger, 2.0, 4.0);
    expect_lattice(found(built(costed({6.0, 4.0}, {unit, stepped}))), 0.0, 2.0);
    const Variable drifted = integer(1.0000001, 1.0000001);
    expect_lattice(found(built(costed({6.0, 4.0}, {unit, drifted}))), 0.0, 2.0);
}

TEST(LatticeTest, Uncosted)
{
    Model model = built(costed({2.0, 0.0}, {integer(0.0, 4.0), continuous(0.0, 4.0)}));
    const std::array<Offset, 2> starts{0, 1};
    model.add_linear_terms(std::array{Index{0}}, starts, {{.variable = 1, .coefficient = 0.0}});
    expect_lattice(found(model), 0.0, 2.0);
}

TEST(LatticeTest, Members)
{
    const Variable fixed = continuous(1.5, 1.5);
    const Model base = built(costed({2.0, 4.0, 1.0}, {binary(), binary(), fixed}));
    Model ordered = base;
    const std::array kinds{biyos::SpecialOrderedSetKind::One};
    const std::array members{biyos::Member{.variable = 0, .weight = 1.0},
                             biyos::Member{.variable = 1, .weight = 2.0},
                             biyos::Member{.variable = 2, .weight = 3.0}};
    ordered.add_special_ordered_sets(kinds, std::array<Offset, 2>{0, 3}, members);
    Model conic = base;
    const std::array<Offset, 2> none{0, 0};
    const std::array cone{biyos::ConeKind::Nonnegative};
    conic.add_cones(cone, std::array<Offset, 2>{0, 1}, std::array{Index{0}}, none, {});
    Model paired = base;
    const Complement complement{.function = 0, .lower = 0.0, .upper = kInfinity, .multiplier = 0};
    paired.add_complements(std::array{complement});
    for (const Model &model : {ordered, conic, paired})
    {
        expect_lattice(found(model), 1.5, 2.0);
    }
}

TEST(LatticeTest, Curved)
{
    Mixed square = whole({2.0, 2.0});
    square.squares = {1.0, 0.0};
    EXPECT_FALSE(found(built(square)));
    Model rooted = built(whole({2.0}));
    const std::array node{rooted.add_variable_node(0)};
    const std::array root{rooted.add_node(BIYOS_OP_EXP, node, {})};
    rooted.attach_expressions(std::array{Index{0}}, root);
    EXPECT_FALSE(found(rooted));
    Model covered = built(whole({2.0}));
    covered.add_callback(std::array{Index{0}}, nullptr);
    EXPECT_FALSE(found(covered));
}

TEST(LatticeTest, Bounds)
{
    for (const bool presolve : kPresolve)
    {
        SCOPED_TRACE(presolve);
        Rig least(shifted(covering(), 0.5), {.presolve = presolve});
        const NodeResult covered = least.solve(kLower, kUpper);
        EXPECT_TRUE(covered.evaluation.proved);
        EXPECT_NEAR(covered.objective, 9.5, 1e-4);
        EXPECT_EQ(covered.evaluation.bound, 10.5);
        EXPECT_EQ(least.node.exact(least.timing), 10.5);
        Rig most(shifted(packing(), 0.5), {.presolve = presolve});
        const NodeResult packed = most.solve(kLower, kUpper);
        EXPECT_NEAR(packed.objective, -15.5, 1e-4);
        EXPECT_EQ(packed.evaluation.bound, -14.5);
        EXPECT_EQ(most.node.exact(most.timing), -14.5);
    }
}

TEST(LatticeTest, Unproved)
{
    Mixed mixed = covering();
    mixed.columns[0] = integer(-kInfinity, kInfinity);
    Rig rig(built(mixed));
    const biyos::tree::Box box = rig.node.box().value();
    const NodeResult solved = rig.solve(box.lower(), box.upper());
    EXPECT_FALSE(solved.evaluation.proved);
    EXPECT_EQ(solved.evaluation.bound, solved.objective);
    EXPECT_NEAR(solved.objective, 9.0, 1e-4);
}

TEST(LatticeTest, Timed)
{
    const Rig rig(built(covering()));
    std::size_t opened = 0;
    for (const biyos::TimingTree::Node &timed : rig.tree.nodes())
    {
        opened += timed.name == std::string_view("lattice") ? 1U : 0U;
    }
    EXPECT_EQ(opened, 1U);
}
