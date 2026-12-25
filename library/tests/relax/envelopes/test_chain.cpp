#include "boxes.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "exact.hpp"
#include "expr/analysis/intervals/enclosure.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "margin.hpp"
#include "random.hpp"
#include "relax/envelopes/chain.hpp"
#include "relax/envelopes/product.hpp"
#include "relax/envelopes/row.hpp"
#include "tolerances.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::bounded;
using biyos::Graph;
using biyos::identical;
using biyos::Index;
using biyos::Interval;
using biyos::kEpsilon;
using biyos::Offset;
using biyos::Operator;
using biyos::Real;
using biyos::to_offset;
using biyos::to_size;
using biyos::Tolerances;
using biyos::relax::Chain;
using biyos::relax::chain_of;
using biyos::relax::product_envelope;
using biyos::relax::Row;
using biyos::test::Box;
using biyos::test::default_tolerances;
using biyos::test::draw_box;
using biyos::test::draw_from;
using biyos::test::edge_boxes;
using biyos::test::Engine;
using biyos::test::Exact;
using biyos::test::is_free;
using biyos::test::pick;
using biyos::test::probes_of;

constexpr unsigned kSeed = 751;
constexpr int kProducts = 3000;
constexpr int kDraws = 6;
constexpr std::size_t kVariables = 3;
constexpr Real kSlack = 16 * kEpsilon;
constexpr std::size_t kLongest = 5;
constexpr int kApart = 60;

using Nodes = std::vector<Offset>;
using Pairs = std::vector<std::pair<Offset, Index>>;

struct Leaves
{
    Graph graph;
    Offset x = graph.add_variable(0);
    Offset y = graph.add_variable(1);
    Offset z = graph.add_variable(2);

    Offset constant(Real value) { return graph.add(Operator::Constant, value, {}); }

    Offset power(Offset node, Real exponent)
    {
        return graph.add(Operator::ConstantPower, exponent, std::array{node});
    }

    Offset product(const Nodes &factors, Real scale = 1.0)
    {
        return graph.add(Operator::Product, scale, factors);
    }
};

struct Product
{
    Offset node;
    std::vector<Real> constants;
    Nodes leaves;
};

Pairs factors_of(const Chain &chain)
{
    Pairs factors;
    for (const auto [node, times] : chain.factors)
    {
        factors.emplace_back(node, times);
    }
    return factors;
}

Pairs links_of(const Chain &chain)
{
    Pairs links;
    for (const auto [left, right] : chain.links)
    {
        links.emplace_back(left, right);
    }
    return links;
}

Box boxes_of(const Chain &chain, const Box &nodes)
{
    Box operands(chain.factors.size() + chain.links.size(), Interval::empty());
    enclose(chain, nodes, operands);
    return operands;
}

Exact raised(Real base, Index times)
{
    Exact power(1.0);
    for (Index k = 0; k < times; ++k)
    {
        power = power * Exact(base);
    }
    return power;
}

std::vector<Exact> operands_at(const Chain &chain, std::span<const Real> nodes)
{
    std::vector<Exact> operands;
    for (const auto [node, times] : chain.factors)
    {
        operands.push_back(raised(nodes[to_size(node)], times));
    }
    for (const auto [left, right] : chain.links)
    {
        operands.push_back(operands[to_size(left)] * operands[to_size(right)]);
    }
    return operands;
}

bool clears(Exact rest, Real side, int sense)
{
    if (!bounded(side))
    {
        return true;
    }
    rest += Exact(-side);
    return rest.sign() * sense >= 0;
}

bool holds(const Row<2> &row, const Exact &left, const Exact &right)
{
    Exact rest = left * right;
    rest += Exact(row.coefficients[0]) * left;
    rest += Exact(row.coefficients[1]) * right;
    return clears(rest, row.lower, 1) && clears(rest, row.upper, -1);
}

void expect_holds(const Chain &chain, const Box &nodes, std::span<const Real> at)
{
    const Box boxes = boxes_of(chain, nodes);
    const std::vector<Exact> operands = operands_at(chain, at);
    for (const auto [left, right] : chain.links)
    {
        const auto [below, above] = product_envelope(boxes[to_size(left)], boxes[to_size(right)]);
        for (const Row<2> &row : {below[0], below[1], above[0], above[1]})
        {
            EXPECT_TRUE(holds(row, operands[to_size(left)], operands[to_size(right)]))
                << "link " << left << ", " << right;
        }
    }
}

int sign_past(std::span<const Real> factors, Real end)
{
    Exact rest(1.0);
    int exponent = 0;
    for (const Real factor : factors)
    {
        int own = 0;
        rest = rest * Exact(std::frexp(factor, &own));
        exponent += own;
    }
    int own = 0;
    const Real mantissa = std::frexp(end, &own);
    rest += Exact(-std::ldexp(mantissa, std::clamp(own - exponent, -kApart, kApart)));
    return rest.sign();
}

