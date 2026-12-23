#include "bound.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "expr/forms/terms.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "solver/nlp/bound.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <random>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::identical;
using biyos::Index;
using biyos::kInfinity;
using biyos::LinearTerm;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::QuadraticTerm;
using biyos::Real;
using biyos::Variable;
using biyos::solver::nlp::Bound;
using biyos::solver::nlp::Estimate;
using biyos::solver::nlp::Region;
using biyos::test::chain;
using biyos::test::continuous;
using biyos::test::Harness;
using biyos::test::kLinks;
using biyos::test::kSlip;

constexpr Real kCost = 0.3;
constexpr std::array kPoints{1.25, 1.9};
constexpr Real kLong = 0x1p57;
constexpr Index kTerms = 100000;
constexpr Index kPairs = 1000;
constexpr Real kFaint = -0x1.8p-55;
constexpr Real kPrice = 0x1p20;
constexpr int kCases = 64;
constexpr int kFraction = 53;
constexpr int kDropped = 64 - 52;

struct Sum
{
    Model model;
    std::vector<Real> x;
};

Sum summed(std::span<const Real> costs, std::span<const Variable> variables, std::vector<Real> x)
{
    std::vector<LinearTerm> terms;
    for (std::size_t j = 0; j < costs.size(); ++j)
    {
        terms.push_back({.variable = static_cast<Index>(j), .coefficient = costs[j]});
    }
    Sum sum;
    sum.model.add_variables(variables);
    sum.model.add_functions(std::vector{0.0},
                            std::vector<Offset>{0, static_cast<Offset>(terms.size())},
                            terms);
    sum.x = std::move(x);
    return sum;
}

Sum uniform(Real at)
{
    const auto n = static_cast<std::size_t>(kTerms);
    return summed(std::vector(n, kCost), std::vector(n, continuous(1.0, 2.0)), std::vector(n, at));
}

Sum squared(std::span<const Real> costs)
{
    std::vector<QuadraticTerm> terms;
    for (std::size_t j = 0; j < costs.size(); ++j)
    {
        const auto column = static_cast<Index>(j);
        terms.push_back({.row = column, .column = column, .coefficient = costs[j]});
    }
    const std::vector<Real> x(costs.size(), 1.0);
    Sum sum = summed({}, std::vector(costs.size(), continuous(1.0, 1.0)), x);
    sum.model.add_quadratic_terms(std::vector<Index>{0},
                                  std::vector<Offset>{0, static_cast<Offset>(terms.size())},
                                  terms);
    return sum;
}

Model starred(Index hub)
{
    std::vector<QuadraticTerm> terms;
    for (const Real cost : {kLinks[0], kLinks[1], -(kLinks[0] + kLinks[1])})
    {
        const auto leaf = static_cast<Index>(terms.size()) + (hub == 0 ? 1 : 0);
        terms.push_back(
            {.row = (std::min)(hub, leaf), .column = (std::max)(hub, leaf), .coefficient = cost});
    }
    std::vector variables(terms.size() + 1, continuous(1.0, 1.0));
    variables[biyos::to_size(hub)] = continuous(0.0, kLong);
    Model model;
    model.add_variables(variables);
    model.add_functions(std::array{0.0}, std::array<Offset, 2>{0, 0}, {});
    model.add_quadratic_terms(std::array<Index, 1>{0},
                              std::array<Offset, 2>{0, static_cast<Offset>(terms.size())},
                              terms);
    return model;
}

Model shifted(Real constant, Real cost)
{
    Model model;
    model.add_variables(std::array{continuous(1.0, 1.0)});
    model.add_functions(std::array{constant},
                        std::array<Offset, 2>{0, 1},
                        {{.variable = 0, .coefficient = cost}});
    return model;
}

Model tied(const Variable &variable)
{
    Model model;
    model.add_variables(std::array{variable});
    model.add_functions(std::array{0.0, 0.0, 0.0},
                        std::array<Offset, 4>{0, 1, 2, 3},
                        {{.variable = 0, .coefficient = 1.0},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 0, .coefficient = 1.0}});
    for (const Index function : {0, 1, 2})
    {
        model.add_constraints(
            std::array{biyos::Constraint{.function = function, .lower = 0.0, .upper = 0.0}});
    }
    return model;
}

Real drawn(std::mt19937_64 &engine)
{
    return 0.5 + std::ldexp(static_cast<Real>(engine() >> kDropped), -kFraction);
}

std::vector<Real> opposed(std::mt19937_64 &engine)
{
    const auto n = static_cast<std::size_t>(kPairs);
    std::vector<Real> costs(2 * n);
    for (std::size_t j = 0; j < n; ++j)
    {
        costs[j] = drawn(engine);
        costs[n + j] = -costs[j];
    }
    return costs;
}

Sum cancelling(std::mt19937_64 &engine)
{
    const auto n = static_cast<std::size_t>(kPairs);
    const std::vector<Real> costs = opposed(engine);
    std::vector variables(n, continuous(2.0, 3.0));
    variables.resize(2 * n, continuous(1.0, 2.0));
    return summed(costs, variables, std::vector(2 * n, 2.0));
}

