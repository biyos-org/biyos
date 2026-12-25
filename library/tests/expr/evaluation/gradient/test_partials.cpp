#include "expr/evaluation/gradient/partials.hpp"

#include "bounds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "curves.hpp"
#include "expr/analysis/curvature/domain.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/evaluation/derivatives/derivative.hpp"
#include "expr/evaluation/derivatives/reverse.hpp"
#include "expr/evaluation/derivatives/value.hpp"
#include "expr/evaluation/gradient/gradient.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "expr/tape/tape.hpp"
#include "random.hpp"
#include "sampling.hpp"
#include "tolerances.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Adjoints;
using biyos::defined_nodes;
using biyos::gradient_space;
using biyos::Graph;
using biyos::Interval;
using biyos::is_finite;
using biyos::kInfinity;
using biyos::Offset;
using biyos::Operator;
using biyos::partials_over;
using biyos::Real;
using biyos::Tape;
using biyos::to_size;
using biyos::Tolerances;
using biyos::weighted_gradient;
using biyos::Workspace;
using biyos::test::Box;
using biyos::test::box_of;
using biyos::test::curve_text;
using biyos::test::default_tolerances;
using biyos::test::enclosures;
using biyos::test::Engine;
using biyos::test::exact;
using biyos::test::holds;
using biyos::test::interval_text;
using biyos::test::operator_graph;
using biyos::test::operators;
using biyos::test::Parameters;
using biyos::test::parameters_of;
using biyos::test::Point;
using biyos::test::samples_of;
using biyos::test::text;
using biyos::test::within;

constexpr Interval kUnread{5.0, 6.0};
constexpr Interval kZero{0.0, 0.0};
constexpr Interval kPositive{1.0, 2.0};
constexpr Interval kNonnegative{0.0, 1.0};
constexpr Interval kMixed{-1.0, 1.0};
constexpr std::array kSeveral{Operator::Product,
                              Operator::Division,
                              Operator::Power,
                              Operator::Atan2};
constexpr Real kNoise = 0x1p-40;
constexpr Real kUnknown = (std::numeric_limits<Real>::quiet_NaN)();
constexpr int kBoxes = 40;
constexpr unsigned kSeed = 1913;

std::vector<Interval> partials_at(const Graph &graph, std::span<const Interval> nodes)
{
    const Offset root = graph.size() - 1;
    std::vector<Interval> workspace(gradient_space(graph), Interval::empty());
    const std::span<const Interval> partials = partials_over(graph, root, nodes, workspace);
    return {partials.begin(), partials.end()};
}

std::vector<Interval> partials_of(const Graph &graph, const Box &box)
{
    static const Tolerances tolerances = default_tolerances();
    return partials_at(graph, enclosures(graph, box, tolerances));
}

std::vector<Interval> partials_of(Operator op, const Box &box, Real constant = 1.0)
{
    const Parameters parameters{
        .constant = constant,
        .weights = {2.0, 0.0, -3.0},
        .exponent = constant,
    };
    return partials_of(operator_graph(op, parameters), box);
}

Interval slope(Operator op, Interval x, Real constant = 1.0)
{
    return partials_of(op, {x, kUnread, kUnread}, constant).front();
}

std::vector<Interval> pair(Operator op, Interval left, Interval right)
{
    return partials_of(op, {left, right, kUnread});
}

testing::AssertionResult near(Interval found, Real lower, Real upper)
{
    const testing::AssertionResult held = holds(found, lower, upper);
    return held ? within(found, lower - kNoise, upper + kNoise) : held;
}

}