bool contains(Interval box, std::span<const Real> factors)
{
    return (!bounded(box.lower()) || sign_past(factors, box.lower()) >= 0) &&
           (!bounded(box.upper()) || sign_past(factors, box.upper()) <= 0);
}

void expect_contains(const Box &operands, Real x, Real y)
{
    EXPECT_TRUE(contains(operands[0], std::array{x, x})) << x;
    EXPECT_TRUE(contains(operands[2], std::array{x, x, y})) << x << ", " << y;
}

void expect_edges(const Box &operands, std::span<const Real> xs, std::span<const Real> ys)
{
    for (const Real x : xs)
    {
        for (const Real y : ys)
        {
            expect_contains(operands, x, y);
        }
    }
}

Real floor_of(const Row<2> &row, Real left, Real right)
{
    return row.lower - row.coefficients[0] * left - row.coefficients[1] * right;
}

Real roof_of(const Row<2> &row, Real left, Real right)
{
    return row.upper - row.coefficients[0] * left - row.coefficients[1] * right;
}

Real draw_half(Engine &engine)
{
    return static_cast<Real>(pick(engine, 9)) / 2 - 2;
}

Product draw_product(Leaves &leaves, Engine &engine)
{
    Product drawn{.node = 0, .constants = {draw_half(engine)}, .leaves = {}};
    Nodes factors;
    const std::size_t length = 1 + pick(engine, kLongest);
    while (factors.size() < length)
    {
        const std::size_t kind = pick(engine, 6);
        if (kind == 0)
        {
            drawn.constants.push_back(draw_half(engine));
            factors.push_back(leaves.constant(drawn.constants.back()));
            continue;
        }
        drawn.leaves.push_back(to_offset(pick(engine, kVariables)));
        const Offset leaf = drawn.leaves.back();
        factors.push_back(kind == 1 ? leaves.power(leaf, 1.0) : leaf);
    }
    drawn.node = leaves.product(factors, drawn.constants.front());
    return drawn;
}

Exact product_of(std::span<const Real> constants)
{
    Exact product(1.0);
    for (const Real constant : constants)
    {
        product = product * Exact(constant);
    }
    return product;
}

bool same_value(const Chain &chain, const Product &drawn, std::span<const Real> at)
{
    Exact expected = product_of(drawn.constants);
    for (const Offset leaf : drawn.leaves)
    {
        expected = expected * Exact(at[to_size(leaf)]);
    }
    Exact found = product_of(chain.constants);
    if (!chain.factors.empty())
    {
        found = found * operands_at(chain, at).back();
    }
    expected += Exact(-1.0) * found;
    return expected.sign() == 0;
}

bool same(Interval left, Interval right)
{
    return identical(left.lower(), right.lower()) && identical(left.upper(), right.upper());
}

}

TEST(EnvelopeTest, ChainOrder)
{
    Leaves leaves;
    const Offset two = leaves.constant(2.0);
    const Offset one = leaves.constant(1.0);
    const Nodes factors{leaves.z, two, leaves.x, one, leaves.y};
    const Chain chain = chain_of(leaves.graph, leaves.product(factors, 3.0));
    EXPECT_EQ(chain.constants, (std::vector{3.0, 2.0}));
    EXPECT_EQ(factors_of(chain), (Pairs{{leaves.z, 1}, {leaves.x, 1}, {leaves.y, 1}}));
    EXPECT_EQ(links_of(chain), (Pairs{{0, 1}, {3, 2}}));
}

TEST(EnvelopeTest, ChainPowers)
{
    Leaves leaves;
    const Offset wrapped = leaves.power(leaves.x, 1.0);
    const Offset cube = leaves.power(leaves.x, 3.0);
    const Nodes factors{leaves.x, leaves.y, wrapped, cube};
    const Chain chain = chain_of(leaves.graph, leaves.product(factors));
    EXPECT_TRUE(chain.constants.empty());
    EXPECT_EQ(factors_of(chain), (Pairs{{leaves.x, 2}, {leaves.y, 1}, {cube, 1}}));
    EXPECT_EQ(links_of(chain), (Pairs{{0, 1}, {3, 2}}));
}

TEST(EnvelopeTest, ChainShort)
{
    Leaves leaves;
    const Chain square = chain_of(leaves.graph, leaves.product({leaves.x, leaves.x}));
    EXPECT_EQ(factors_of(square), (Pairs{{leaves.x, 2}}));
    EXPECT_TRUE(square.links.empty());
    const Offset two = leaves.constant(2.0);
    const Chain constant = chain_of(leaves.graph, leaves.product({two, two}, 0.5));
    EXPECT_EQ(constant.constants, (std::vector{0.5, 2.0, 2.0}));
    EXPECT_TRUE(constant.factors.empty());
    EXPECT_TRUE(constant.links.empty());
    EXPECT_TRUE(boxes_of(constant, Box(kVariables, Interval::entire())).empty());
}

