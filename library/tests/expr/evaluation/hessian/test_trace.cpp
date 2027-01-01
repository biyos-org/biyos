#include "core/numbers.hpp"
#include "expr/evaluation/hessian/bends.hpp"
#include "expr/evaluation/hessian/elements.hpp"
#include "expr/evaluation/hessian/pattern.hpp"
#include "expr/evaluation/hessian/trace.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "expr/tape/tape.hpp"
#include "graphs.hpp"
#include "sweep.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace
{

using biyos::Bending;
using biyos::Bends;
using biyos::Edge;
using biyos::edges_of;
using biyos::Graph;
using biyos::Index;
using biyos::longest_of;
using biyos::Move;
using biyos::Offset;
using biyos::Operator;
using biyos::Real;
using biyos::Tape;
using biyos::to_size;
using biyos::Trace;
using biyos::trace_element;
using biyos::Tracer;
using biyos::variables_of;
using biyos::test::binary;
using biyos::test::constant;
using biyos::test::default_tolerances;
using biyos::test::every_operator;
using biyos::test::gradient_of;
using biyos::test::kBudgets;
using biyos::test::kStep;
using biyos::test::kVariables;
using biyos::test::picks;
using biyos::test::power;
using biyos::test::Random;
using biyos::test::random_graph;
using biyos::test::random_point;
using biyos::test::sign_power;
using biyos::test::tolerance;
using biyos::test::unary;
using biyos::test::uniform_values;
using biyos::test::variables;
using biyos::test::waves_of;

using Values = std::vector<Real>;
using Square = std::array<std::array<Real, 2>, 2>;

constexpr Real kRounding = 1e-12;
constexpr Real kNan = (std::numeric_limits<Real>::quiet_NaN)();
constexpr Real kInfinity = (std::numeric_limits<Real>::infinity)();
constexpr std::array kInterior{0.7, 1.9, -1.3, 0.3};
constexpr std::size_t kPicked = 6;
constexpr std::uint64_t kSeeds = 40;
constexpr std::size_t kFactors = 40;
constexpr std::size_t kCycle = 7;
constexpr std::size_t kFixed = 4;
constexpr std::array kBelow{-1.0};

Tracer traced(const Tape &tape, Offset element, std::span<const Real> point)
{
    Tracer tracer(tape, longest_of(tape));
    trace_element(tape, element, point, default_tolerances(), tracer);
    return tracer;
}

Trace trace_at(const Graph &graph, Offset root, std::span<const Real> point)
{
    return traced(Tape(graph, std::span(&root, 1)), 0, point).trace;
}

Values gradient_in(const Tracer &tracer)
{
    const auto end = tracer.adjoints.begin() + static_cast<std::ptrdiff_t>(tracer.trace.variables);
    return {tracer.adjoints.begin(), end};
}

Values slopes_at(const Graph &graph, Offset root, std::span<const Real> point)
{
    const Trace trace = trace_at(graph, root, point);
    Values slopes;
    for (const Edge &edge : edges_of(trace, trace.length - 1))
    {
        slopes.push_back(edge.slope);
    }
    return slopes;
}

Square square_of(const Move &move)
{
    const Bends bends = move.bends;
    switch (move.bending)
    {
    case Bending::None:
        return {};
    case Bending::Full:
        return {{{bends.xx, bends.xy}, {bends.xy, bends.yy}}};
    case Bending::Quotient:
        return {{{0.0, bends.xy}, {bends.xy, bends.yy}}};
    case Bending::Cross:
        return {{{0.0, bends.xy}, {bends.xy, 0.0}}};
    }
    return {};
}

Values moved(std::span<const Real> point, Index variable, Real step)
{
    Values near(point.begin(), point.end());
    near[to_size(variable)] += step;
    return near;
}

void expect_bends(const Graph &graph, Offset root, std::span<const Real> point)
{
    const Tape tape(graph, std::span(&root, 1));
    const Trace trace = traced(tape, 0, point).trace;
    const std::span<const Edge> edges = edges_of(trace, trace.length - 1);
    const Square bends = square_of(trace.moves[trace.length - 1]);
    for (std::size_t j = 0; j < edges.size(); ++j)
    {
        const Index variable = variables_of(tape.pattern(), 0)[edges[j].row];
        const Values ahead = slopes_at(graph, root, moved(point, variable, kStep));
        const Values behind = slopes_at(graph, root, moved(point, variable, -kStep));
        ASSERT_EQ(ahead.size(), edges.size());
        ASSERT_EQ(behind.size(), edges.size());
        for (std::size_t i = 0; i < edges.size(); ++i)
        {
            SCOPED_TRACE(testing::Message() << i << ", " << j);
            const Real wanted = (ahead[i] - behind[i]) / (2.0 * kStep);
            const Real found = edges.size() > 2 ? 0.0 : bends[i][j];
            EXPECT_NEAR(found, wanted, tolerance(wanted));
        }
    }
}

void expect_gradient(const Values &found, const Values &wanted)
{
    for (std::size_t j = 0; j < wanted.size(); ++j)
    {
        SCOPED_TRACE(j);
        EXPECT_EQ(std::isfinite(found[j]), std::isfinite(wanted[j]));
        if (std::isfinite(wanted[j]))
        {
            EXPECT_NEAR(found[j], wanted[j], kRounding * (1.0 + std::fabs(wanted[j])));
        }
    }
}

Values spread(const Tape &tape, Offset element, const Tracer &tracer, std::size_t size)
{
    Values gradient(size, 0.0);
    const std::span<const Index> variables = variables_of(tape.pattern(), element);
    const Values local = gradient_in(tracer);
    for (std::size_t k = 0; k < variables.size(); ++k)
    {
        gradient[to_size(variables[k])] = local[k];
    }
    return gradient;
}

bool connective(Operator op)
{
    return op == Operator::And || op == Operator::Or || op == Operator::Not;
}

Real others(Real scale, std::span<const Real> factors, std::size_t k)
{
    Real product = scale;
    for (std::size_t j = 0; j < factors.size(); ++j)
    {
        product *= j == k ? 1.0 : factors[j];
    }
    return product;
}

void expect_product(std::size_t n, std::size_t zeros)
{
    Graph graph;
    const Offset two = constant(graph, 2.0);
    Values point;
    for (std::size_t j = 0; j < kCycle; ++j)
    {
        point.push_back(j < zeros ? 0.0 : 0.6 + 0.1 * static_cast<Real>(j));
    }
    std::vector<Offset> nodes;
    Values factors;
    for (std::size_t k = 0; k < n; ++k)
    {
        const std::size_t j = k % kCycle;
        nodes.push_back(j == kFixed ? two : graph.add_variable(static_cast<Index>(j)));
        factors.push_back(j == kFixed ? 2.0 : point[j]);
    }
    const Offset root = graph.add(Operator::Product, -1.5, nodes);
    const Tape tape(graph, std::span(&root, 1));
    const Tracer tracer = traced(tape, 0, point);
    EXPECT_EQ(tracer.trace.length, n - 1);
    Values wanted(kCycle, 0.0);
    for (std::size_t k = 0; k < n; ++k)
    {
        wanted[k % kCycle] += k % kCycle == kFixed ? 0.0 : others(-1.5, factors, k);
    }
    expect_gradient(spread(tape, 0, tracer, kCycle), wanted);
}

}