TEST(EnclosedPartialTest, Children)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    const Offset sine = graph.add(Operator::Sin, std::array{x});
    graph.add(Operator::Product, 1.0, std::array{x, sine, x});
    const std::vector<Interval> nodes = enclosures(graph, std::array{kPositive});
    for (Offset node = 0; node < graph.size(); ++node)
    {
        SCOPED_TRACE(node);
        const std::size_t children = graph.children(node).size();
        std::vector<Interval> workspace(5, kUnread);
        const std::span<const Interval> partials = partials_over(graph, node, nodes, workspace);
        EXPECT_EQ(partials.data(), workspace.data());
        ASSERT_EQ(partials.size(), children);
        for (std::size_t k = children; k < workspace.size(); ++k)
        {
            EXPECT_TRUE(exact(workspace[k], kUnread.lower(), kUnread.upper()));
        }
    }
    EXPECT_TRUE(partials_over(graph, x, nodes, {}).empty());
}

TEST(EnclosedPartialTest, Sum)
{
    const std::vector<Interval> partials = partials_of(Operator::Sum, {kMixed, kMixed, kMixed});
    EXPECT_TRUE(exact(partials[0], 2.0, 2.0));
    EXPECT_TRUE(exact(partials[1], 0.0, 0.0));
    EXPECT_TRUE(exact(partials[2], -3.0, -3.0));
}

TEST(EnclosedPartialTest, Product)
{
    const Interval three = Interval::point(3.0);
    const std::vector<Interval> one =
        partials_of(Operator::Product, {kZero, kPositive, three}, 2.0);
    EXPECT_TRUE(near(one[0], 6.0, 12.0));
    EXPECT_TRUE(exact(one[1], 0.0, 0.0));
    EXPECT_TRUE(exact(one[2], 0.0, 0.0));
    const std::vector<Interval> two = partials_of(Operator::Product, {kZero, kZero, three});
    EXPECT_TRUE(exact(two[0], 0.0, 0.0));
    EXPECT_TRUE(exact(two[1], 0.0, 0.0));
    EXPECT_TRUE(exact(two[2], 0.0, 0.0));
    const std::vector<Interval> held = partials_of(Operator::Product, {kMixed, kPositive, three});
    EXPECT_TRUE(near(held[0], 3.0, 6.0));
    EXPECT_TRUE(near(held[1], -3.0, 3.0));
    EXPECT_TRUE(near(held[2], -2.0, 2.0));
}

TEST(EnclosedPartialTest, Unbounded)
{
    const Box box{kZero, {1.0, kInfinity}, kPositive};
    const std::vector<Interval> partials = partials_of(Operator::Product, box);
    EXPECT_FALSE(is_finite(partials[0]));
    EXPECT_TRUE(exact(partials[1], 0.0, 0.0));
    EXPECT_TRUE(exact(partials[2], 0.0, 0.0));
}

TEST(EnclosedPartialTest, Quotient)
{
    const std::vector<Interval> partials = pair(Operator::Division, {-1.0, 3.0}, {2.0, 4.0});
    EXPECT_TRUE(near(partials[0], 0.25, 0.5));
    EXPECT_TRUE(near(partials[1], -0.75, 0.25));
    const std::vector<Interval> held = pair(Operator::Division, kPositive, kNonnegative);
    EXPECT_FALSE(is_finite(held[0]));
    EXPECT_FALSE(is_finite(held[1]));
}

TEST(EnclosedPartialTest, Absolute)
{
    EXPECT_TRUE(exact(slope(Operator::Abs, kZero), -1.0, 1.0));
    EXPECT_TRUE(exact(slope(Operator::Abs, kMixed), -1.0, 1.0));
    EXPECT_TRUE(exact(slope(Operator::Abs, {0.0, 1.0}), -1.0, 1.0));
    EXPECT_TRUE(exact(slope(Operator::Abs, {-1.0, 0.0}), -1.0, 1.0));
    EXPECT_TRUE(exact(slope(Operator::Abs, {0x1p-1074, 1.0}), 1.0, 1.0));
    EXPECT_TRUE(exact(slope(Operator::Abs, {-1.0, -0x1p-1074}), -1.0, -1.0));
}

