#include "core/numbers.hpp"
#include "expr/evaluation/hessian/elements.hpp"
#include "expr/evaluation/hessian/motion.hpp"
#include "expr/evaluation/hessian/sweep.hpp"
#include "expr/evaluation/hessian/trace.hpp"
#include "expr/evaluation/hessian/work.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "expr/tape/tape.hpp"
#include "graphs.hpp"
#include "sweep.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace
{

using biyos::Bits;
using biyos::Graph;
using biyos::Index;
using biyos::kLanes;
using biyos::longest_of;
using biyos::Motion;
using biyos::move_tangents;
using biyos::Offset;
using biyos::Operator;
using biyos::Pass;
using biyos::Real;
using biyos::seed_tangent;
using biyos::Tape;
using biyos::to_size;
using biyos::trace_element;
using biyos::Tracer;
using biyos::variables_of;
using biyos::test::arrow;
using biyos::test::band;
using biyos::test::default_tolerances;
using biyos::test::kBudgets;
using biyos::test::kVariables;
using biyos::test::kWide;
using biyos::test::picks;
using biyos::test::products;
using biyos::test::Random;
using biyos::test::random_graph;
using biyos::test::random_point;
using biyos::test::unary;
using biyos::test::uniform_values;
using biyos::test::variables;

using Values = std::vector<Real>;
using Rows = std::vector<Values>;

constexpr Real kRounding = 1e-11;
constexpr Bits kUndefined = ~Bits{0};
constexpr std::size_t kPicked = 6;
constexpr std::size_t kPair = 2;
constexpr std::size_t kHalf = 8;
constexpr std::uint64_t kSeeds = 40;
constexpr std::array kCounts{
    std::size_t{1},
    std::size_t{2},
    std::size_t{3},
    std::size_t{5},
    std::size_t{8},
    std::size_t{16},
    std::size_t{40},
};

struct Mover
{
    Mover(const Tape &tape, std::size_t count)
        : tracer(tape, longest_of(tape)), motion(tracer.trace, longest_of(tape), count)
    {
    }

    Tracer tracer;
    Motion motion;
};

Rows rows_of(const Tape &tape, Offset element, std::span<const Real> point, Mover &mover)
{
    Motion &motion = mover.motion;
    trace_element(tape, element, point, default_tolerances(), mover.tracer);
    const std::size_t n = mover.tracer.trace.variables;
    Rows rows(n, Values(n, 0.0));
    for (std::size_t first = 0; first < n; first += motion.lanes)
    {
        const std::size_t end = (std::min)(first + motion.lanes, n);
        for (std::size_t column = first; column < end; ++column)
        {
            seed_tangent(column, column - first, 1.0, motion);
        }
        move_tangents(mover.tracer.trace, 0, motion);
        for (std::size_t row = 0; row < n; ++row)
        {
            for (std::size_t column = first; column < end; ++column)
            {
                rows[row][column] = motion.adjoints[row * motion.stride + column - first];
            }
        }
    }
    return rows;
}

Rows reference(const Tape &tape, Offset element, std::span<const Real> point)
{
    const std::span<const Index> variables = variables_of(tape.pattern(), element);
    Pass pass(tape, 1);
    Rows rows(variables.size(), Values(variables.size(), 0.0));
    for (std::size_t column = 0; column < variables.size(); ++column)
    {
        std::ranges::fill(pass.seeds, 0.0);
        std::ranges::fill(pass.second.gradient, 0.0);
        pass.seeds[to_size(variables[column])] = 1.0;
        sweep(tape, element, point, default_tolerances(), pass);
        for (std::size_t row = 0; row < variables.size(); ++row)
        {
            rows[row][column] = pass.second.gradient[to_size(variables[row])];
        }
    }
    return rows;
}

Real size_of(const Rows &rows)
{
    Real size = 1.0;
    for (const Values &row : rows)
    {
        for (const Real value : row)
        {
            size = std::isfinite(value) ? (std::max)(size, std::fabs(value)) : size;
        }
    }
    return size;
}

void expect_close(const Rows &found, const Rows &wanted)
{
    const Real bound = kRounding * size_of(wanted);
    for (std::size_t i = 0; i < wanted.size(); ++i)
    {
        for (std::size_t j = 0; j < wanted.size(); ++j)
        {
            SCOPED_TRACE(testing::Message() << i << ", " << j);
            EXPECT_EQ(std::isfinite(found[i][j]), std::isfinite(wanted[i][j]))
                << found[i][j] << " against " << wanted[i][j];
            if (std::isfinite(wanted[i][j]))
            {
                EXPECT_NEAR(found[i][j], wanted[i][j], bound);
            }
        }
    }
}

Bits unsigned_bits(Real value)
{
    return std::isnan(value) ? kUndefined : std::bit_cast<Bits>(value + 0.0);
}

void expect_same(const Rows &found, const Rows &wanted)
{
    ASSERT_EQ(found.size(), wanted.size());
    for (std::size_t i = 0; i < wanted.size(); ++i)
    {
        for (std::size_t j = 0; j < wanted.size(); ++j)
        {
            SCOPED_TRACE(testing::Message() << i << ", " << j);
            EXPECT_EQ(unsigned_bits(found[i][j]), unsigned_bits(wanted[i][j]))
                << found[i][j] << " against " << wanted[i][j];
        }
    }
}

struct Case
{
    explicit Case(std::uint64_t seed)
        : random(seed), graph(random_graph(random)), roots(picks(random, graph, kPicked)),
          tape(graph, roots, kBudgets[random.below(kBudgets.size())]),
          points{uniform_values(random, to_size(kVariables), 0.1, 2.0),
                 random_point(random),
                 random_point(random)}
    {
    }

    Random random;
    Graph graph;
    std::vector<Offset> roots;
    Tape tape;
    std::vector<Values> points;
};

}