TEST(TraceTest, Operators)
{
    Graph graph;
    for (const Offset root : every_operator(graph))
    {
        SCOPED_TRACE(root);
        if (graph.op(root) == Operator::Constant || graph.op(root) == Operator::Variable)
        {
            EXPECT_EQ(trace_at(graph, root, kInterior).length, 0U);
        }
        else if (graph.op(root) != Operator::Product && !connective(graph.op(root)))
        {
            expect_bends(graph, root, kInterior);
        }
    }
}

TEST(TraceTest, Edges)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    const Offset y = graph.add_variable(1);
    const std::array low{
        unary(graph, Operator::Log, x),
        unary(graph, Operator::Sqrt, x),
        unary(graph, Operator::Entropy, x),
        power(graph, x, 0.5),
        power(graph, x, -1.5),
        binary(graph, Operator::Power, x, y),
        binary(graph, Operator::Division, y, x),
        sign_power(graph, x, 1.5),
        sign_power(graph, x, 2.5),
    };
    const std::array high{
        unary(graph, Operator::Asin, x),
        unary(graph, Operator::Acos, x),
        unary(graph, Operator::Atanh, x),
        unary(graph, Operator::Acosh, y),
    };
    for (const Real near : {0.1, 0.05})
    {
        SCOPED_TRACE(near);
        for (const Offset root : low)
        {
            expect_bends(graph, root, std::array{near, 1.0 + near});
        }
        for (const Offset root : high)
        {
            expect_bends(graph, root, std::array{1.0 - near, 1.0 + near});
        }
    }
    for (const Offset root : std::span(low).last(2))
    {
        expect_bends(graph, root, std::array{-0.3, 1.0});
    }
}

