#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "expr/forms/terms.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/identity.hpp"
#include "expr/graph/node.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "random.hpp"
#include "units.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <span>
#include <vector>

using biyos::Env;
using biyos::Evaluation;
using biyos::Graph;
using biyos::identical;
using biyos::Index;
using biyos::is_identity;
using biyos::kInfinity;
using biyos::kNoRoot;
using biyos::LinearTerm;
using biyos::Lookup;
using biyos::Model;
using biyos::Offset;
using biyos::Operator;
using biyos::QuadraticTerm;
using biyos::Real;
using biyos::to_size;
using biyos::unwrapped;
using biyos::Variable;
using biyos::VariableKind;
using biyos::test::Engine;
using biyos::test::kUnitPowers;
using biyos::test::pick;
using biyos::test::unit_powers;

namespace
{

constexpr std::uint64_t kModels = 300;
constexpr Index kVariables = 4;
constexpr Index kFunctions = 3;
constexpr int kDraws = 5;
constexpr int kCompared = 100;
constexpr std::array kValues{2.0, -1.0, 0.5, 3.0};
constexpr std::array kPoints{
    0.7,
    -1.3,
    2.1,
    1e-3,
    1.0,
    0.0,
    -0.0,
    kInfinity,
    std::numeric_limits<Real>::quiet_NaN(),
};

struct Shape
{
    int code;
    std::size_t children;
    std::size_t values;
};

struct Mix
{
    std::span<const Shape> shapes;
    int rounds;
    int nodes;
};

constexpr std::array kGeneralShapes{
    Shape{.code = BIYOS_OP_SUM, .children = 3, .values = 4},
    Shape{.code = BIYOS_OP_SUM, .children = 1, .values = 2},
    Shape{.code = BIYOS_OP_PROD, .children = 1, .values = 1},
    Shape{.code = BIYOS_OP_PROD, .children = 2, .values = 1},
    Shape{.code = BIYOS_OP_NEG, .children = 1, .values = 0},
    Shape{.code = BIYOS_OP_CPOW, .children = 1, .values = 1},
    Shape{.code = BIYOS_OP_DIV, .children = 2, .values = 0},
    Shape{.code = BIYOS_OP_EXP, .children = 1, .values = 0},
    Shape{.code = BIYOS_OP_LOG, .children = 1, .values = 0},
    Shape{.code = BIYOS_OP_SIN, .children = 1, .values = 0},
    Shape{.code = BIYOS_OP_CONST, .children = 0, .values = 1},
};

constexpr std::array kQuadraticShapes{
    Shape{.code = BIYOS_OP_SUM, .children = 3, .values = 4},
    Shape{.code = BIYOS_OP_SUM, .children = 1, .values = 2},
    Shape{.code = BIYOS_OP_PROD, .children = 1, .values = 1},
    Shape{.code = BIYOS_OP_PROD, .children = 2, .values = 1},
    Shape{.code = BIYOS_OP_NEG, .children = 1, .values = 0},
    Shape{.code = BIYOS_OP_EXP, .children = 1, .values = 0},
};

constexpr Mix kGeneral{.shapes = kGeneralShapes, .rounds = 3, .nodes = 10};
constexpr Mix kQuadratic{.shapes = kQuadraticShapes, .rounds = 2, .nodes = 4};

Model free_model()
{
    Model model;
    const Variable free{
        .kind = VariableKind::Continuous,
        .lower = -kInfinity,
        .upper = kInfinity,
    };
    model.add_variables(std::vector<Variable>(to_size(kVariables), free));
    const std::size_t n = to_size(kFunctions);
    model.add_functions(std::vector<Real>(n, 0.0), std::vector<Offset>(n + 1, 0), {});
    return model;
}

class Twins
{
  public:
    Twins(std::uint64_t seed, std::span<const Shape> shapes);

    void grow();
    void attach();

    Model plain = free_model();
    Model wrapped = free_model();

  private:
    struct Node
    {
        Offset plain;
        Offset wrapped;
    };

    Offset wrap(Offset node);