TEST(EnclosedPartialTest, Extremes)
{
    for (const Operator op : {Operator::Max, Operator::Min})
    {
        SCOPED_TRACE(curve_text({op, 0.0}));
        const bool largest = op == Operator::Max;
        const Interval best = largest ? Interval(3.0, 4.0) : Interval(-4.0, -3.0);
        const Interval touching = largest ? Interval(0.0, 3.0) : Interval(-3.0, 0.0);
        const std::vector<Interval> won = partials_of(op, {kMixed, best, kPositive});
        EXPECT_TRUE(exact(won[0], 0.0, 0.0));
        EXPECT_TRUE(exact(won[1], 1.0, 1.0));
        EXPECT_TRUE(exact(won[2], 0.0, 0.0));
        const std::vector<Interval> tied = partials_of(op, {touching, best, kPositive});
        EXPECT_TRUE(exact(tied[0], 0.0, 1.0));
        EXPECT_TRUE(exact(tied[1], 0.0, 1.0));
        EXPECT_TRUE(exact(tied[2], 0.0, 0.0));
        const std::vector<Interval> points = partials_of(op, {kZero, kZero, kZero});
        EXPECT_TRUE(exact(points[0], 0.0, 1.0));
        EXPECT_TRUE(exact(points[1], 0.0, 1.0));
        EXPECT_TRUE(exact(points[2], 0.0, 1.0));
    }
}

TEST(EnclosedPartialTest, Piecewise)
{
    const Operator op = Operator::PiecewiseLinear;
    EXPECT_TRUE(near(slope(op, {-1.0, 0.0}), -4.0 / 3, 1.0));
    EXPECT_TRUE(near(slope(op, {-1.0, -0.75}), -4.0 / 3, -4.0 / 3));
    EXPECT_TRUE(near(slope(op, Interval::point(-0.5)), -4.0 / 3, 1.0));
    EXPECT_TRUE(near(slope(op, {-0.5, 0.5}), -4.0 / 3, 1.0));
    EXPECT_TRUE(near(slope(op, {-1.0, -0.5}), -4.0 / 3, 1.0));
    EXPECT_TRUE(near(slope(op, {0.0, 0.5}), 1.0, 1.0));
    EXPECT_TRUE(near(slope(op, Interval::point(1.0)), 0.75, 1.0));
    EXPECT_TRUE(near(slope(op, {-7.0, -2.0}), -4.0 / 3, -4.0 / 3));
    EXPECT_TRUE(near(slope(op, {3.0, kInfinity}), 0.75, 0.75));
    EXPECT_TRUE(near(slope(op, Interval::entire()), -4.0 / 3, 1.0));
}

TEST(EnclosedPartialTest, Even)
{
    const Interval wide(-2.0, 1.0);
    const Real tangent = std::tan(1.0);
    EXPECT_TRUE(near(slope(Operator::Atan, wide), 0.2, 1.0));
    EXPECT_TRUE(near(slope(Operator::Tan, {-1.0, 0.5}), 1.0, 1.0 + tangent * tangent));
    EXPECT_TRUE(within(slope(Operator::Erf, wide), 0.02, 1.1284));
    EXPECT_TRUE(within(slope(Operator::Asin, {-0.5, 0.5}), 0.8, 1.5));
    EXPECT_TRUE(within(slope(Operator::Acos, {-0.5, 0.5}), -1.5, -0.8));
    EXPECT_TRUE(within(slope(Operator::Atanh, {-0.5, 0.5}), 0.6, 2.1));
}