TEST(EnvelopeTest, ChainSquare)
{
    Leaves leaves;
    const Offset product = leaves.product({leaves.x, leaves.x, leaves.y});
    const Chain chain = chain_of(leaves.graph, product);
    const Box boxes = boxes_of(chain, {{-1.0, 1.0}, {-1.0, 1.0}, Interval::empty()});
    ASSERT_EQ(boxes.size(), 3);
    EXPECT_TRUE(boxes[0].lower() >= 0.0);
    const auto [below, above] = product_envelope(boxes[0], boxes[1]);
    for (const Real y : {-1.0, 0.25, 1.0})
    {
        const Real floor = (std::max)(floor_of(below[0], 0.0, y), floor_of(below[1], 0.0, y));
        EXPECT_NEAR(floor, 0.0, kSlack);
        const Real roof = (std::min)(roof_of(above[0], 0.0, y), roof_of(above[1], 0.0, y));
        EXPECT_NEAR(roof, 0.0, kSlack);
    }
}

TEST(EnvelopeTest, ChainBoxes)
{
    Leaves leaves;
    const Offset square = leaves.power(leaves.x, 2.0);
    const Offset pair = leaves.product({square, leaves.y});
    const Offset triple = leaves.product({pair, leaves.z});
    const Chain chain =
        chain_of(leaves.graph, leaves.product({leaves.x, leaves.y, leaves.x, leaves.z}));
    const Tolerances tolerances = default_tolerances();
    Engine engine(kSeed);
    for (int k = 0; k < kProducts; ++k)
    {
        const Box box{draw_box(engine), draw_box(engine), draw_box(engine)};
        Box nodes(to_size(leaves.graph.size()), Interval::empty());
        biyos::enclose(leaves.graph, box, tolerances, nodes);
        const Box operands = boxes_of(chain, nodes);
        EXPECT_TRUE(same(operands[0], nodes[to_size(square)])) << k;
        EXPECT_TRUE(same(operands[3], nodes[to_size(pair)])) << k;
        EXPECT_TRUE(same(operands[4], nodes[to_size(triple)])) << k;
    }
}

TEST(EnvelopeTest, ChainCutsNoPoint)
{
    Engine engine(kSeed);
    for (int k = 0; k < kProducts; ++k)
    {
        Leaves leaves;
        const Product drawn = draw_product(leaves, engine);
        const Chain chain = chain_of(leaves.graph, drawn.node);
        const Box box{draw_box(engine), draw_box(engine), draw_box(engine)};
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const std::vector<Real> at = draw_from(box, engine);
            EXPECT_TRUE(same_value(chain, drawn, at)) << k;
            expect_holds(chain, box, at);
        }
    }
}

TEST(EnvelopeTest, ChainCorners)
{
    Leaves leaves;
    const Chain chain = chain_of(leaves.graph, leaves.product({leaves.x, leaves.y, leaves.z}));
    const Box box{{-2.0, -1.0}, {-1.0, 3.0}, {0.0, 2.0}};
    for (const Real x : {-2.0, -1.5, -1.0})
    {
        for (const Real y : {-1.0, 0.0, 0.1, 3.0})
        {
            for (const Real z : {0.0, 1.0 / 3, 2.0})
            {
                expect_holds(chain, box, std::array{x, y, z});
            }
        }
    }
}

TEST(EnvelopeTest, ChainEdges)
{
    Leaves leaves;
    const Chain chain = chain_of(leaves.graph, leaves.product({leaves.x, leaves.y, leaves.x}));
    for (const Real size : {1.0, 1e300, 1e-300})
    {
        for (const Interval x : edge_boxes(size))
        {
            for (const Interval y : edge_boxes(size))
            {
                const Box operands = boxes_of(chain, {x, y, Interval::empty()});
                expect_edges(operands, probes_of(x, size), probes_of(y, size));
            }
        }
    }
}

TEST(EnvelopeTest, ChainEmpty)
{
    Leaves leaves;
    const Chain chain = chain_of(leaves.graph, leaves.product({leaves.x, leaves.y, leaves.z}));
    const Interval nan(std::numeric_limits<Real>::quiet_NaN(), 1.0);
    for (const Interval none : {Interval::empty(), nan})
    {
        const Box operands = boxes_of(chain, {{0.0, 1.0}, none, {-1.0, 1.0}});
        for (const auto [left, right] : chain.links)
        {
            const auto [below, above] =
                product_envelope(operands[to_size(left)], operands[to_size(right)]);
            EXPECT_TRUE(is_free(below[0]) && is_free(below[1])) << left;
            EXPECT_TRUE(is_free(above[0]) && is_free(above[1])) << left;
        }
    }
}