    Engine engine_;
    std::span<const Shape> shapes_;
    std::vector<Node> nodes_;
};

Twins::Twins(std::uint64_t seed, std::span<const Shape> shapes) : engine_(seed), shapes_(shapes)
{
    for (Index variable = 0; variable < kVariables; ++variable)
    {
        const Offset node = plain.add_variable_node(variable);
        nodes_.push_back({.plain = node, .wrapped = wrap(wrapped.add_variable_node(variable))});
    }
}

Offset Twins::wrap(Offset node)
{
    while (pick(engine_, 2) == 0)
    {
        node = unit_powers(wrapped, node)[pick(engine_, kUnitPowers)];
    }
    return node;
}

void Twins::grow()
{
    const Shape &shape = shapes_[pick(engine_, shapes_.size())];
    std::vector<Offset> children;
    std::vector<Offset> images;
    for (std::size_t k = 0; k < shape.children; ++k)
    {
        const Node &node = nodes_[pick(engine_, nodes_.size())];
        children.push_back(node.plain);
        images.push_back(wrap(node.wrapped));
    }
    std::vector<Real> values;
    for (std::size_t k = 0; k < shape.values; ++k)
    {
        values.push_back(kValues[pick(engine_, kValues.size())]);
    }
    const Offset node = plain.add_node(shape.code, children, values);
    nodes_.push_back(
        {.plain = node, .wrapped = wrap(wrapped.add_node(shape.code, images, values))});
}

void Twins::attach()
{
    std::vector<Index> functions;
    std::vector<Offset> roots;
    std::vector<Offset> images;
    for (Index function = 0; function < kFunctions; ++function)
    {
        const Node &node = nodes_[pick(engine_, nodes_.size())];
        functions.push_back(function);
        roots.push_back(node.plain);
        images.push_back(node.wrapped);
    }
    plain.attach_expressions(functions, roots);
    wrapped.attach_expressions(functions, images);
}

Twins twins(std::uint64_t seed, const Mix &mix)
{
    Twins pair(seed, mix.shapes);
    for (int round = 0; round < mix.rounds; ++round)
    {
        for (int k = 0; k < mix.nodes; ++k)
        {
            pair.grow();
        }
        pair.attach();
    }
    return pair;
}

using Pairs = std::map<Offset, Offset>;

bool same_payload(const Graph &a, const Graph &b, Offset x, Offset y)
{
    if (a.op(x) != b.op(y))
    {
        return false;
    }
    if (a.op(x) == Operator::Variable)
    {
        return a.variable(x) == b.variable(y);
    }
    return identical(a.constant(x), b.constant(y)) &&
           std::ranges::equal(a.coefficients(x), b.coefficients(y), identical);
}

bool same_nodes(const Graph &a, const Graph &b, Offset x, Offset y, Pairs &pairs)
{
    const Offset base = unwrapped(b, y);
    const auto [pair, added] = pairs.try_emplace(x, base);
    if (!added)
    {
        return pair->second == base;
    }
    const std::span<const Offset> left = a.children(x);
    const std::span<const Offset> right = b.children(base);
    if (!same_payload(a, b, x, base) || left.size() != right.size())
    {
        return false;
    }
    for (std::size_t k = 0; k < left.size(); ++k)
    {
        if (!same_nodes(a, b, left[k], right[k], pairs))
        {
            return false;
        }
    }
    return true;
}

bool same_linear(const LinearTerm &a, const LinearTerm &b)
{
    return a.variable == b.variable && identical(a.coefficient, b.coefficient);
}

bool same_quadratic(const QuadraticTerm &a, const QuadraticTerm &b)
{
    return a.row == b.row && a.column == b.column && identical(a.coefficient, b.coefficient);
}

bool one_to_one(const Pairs &pairs)
{
    std::set<Offset> images;
    for (const auto &[node, image] : pairs)
    {
        images.insert(image);
    }
    return images.size() == pairs.size();
}

void expect_terms(const Model &a, const Model &b)
{
    ASSERT_TRUE(
        std::ranges::equal(a.constants(0, kFunctions), b.constants(0, kFunctions), identical));
    for (Index f = 0; f < kFunctions; ++f)
    {
        ASSERT_TRUE(
            std::ranges::equal(a.linear_terms(f, f + 1), b.linear_terms(f, f + 1), same_linear));
        ASSERT_TRUE(std::ranges::equal(a.quadratic_terms(f, f + 1),
                                       b.quadratic_terms(f, f + 1),
                                       same_quadratic));
    }
}

void expect_roots(const Model &a, const Model &b)
{
    const std::span<const Offset> left = a.roots(0, kFunctions);
    const std::span<const Offset> right = b.roots(0, kFunctions);
    Pairs pairs;
    for (std::size_t k = 0; k < left.size(); ++k)
    {
        ASSERT_EQ(left[k] == kNoRoot, right[k] == kNoRoot);
        if (left[k] != kNoRoot)
        {
            ASSERT_FALSE(is_identity(b.graph(), right[k]));
            ASSERT_TRUE(same_nodes(a.graph(), b.graph(), left[k], right[k], pairs));
        }
    }
    EXPECT_TRUE(one_to_one(pairs));
}

bool holds_unit(const Graph &graph, Offset node)
{
    return is_identity(graph, node) ||
           std::ranges::any_of(graph.children(node),
                               [&](Offset child) { return holds_unit(graph, child); });
}

bool holds_unit(const Model &model)
{
    return std::ranges::any_of(model.roots(0, kFunctions),
                               [&](Offset root)
                               { return root != kNoRoot && holds_unit(model.graph(), root); });
}

struct Derivatives
{
    std::vector<Real> jacobian;
    std::vector<Real> hessian;
    std::vector<Real> product;
};

Derivatives derivatives_at(Evaluation &evaluation,
                           const Lookup &lookup,
                           const Evaluation::Point &point)
{
    Derivatives found{
        .jacobian = std::vector<Real>(evaluation.jacobian_pattern().variables.size()),
        .hessian = std::vector<Real>(evaluation.hessian_pattern().rows.size()),
        .product = std::vector<Real>(point.x.size()),
    };
    evaluation.jacobian(lookup, point.x, found.jacobian);
    evaluation.hessian(lookup, point, found.hessian);
    evaluation.product(lookup, point, found.product);
    return found;
}

std::vector<Real> values_at(Evaluation &evaluation, const Lookup &lookup, std::span<const Real> x)
{
    std::vector<Real> values(to_size(kFunctions));
    evaluation.values(lookup, x, values, Evaluation::Outputs::Unchecked);
    return values;
}

bool same_result(Real a, Real b)
{
    return identical(a, b) || (std::isnan(a) && std::isnan(b));
}

void expect_same(std::span<const Real> a, std::span<const Real> b)
{
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t k = 0; k < a.size(); ++k)
    {
        ASSERT_TRUE(same_result(a[k], b[k]))
            << "entry " << k << ": " << a[k] << " against " << b[k];
    }
}