TEST(TraceTest, Zeros)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    const Offset y = graph.add_variable(1);
    const std::vector<Offset> roots{
        unary(graph, Operator::Sqrt, x),
        unary(graph, Operator::Log, x),
        power(graph, x, 0.5),
        power(graph, x, 1.0),
        power(graph, x, 0.0),
        binary(graph, Operator::Power, x, constant(graph, 2.0)),
        binary(graph, Operator::Power, x, y),
        sign_power(graph, x, 1.0),
        sign_power(graph, x, 0.5),
        unary(graph, Operator::Entropy, x),
        power(graph, x, -1.0),
        binary(graph, Operator::Power, x, constant(graph, -1.0)),
    };
    const std::vector<Real> wanted{
        -kInfinity,
        -kInfinity,
        -kInfinity,
        0.0,
        0.0,
        2.0,
        2.0,
        0.0,
        -kInfinity,
        kInfinity,
        kInfinity,
        kInfinity,
    };
    for (const Real zero : {0.0, -0.0})
    {
        for (std::size_t k = 0; k < roots.size(); ++k)
        {
            SCOPED_TRACE(testing::Message() << zero << ", " << k);
            const Trace trace = trace_at(graph, roots[k], std::array{zero, 2.0});
            ASSERT_EQ(trace.length, 1U);
            const Square bends = square_of(trace.moves[0]);
            EXPECT_DOUBLE_EQ(bends[0][0], wanted[k]);
            EXPECT_DOUBLE_EQ(bends[0][1], 0.0);
            EXPECT_DOUBLE_EQ(bends[1][1], 0.0);
        }
    }
}

TEST(TraceTest, Constants)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    const Offset two = constant(graph, 2.0);
    const Offset wave = unary(graph, Operator::Sin, two);
    const std::vector<Offset> straight{
        binary(graph, Operator::Division, x, two),
        graph.add(Operator::Product, 3.0, std::array{wave, x}),
        graph.add(Operator::Product, 3.0, std::array{x}),
    };
    for (const Offset root : straight)
    {
        SCOPED_TRACE(root);
        const Trace trace = trace_at(graph, root, std::array{0.5});
        ASSERT_EQ(trace.length, 1U);
        EXPECT_EQ(edges_of(trace, 0).size(), 1U);
        EXPECT_EQ(trace.moves[0].bending, Bending::None);
    }
    const Trace divided =
        trace_at(graph, binary(graph, Operator::Division, two, x), std::array{0.5});
    ASSERT_EQ(divided.length, 1U);
    EXPECT_EQ(edges_of(divided, 0).size(), 1U);
    EXPECT_DOUBLE_EQ(square_of(divided.moves[0])[0][0], 32.0);
    const Offset top = binary(graph, Operator::Max, unary(graph, Operator::Exp, two), x);
    const Trace still = trace_at(graph, unary(graph, Operator::Log, top), std::array{0.5});
    EXPECT_EQ(still.length, 0U);
}

TEST(TraceTest, Product)
{
    for (std::size_t n = 2; n <= kFactors; ++n)
    {
        for (const std::size_t zeros : {0U, 1U, 2U})
        {
            SCOPED_TRACE(testing::Message() << n << ", " << zeros);
            expect_product(n, zeros);
        }
    }
}

TEST(TraceTest, Gradient)
{
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        SCOPED_TRACE(seed);
        Random random(seed);
        const Graph graph = random_graph(random);
        const std::vector<Offset> roots = picks(random, graph, kPicked);
        const Tape tape(graph, roots, kBudgets[random.below(kBudgets.size())]);
        Tracer tracer(tape, longest_of(tape));
        const Values inside = uniform_values(random, to_size(kVariables), 0.1, 2.0);
        for (const Values &point : {inside, random_point(random)})
        {
            for (std::size_t e = 0; e < roots.size(); ++e)
            {
                SCOPED_TRACE(e);
                Values weights(roots.size(), 0.0);
                weights[e] = 1.0;
                const auto element = static_cast<Offset>(e);
                trace_element(tape, element, point, default_tolerances(), tracer);
                const Values found = spread(tape, element, tracer, point.size());
                expect_gradient(found, gradient_of(tape, point, weights));
            }
        }
    }
}