Real minimised(Model model, std::span<const Real> x)
{
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    Harness harness(std::move(model), Region::Exact);
    const Estimate estimate = harness.estimate(x, {});
    EXPECT_TRUE(estimate.proved);
    EXPECT_TRUE(std::isfinite(estimate.value));
    return estimate.value;
}

Real priced(Model model, std::span<const Real> x)
{
    model.add_constraints(
        std::array{biyos::Constraint{.function = 0, .lower = -kInfinity, .upper = 0.0}});
    Harness harness(std::move(model), Region::Exact);
    const Estimate estimate = harness.estimate(x, std::array{-kPrice});
    EXPECT_TRUE(estimate.proved);
    EXPECT_TRUE(std::isfinite(estimate.value));
    return estimate.value / kPrice;
}

void expect_below(const Model &model, std::span<const Real> x, Real limit)
{
    EXPECT_LE(minimised(model, x), limit);
    EXPECT_LE(priced(model, x), limit);
}

TEST(RoundingTest, Sum)
{
    const Real count = static_cast<Real>(kTerms);
    const Real product = count * kCost;
    const Real error = std::fma(count, kCost, -product);
    for (const Real at : kPoints)
    {
        SCOPED_TRACE(at);
        const Sum sum = uniform(at);
        EXPECT_LE(minimised(sum.model, sum.x) - product, error);
        EXPECT_LE(priced(sum.model, sum.x) - product, error);
    }
}

TEST(RoundingTest, Cancelling)
{
    std::mt19937_64 engine(kCases);
    for (int k = 0; k < kCases; ++k)
    {
        SCOPED_TRACE(k);
        const Sum sum = cancelling(engine);
        expect_below(sum.model, sum.x, 0.0);
    }
}

TEST(RoundingTest, Squares)
{
    std::mt19937_64 engine(kCases);
    for (int k = 0; k < kCases; ++k)
    {
        SCOPED_TRACE(k);
        const Sum sum = squared(opposed(engine));
        expect_below(sum.model, sum.x, 0.0);
    }
}

TEST(RoundingTest, Slope)
{
    for (const Index hub : {0, 3})
    {
        SCOPED_TRACE(hub);
        std::array x{1.0, 1.0, 1.0, 1.0};
        x[biyos::to_size(hub)] = 0.0;
        expect_below(starred(hub), x, -kSlip * kLong);
    }
}

TEST(RoundingTest, Constant)
{
    expect_below(shifted(1.0, kFaint), std::array{1.0}, std::nextafter(1.0, 0.0));
}

TEST(RoundingTest, Descent)
{
    const auto n = static_cast<std::size_t>(kTerms);
    const Real count = static_cast<Real>(kTerms);
    const Real product = count * kCost;
    const Real error = std::fma(count, kCost, -product);
    const Sum sum =
        summed(std::vector(n, -kCost), std::vector(n, continuous(0.0, 1.0)), std::vector<Real>(n));
    EXPECT_LE(minimised(sum.model, sum.x) + product, -error);
    EXPECT_LE(priced(sum.model, sum.x) + product, -error);
}

TEST(RoundingTest, Rows)
{
    const std::array rows{kPrice * kLinks[0],
                          kPrice * kLinks[1],
                          -kPrice * (kLinks[0] + kLinks[1])};
    std::vector<Real> values;
    for (const Variable &variable :
         {continuous(-kLong, 0.0), continuous(0.0, kLong), continuous(-kLong, kLong)})
    {
        Harness harness(tied(variable), Region::Exact);
        const Estimate estimate = harness.estimate(std::array{0.0}, rows);
        EXPECT_TRUE(estimate.proved);
        EXPECT_LE(estimate.value, -kPrice * kSlip * kLong);
        values.push_back(estimate.value);
    }
    EXPECT_TRUE(identical(values[0], values[2]));
    EXPECT_TRUE(identical(values[1], values[2]));
}

TEST(RoundingTest, Repeated)
{
    Harness harness(chain(-1.0, continuous(-kLong, 0.0)), Region::Exact);
    Bound bound = harness.bound(harness.proved());
    const std::array x{0.0, 0.0, 0.0};
    const Bound::Node node = harness.node(x, kLinks);
    const Real first = bound.estimate(node, harness.timing).value;
    EXPECT_TRUE(identical(bound.estimate(node, harness.timing).value, first));
}

TEST(RoundingTest, Residual)
{
    Harness harness(chain(-1.0, continuous(-kLong, 0.0)), Region::Exact);
    const std::array x{0.0, 0.0, 0.0};
    const Estimate estimate = harness.estimate(x, std::array{-kLinks[0], -kLinks[1]});
    EXPECT_TRUE(estimate.proved);
    EXPECT_LE(estimate.value, -kSlip * kLong);
    EXPECT_TRUE(std::isfinite(estimate.value));
}

}