std::vector<Real> drawn(Engine &engine, Index n)
{
    std::vector<Real> values;
    for (Index k = 0; k < n; ++k)
    {
        values.push_back(kPoints[pick(engine, kPoints.size())]);
    }
    return values;
}

}

TEST(UnitPowerTest, StoredModel)
{
    for (std::uint64_t seed = 0; seed < kModels; ++seed)
    {
        SCOPED_TRACE(seed);
        const Twins pair = twins(seed, kGeneral);
        expect_terms(pair.plain, pair.wrapped);
        expect_roots(pair.plain, pair.wrapped);
    }
}

TEST(UnitPowerTest, Values)
{
    Env env;
    const Lookup lookup(env.options());
    for (std::uint64_t seed = 0; seed < kModels; ++seed)
    {
        SCOPED_TRACE(seed);
        const Twins pair = twins(seed, kGeneral);
        Evaluation plain(pair.plain, env.stream(), env.pool());
        Evaluation wrapped(pair.wrapped, env.stream(), env.pool());
        Engine engine(seed);
        for (int k = 0; k < kDraws; ++k)
        {
            const std::vector<Real> x = drawn(engine, kVariables);
            expect_same(values_at(plain, lookup, x), values_at(wrapped, lookup, x));
        }
    }
}

TEST(UnitPowerTest, Derivatives)
{
    Env env;
    const Lookup lookup(env.options());
    int compared = 0;
    for (std::uint64_t seed = 0; seed < kModels; ++seed)
    {
        SCOPED_TRACE(seed);
        const Twins pair = twins(seed, kQuadratic);
        if (holds_unit(pair.wrapped))
        {
            continue;
        }
        ++compared;
        Evaluation plain(pair.plain, env.stream(), env.pool());
        Evaluation wrapped(pair.wrapped, env.stream(), env.pool());
        ASSERT_EQ(plain.jacobian_pattern().variables, wrapped.jacobian_pattern().variables);
        ASSERT_EQ(plain.jacobian_pattern().starts, wrapped.jacobian_pattern().starts);
        ASSERT_EQ(plain.hessian_pattern().rows, wrapped.hessian_pattern().rows);
        ASSERT_EQ(plain.hessian_pattern().starts, wrapped.hessian_pattern().starts);
        Engine engine(seed);
        for (int k = 0; k < kDraws; ++k)
        {
            const std::vector<Real> x = drawn(engine, kVariables);
            const std::vector<Real> w = drawn(engine, kFunctions);
            const std::vector<Real> v = drawn(engine, kVariables);
            const Evaluation::Point point{.x = x, .w = w, .v = v};
            const Derivatives a = derivatives_at(plain, lookup, point);
            const Derivatives b = derivatives_at(wrapped, lookup, point);
            expect_same(a.jacobian, b.jacobian);
            expect_same(a.hessian, b.hessian);
            expect_same(a.product, b.product);
        }
    }
    EXPECT_GE(compared, kCompared);
}