TEST(EnclosedPartialTest, Edges)
{
    EXPECT_FALSE(is_finite(slope(Operator::Sqrt, kNonnegative)));
    EXPECT_FALSE(is_finite(slope(Operator::Sqrt, kZero)));
    EXPECT_FALSE(is_finite(slope(Operator::Entropy, kNonnegative)));
    EXPECT_FALSE(is_finite(slope(Operator::Entropy, kZero)));
    EXPECT_FALSE(is_finite(slope(Operator::ConstantPower, kNonnegative, 0.5)));
    EXPECT_FALSE(is_finite(slope(Operator::ConstantPower, kZero, 0.5)));
    EXPECT_FALSE(is_finite(slope(Operator::SignPower, kMixed, 0.5)));
    EXPECT_FALSE(is_finite(slope(Operator::SignPower, kZero, 0.5)));
    EXPECT_FALSE(is_finite(slope(Operator::Asin, {0.0, 1.0})));
    EXPECT_FALSE(is_finite(slope(Operator::Acos, {-1.0, 0.0})));
    EXPECT_FALSE(is_finite(slope(Operator::Acosh, {1.0, 2.0})));
    EXPECT_FALSE(is_finite(slope(Operator::Atanh, {0.0, 1.0})));
    EXPECT_TRUE(near(slope(Operator::ConstantPower, kNonnegative, 1.5), 0.0, 1.5));
    EXPECT_TRUE(near(slope(Operator::ConstantPower, kMixed, 2.0), -2.0, 2.0));
}

TEST(EnclosedPartialTest, Power)
{
    const std::vector<Interval> inside = pair(Operator::Power, kPositive, kMixed);
    EXPECT_TRUE(holds(inside[0], -1.0, 1.0));
    EXPECT_TRUE(holds(inside[1], 0.0, 2.0 * std::log(2.0)));
    EXPECT_TRUE(is_finite(inside[0]) && is_finite(inside[1]));
    const std::vector<Interval> squared = pair(Operator::Power, kMixed, Interval::point(2.0));
    EXPECT_TRUE(near(squared[0], -2.0, 2.0));
    EXPECT_FALSE(is_finite(squared[1]));
}

TEST(EnclosedPartialTest, PowerZero)
{
    const std::vector<Interval> steep = pair(Operator::Power, kNonnegative, {1.0, 2.0});
    EXPECT_TRUE(holds(steep[0], 0.0, 1.0));
    EXPECT_TRUE(holds(steep[1], -std::exp(-1.0), 0.0));
    EXPECT_TRUE(is_finite(steep[0]) && is_finite(steep[1]));
    EXPECT_FALSE(is_finite(pair(Operator::Power, kZero, {0.5, 1.5})[0]));
    EXPECT_FALSE(is_finite(pair(Operator::Power, kNonnegative, {0.5, 1.5})[0]));
    EXPECT_FALSE(is_finite(pair(Operator::Power, kNonnegative, {0.0, 1.0})[1]));
    EXPECT_FALSE(is_finite(pair(Operator::Power, kNonnegative, kZero)[1]));
    EXPECT_TRUE(near(pair(Operator::Power, kZero, {1.5, 2.0})[1], 0.0, 0.0));
}

TEST(EnclosedPartialTest, Angle)
{
    const std::vector<Interval> right = pair(Operator::Atan2, kMixed, kPositive);
    EXPECT_TRUE(holds(right[0], 0.4, 1.0));
    EXPECT_TRUE(holds(right[1], -0.5, 0.5));
    EXPECT_TRUE(is_finite(right[0]) && is_finite(right[1]));
    EXPECT_TRUE(is_finite(pair(Operator::Atan2, kPositive, kMixed)[0]));
    const Interval left(-2.0, -1.0);
    for (const Interval y : {kZero, kMixed, Interval(0.0, 1.0), Interval(-1.0, 0.0)})
    {
        SCOPED_TRACE(interval_text(y));
        for (const Interval x : {left, kZero, kMixed, kNonnegative})
        {
            const std::vector<Interval> cut = pair(Operator::Atan2, y, x);
            EXPECT_FALSE(is_finite(cut[0])) << interval_text(x);
            EXPECT_FALSE(is_finite(cut[1])) << interval_text(x);
        }
    }
}

TEST(EnclosedPartialTest, Comparisons)
{
    const std::vector<Interval> decided = pair(Operator::LessEqual, kMixed, kUnread);
    EXPECT_TRUE(exact(decided[0], 0.0, 0.0));
    EXPECT_TRUE(exact(decided[1], 0.0, 0.0));
    const std::vector<Interval> open = pair(Operator::LessEqual, kMixed, kNonnegative);
    EXPECT_FALSE(is_finite(open[0]));
    EXPECT_FALSE(is_finite(open[1]));
}