TEST(MotionTest, Rows)
{
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        const Case drawn(seed);
        Mover mover(drawn.tape, kLanes);
        for (std::size_t p = 0; p < drawn.points.size(); ++p)
        {
            for (Offset e = 0; e < drawn.tape.roots(); ++e)
            {
                SCOPED_TRACE(testing::Message() << seed << ", " << p << ", " << e);
                const Rows wanted = reference(drawn.tape, e, drawn.points[p]);
                expect_close(rows_of(drawn.tape, e, drawn.points[p], mover), wanted);
            }
        }
    }
}

TEST(MotionTest, Lanes)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, kWide);
    Random random(1);
    const std::array roots{arrow(graph, x), band(graph, x), products(graph, x, random)};
    const Tape tape(graph, roots);
    const Values point = uniform_values(random, to_size(kWide), 0.2, 1.2);
    Mover single(tape, 1);
    for (Offset e = 0; e < tape.roots(); ++e)
    {
        const Rows wanted = rows_of(tape, e, point, single);
        expect_close(wanted, reference(tape, e, point));
        for (const std::size_t count : kCounts)
        {
            SCOPED_TRACE(testing::Message() << e << ", " << count);
            Mover mover(tape, count);
            expect_same(rows_of(tape, e, point, mover), wanted);
        }
    }
}

TEST(MotionTest, Triangle)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, kWide);
    Random random(2);
    const Offset root = products(graph, x, random);
    const Tape tape(graph, std::span(&root, 1));
    const Values point(to_size(kWide), 0.7);
    Mover mover(tape, kHalf);
    const Rows wanted = rows_of(tape, 0, point, mover);
    for (std::size_t first = 0; first < wanted.size(); first += kHalf)
    {
        const std::size_t end = (std::min)(first + kHalf, wanted.size());
        for (std::size_t column = first; column < end; ++column)
        {
            seed_tangent(column, column - first, 1.0, mover.motion);
        }
        move_tangents(mover.tracer.trace, first, mover.motion);
        for (std::size_t row = first; row < wanted.size(); ++row)
        {
            for (std::size_t column = first; column < end; ++column)
            {
                const std::size_t place = row * mover.motion.stride + column - first;
                EXPECT_EQ(unsigned_bits(mover.motion.adjoints[place]),
                          unsigned_bits(wanted[row][column]));
            }
        }
    }
}

TEST(MotionTest, Stale)
{
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        const Case drawn(seed);
        Mover used(drawn.tape, kPair);
        for (const Offset a : {0, 1, 2, 3, 4, 5, 4, 3, 2, 1, 0})
        {
            SCOPED_TRACE(testing::Message() << seed << ", " << a);
            Mover fresh(drawn.tape, kPair);
            const Rows wanted = rows_of(drawn.tape, a, drawn.points[0], fresh);
            expect_same(rows_of(drawn.tape, a, drawn.points[0], used), wanted);
        }
    }
}

TEST(MotionTest, Masked)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 3);
    const Offset root = graph.add(Operator::Product,
                                  1.0,
                                  std::array{unary(graph, Operator::Sqrt, x[0]), x[1], x[2]});
    const Tape tape(graph, std::span(&root, 1));
    Mover mover(tape, kLanes);
    const Rows rows = rows_of(tape, 0, std::array{0.0, 2.0, 3.0}, mover);
    EXPECT_FALSE(std::isfinite(rows[0][0]));
    EXPECT_FALSE(std::isfinite(rows[1][0]));
    EXPECT_DOUBLE_EQ(rows[1][1], 0.0);
    EXPECT_DOUBLE_EQ(rows[2][1], 0.0);
    EXPECT_DOUBLE_EQ(rows[2][2], 0.0);
}