TEST(TraceTest, Adjoints)
{
    Graph graph;
    const Offset log = unary(graph, Operator::Log, graph.add_variable(0));
    const Offset root = graph.add_sum(0.0, std::array{log}, std::array{3.0});
    const Trace trace = trace_at(graph, root, std::array{0.5});
    ASSERT_EQ(trace.length, 2U);
    EXPECT_DOUBLE_EQ(trace.moves[0].adjoint, 3.0);
    EXPECT_DOUBLE_EQ(trace.moves[0].bends.xx, -4.0);
    EXPECT_DOUBLE_EQ(trace.moves[1].adjoint, 1.0);
}

TEST(TraceTest, Chained)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 3);
    const Offset product = graph.add(Operator::Product, 2.0, x);
    const Offset root = graph.add_sum(0.0, std::array{product}, std::array{3.0});
    const Trace trace = trace_at(graph, root, std::array{5.0, 7.0, 11.0});
    ASSERT_EQ(trace.length, 3U);
    EXPECT_DOUBLE_EQ(trace.moves[0].adjoint, 3.0);
    EXPECT_DOUBLE_EQ(trace.moves[0].bends.xy, 22.0);
    EXPECT_DOUBLE_EQ(trace.moves[1].adjoint, 3.0);
    EXPECT_DOUBLE_EQ(trace.moves[1].bends.xy, 1.0);
}

TEST(TraceTest, Flows)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 3);
    const Trace sum = trace_at(graph, waves_of(graph, x), std::array{0.1, 0.2, 0.3});
    ASSERT_EQ(sum.length, 4U);
    for (std::size_t m = 0; m < sum.length; ++m)
    {
        EXPECT_FALSE(sum.moves[m].flows);
        EXPECT_EQ(sum.moves[m].bending, m < 3 ? Bending::Full : Bending::None);
    }
    const Offset grown = unary(graph, Operator::Exp, waves_of(graph, x));
    const Trace nested = trace_at(graph, grown, std::array{0.1, 0.2, 0.3});
    ASSERT_EQ(nested.length, 5U);
    for (std::size_t m = 0; m < nested.length; ++m)
    {
        EXPECT_EQ(nested.moves[m].flows, m < 4);
    }
}

TEST(TraceTest, Undefined)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    const Offset log = unary(graph, Operator::Log, x);
    const Trace lost =
        trace_at(graph, graph.add_sum(1.0, std::array{log}, std::array{2.0}), kBelow);
    ASSERT_EQ(lost.length, 2U);
    EXPECT_TRUE(lost.moves[0].undefined);
    EXPECT_FALSE(lost.moves[1].undefined);
    EXPECT_FALSE(lost.finite);
    const Trace hidden = trace_at(graph, power(graph, log, 0.0), kBelow);
    ASSERT_EQ(hidden.length, 2U);
    EXPECT_FALSE(hidden.moves[0].undefined);
    const Offset both = graph.add(Operator::Product, 1.0, std::array{x, graph.add_variable(1)});
    const Tape tape(graph, std::span(&both, 1));
    for (const Real slope : gradient_in(traced(tape, 0, std::array{0.0, kInfinity})))
    {
        EXPECT_TRUE(std::isnan(slope));
    }
    const Offset one = constant(graph, 1.0);
    const std::array roots{
        unary(graph, Operator::Abs, x),
        unary(graph, Operator::Negation, x),
        graph.add(Operator::Product, 1.0, std::array{x, one}),
        binary(graph, Operator::Division, one, x),
        unary(graph, Operator::Exp, x),
        log,
    };
    for (const Offset root : roots)
    {
        SCOPED_TRACE(root);
        const Trace missing = trace_at(graph, root, std::array{kNan});
        ASSERT_EQ(missing.length, 1U);
        EXPECT_TRUE(missing.moves[0].undefined);
        EXPECT_FALSE(missing.finite);
    }
    const Offset root = unary(graph, Operator::Sqrt, x);
    const Trace edge = trace_at(graph, unary(graph, Operator::Exp, root), std::array{0.0});
    ASSERT_EQ(edge.length, 2U);
    EXPECT_FALSE(edge.finite);
}