TEST(EnclosedPartialTest, Branches)
{
    const std::vector<Interval> then = partials_of(Operator::If, {kZero, kPositive, kPositive});
    EXPECT_TRUE(exact(then[0], 0.0, 0.0));
    EXPECT_TRUE(exact(then[1], 1.0, 1.0));
    EXPECT_TRUE(exact(then[2], 0.0, 0.0));
    const std::vector<Interval> otherwise = partials_of(Operator::If, {kPositive, kZero, kMixed});
    EXPECT_TRUE(exact(otherwise[0], 0.0, 0.0));
    EXPECT_TRUE(exact(otherwise[1], 0.0, 0.0));
    EXPECT_TRUE(exact(otherwise[2], 1.0, 1.0));
    const std::vector<Interval> open = partials_of(Operator::If, {kMixed, kPositive, kPositive});
    EXPECT_FALSE(is_finite(open[0]));
    EXPECT_FALSE(is_finite(open[1]));
    EXPECT_FALSE(is_finite(open[2]));
}

namespace
{

bool reads_variables(const Graph &graph, Offset node)
{
    const std::span<const Offset> children = graph.children(node);
    const auto varies = [&graph](Offset child) { return graph.op(child) == Operator::Variable; };
    return !children.empty() && std::ranges::all_of(children, varies);
}

struct Sampler
{
    const Tape &tape;
    Workspace workspace;
    Adjoints adjoints;
};

Point gradient_at(Sampler &sampler, const Point &point)
{
    static const Tolerances tolerances = default_tolerances();
    std::array value{0.0};
    Point gradient;
    gradient.fill(kUnknown);
    weighted_gradient(sampler.tape,
                      point,
                      std::array{1.0},
                      tolerances,
                      sampler.workspace,
                      sampler.adjoints,
                      value,
                      gradient);
    return gradient;
}

int expect_held(std::span<const Interval> partials, const Point &gradient, const Point &point)
{
    int compared = 0;
    for (std::size_t k = 0; k < partials.size(); ++k)
    {
        if (std::isfinite(gradient[k]))
        {
            EXPECT_TRUE(holds(partials[k], gradient[k], gradient[k]))
                << "part " << k << " at " << text(point[0]) << " " << text(point[1]) << " "
                << text(point[2]);
            ++compared;
        }
    }
    return compared;
}

int expect_derivatives(const Graph &graph, const Box &box, Engine &engine)
{
    static const Tolerances tolerances = default_tolerances();
    const std::vector<Interval> nodes = enclosures(graph, box, tolerances);
    const Offset root = graph.size() - 1;
    std::vector<bool> defined;
    defined_nodes(graph, nodes, defined);
    if (!reads_variables(graph, root) || !defined.back())
    {
        return 0;
    }
    SCOPED_TRACE(curve_text({graph.op(root), graph.constant(root)}));
    const std::vector<Interval> partials = partials_at(graph, nodes);
    const Tape tape(graph, std::span(&root, 1));
    Sampler sampler{
        .tape = tape,
        .workspace = Workspace(tape),
        .adjoints = Adjoints(tape),
    };
    int compared = 0;
    for (const Point &point : samples_of(box, engine))
    {
        compared += expect_held(partials, gradient_at(sampler, point), point);
    }
    return compared;
}

}

TEST(EnclosedPartialTest, Derivatives)
{
    Engine engine(kSeed);
    std::map<Operator, int> compared;
    for (const Operator op : operators())
    {
        for (int k = 0; k < kBoxes; ++k)
        {
            const Graph graph = operator_graph(op, parameters_of(op, engine));
            compared[op] += expect_derivatives(graph, box_of(engine), engine);
        }
    }
    for (const Operator op : kSeveral)
    {
        EXPECT_GT(compared[op], 0) << curve_text({op, 1.0});
    }
}
