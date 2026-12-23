#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "explorers.hpp"
#include "fixture.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"
#include "tree/store.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <vector>

namespace
{

using biyos::Band;
using biyos::Claim;
using biyos::identical;
using biyos::Index;
using biyos::kInfinity;
using biyos::Real;
using biyos::TerminationStatus;
using biyos::to_size;
using biyos::test::bounded;
using biyos::test::estimated;
using biyos::test::expect;
using biyos::test::Fork;
using biyos::test::infeasible;
using biyos::test::kFound;
using biyos::test::unresolved;
using biyos::tree::Bounds;
using biyos::tree::Box;
using biyos::tree::Branch;
using biyos::tree::Candidate;
using biyos::tree::Evaluation;
using biyos::tree::Node;
using biyos::tree::Result;

constexpr Real kNaN = std::numeric_limits<Real>::quiet_NaN();
constexpr Index kLevels = 5;
constexpr unsigned kTrees = 400;
constexpr unsigned kPairs = 200;
constexpr unsigned kMostValue = 40;
constexpr unsigned kMostSlack = 6;

class Sampled final : public biyos::tree::Explorer
{
  public:
    explicit Sampled(unsigned seed) : engine_(seed)
    {
        for (Real &value : values_)
        {
            value = engine_() % 4 == 0 ? kInfinity : drawn(kMostValue);
        }
    }

    Real optimum() const { return (std::ranges::min)(values_); }

    Evaluation evaluate(const Node &node, const Box &box, Real) override
    {
        const Real least = (std::ranges::min)(leaves(node, box));
        const std::optional<Candidate> found = candidate(least);
        const auto kind = engine_() % 4;
        if (kind == 0)
        {
            return unresolved(found);
        }
        if (kind == 1)
        {
            return estimated(std::isfinite(least) ? least + drawn(kMostSlack) - 3.0 : 0.0, found);
        }
        if (!std::isfinite(least))
        {
            return infeasible(engine_() % 4 != 0);
        }
        return bounded(least - drawn(kMostSlack), found);
    }

    void accept(const Node &) override {}

    std::span<const Branch> split(const Node &node, const Box &, const Bounds &) override
    {
        if (node.depth == kLevels || engine_() % 8 == 0)
        {
            return {};
        }
        return fork_.split(node.depth, 0.0, 10.0);
    }

  private:
    Real drawn(unsigned most) { return static_cast<Real>(engine_() % most); }

    std::span<const Real> leaves(const Node &node, const Box &box) const
    {
        std::span<const Real> held(values_);
        for (Index column = 0; column < node.depth; ++column)
        {
            const bool upper = identical(box.lower()[to_size(column)], 10.0);
            held = upper ? held.last(held.size() / 2) : held.first(held.size() / 2);
        }
        return held;
    }

    std::optional<Candidate> candidate(Real least)
    {
        if (!std::isfinite(least) || engine_() % 2 == 0)
        {
            return std::nullopt;
        }
        return Candidate{.objective = least + drawn(kMostSlack), .converged = engine_() % 2 == 0};
    }

    std::mt19937 engine_;
    std::array<Real, std::size_t{1} << kLevels> values_{};
    Fork fork_;
};

class BoundTest : public biyos::test::SearchFixture
{
};

}

TEST_F(BoundTest, Pruned)
{
    const Result result =
        scripted({{bounded(0.0), 2}, {bounded(10.0, kFound), 0}, {bounded(9.5), 2}});
    expect(result, TerminationStatus::Optimal, Claim::Global);
    EXPECT_EQ(result.tree.proven, 9.5);
    EXPECT_EQ(result.tree.nodes, 3);
    EXPECT_EQ(result.tree.open, 0);
    EXPECT_EQ(result.source, 1U);
}

TEST_F(BoundTest, Boundary)
{
    const Result result =
        scripted({{bounded(0.0), 2}, {bounded(10.0, kFound), 0}, {bounded(9.0), 2}});
    expect(result, TerminationStatus::Optimal, Claim::Global);
    EXPECT_EQ(result.tree.proven, 9.0);
    EXPECT_EQ(result.tree.open, 0);
}

TEST_F(BoundTest, Beyond)
{
    const Result result = scripted({{bounded(0.0), 2},
                                    {bounded(10.0, kFound), 0},
                                    {bounded(8.5), 2},
                                    {bounded(9.5), 0},
                                    {bounded(9.5), 0}});
    expect(result, TerminationStatus::Optimal, Claim::Global);
    EXPECT_EQ(result.tree.proven, 9.5);
    EXPECT_EQ(result.tree.nodes, 5);
}

TEST_F(BoundTest, Incumbent)
{
    const Result result =
        scripted({{bounded(0.0, kFound), 2}, {infeasible(true), 0}, {infeasible(true), 0}});
    expect(result, TerminationStatus::Optimal, Claim::Global);
    EXPECT_EQ(result.tree.bound, 10.0);
    EXPECT_EQ(result.tree.proven, 10.0);
}

TEST_F(BoundTest, Parent)
{
    const Candidate found{.objective = 6.0, .converged = true};
    const Result result =
        scripted({{bounded(5.0), 2}, {bounded(3.0), 0}, {bounded(6.0, found), 0}});
    expect(result, TerminationStatus::Optimal, Claim::Global);
    EXPECT_EQ(result.tree.bound, 5.0);
    EXPECT_EQ(result.tree.proven, 5.0);
}

TEST_F(BoundTest, NotNumber)
{
    const Result result =
        scripted({{bounded(5.0), 2}, {bounded(kNaN), 0}, {bounded(10.0, kFound), 0}});
    expect(result, TerminationStatus::LocallySolved, Claim::Local);
    EXPECT_EQ(result.tree.bound, 5.0);
    EXPECT_EQ(result.tree.proven, 5.0);
}

TEST_F(BoundTest, Unresolved)
{
    const Result result =
        scripted({{bounded(9.5), 2}, {unresolved(), 0}, {bounded(10.0, kFound), 0}});
    expect(result, TerminationStatus::Optimal, Claim::Global);
    EXPECT_EQ(result.tree.proven, 9.5);
    EXPECT_EQ(result.tree.nodes, 3);
}

TEST_F(BoundTest, ProvedChildren)
{
    const Result result =
        scripted({{estimated(5.0), 2}, {bounded(10.0, kFound), 0}, {bounded(9.5), 2}});
    expect(result, TerminationStatus::Optimal, Claim::Global);
    EXPECT_EQ(result.tree.proven, 9.5);
}

TEST_F(BoundTest, EstimateCloses)
{
    const Result result =
        scripted({{bounded(4.0), 2}, {bounded(10.0, kFound), 0}, {estimated(9.5), 2}});
    expect(result, TerminationStatus::LocallySolved, Claim::Local);
    EXPECT_EQ(result.tree.open, 0);
    EXPECT_EQ(result.tree.bound, 9.5);
    EXPECT_EQ(result.tree.proven, 4.0);
}

TEST_F(BoundTest, EstimatePrunes)
{
    const Candidate worse{.objective = 20.0, .converged = true};
    const Result result = scripted({{bounded(4.0), 2},
                                    {estimated(8.0, worse), 2},
                                    {estimated(9.5), 2},
                                    {bounded(10.0, kFound), 0},
                                    {bounded(10.0), 0}});
    expect(result, TerminationStatus::LocallySolved, Claim::Local);
    EXPECT_EQ(result.tree.bound, 9.5);
    EXPECT_EQ(result.tree.proven, 4.0);
}

TEST_F(BoundTest, EstimateAbove)
{
    const Result result =
        scripted({{estimated(9.5), 2}, {bounded(10.0, kFound), 0}, {bounded(8.0), 2}});
    expect(result, TerminationStatus::LocallySolved, Claim::Local);
    EXPECT_EQ(result.tree.bound, 9.5);
    EXPECT_EQ(result.tree.proven, -kInfinity);
}

TEST_F(BoundTest, OpenProof)
{
    const Candidate found{.objective = 5.5, .converged = true};
    const Result result = scripted({{bounded(1.0), 2},
                                    {estimated(7.0), 2},
                                    {bounded(5.0), 2},
                                    {bounded(7.0), 0},
                                    {bounded(7.0), 0},
                                    {bounded(5.0, found), 0}});
    expect(result, TerminationStatus::LocallySolved, Claim::Local);
    EXPECT_EQ(result.tree.open, 3);
    EXPECT_EQ(result.tree.bound, 5.0);
    EXPECT_EQ(result.tree.proven, 1.0);
}

TEST_F(BoundTest, Unvisited)
{
    const Result result = scripted({{bounded(1.0), 2},
                                    {bounded(5.0), 0},
                                    {estimated(9.5), 2},
                                    {bounded(10.0, kFound), 0},
                                    {bounded(9.5), 0}});
    expect(result, TerminationStatus::LocallySolved, Claim::Local);
    EXPECT_EQ(result.tree.nodes, 4);
    EXPECT_EQ(result.tree.open, 0);
    EXPECT_EQ(result.tree.bound, 5.0);
    EXPECT_EQ(result.tree.proven, 1.0);
}

TEST_F(BoundTest, ProvedLater)
{
    const Result result = scripted({{estimated(7.0), 2},
                                    {bounded(8.0), 2},
                                    {bounded(9.5), 2},
                                    {bounded(9.8, kFound), 0},
                                    {bounded(9.9), 0}});
    expect(result, TerminationStatus::Optimal, Claim::Global);
    EXPECT_EQ(result.tree.proven, 9.5);
    EXPECT_EQ(result.tree.nodes, 5);
}

TEST_F(BoundTest, Rounding)
{
    allow({.absolute = 1e-6, .relative = 0.0});
    constexpr Real kObjective = 1964.2528297337042;
    constexpr Real kBound = 1964.2528287337041;
    const Candidate found{.objective = kObjective, .converged = true};
    const Result result = scripted({{bounded(0.0), 2},
                                    {bounded(kObjective, found), 0},
                                    {bounded(kBound), 2},
                                    {infeasible(true), 0},
                                    {infeasible(true), 0}});
    expect(result, TerminationStatus::Optimal, Claim::Global);
}

TEST_F(BoundTest, OnePredicate)
{
    std::mt19937 engine(5);
    unsigned pruned = 0;
    for (unsigned k = 0; k < kPairs; ++k)
    {
        const Band gap{.absolute = 1e-6, .relative = 1e-9 * static_cast<Real>(engine() % 3)};
        const Real objective = 1e-6 * static_cast<Real>(engine() % 4000000000U) - 2000.0;
        const Real edge = objective - (std::max)(gap.absolute, gap.relative * std::abs(objective));
        const std::array<Real, 3> near_edge{std::nextafter(edge, -kInfinity),
                                            edge,
                                            std::nextafter(edge, kInfinity)};
        const Real bound = near_edge[engine() % near_edge.size()];
        const Candidate found{.objective = objective, .converged = true};
        allow(gap);
        const Result result = scripted({{bounded(-1e6), 2},
                                        {bounded(objective, found), 0},
                                        {bounded(bound), 2},
                                        {infeasible(true), 0},
                                        {infeasible(true), 0}});
        expect(result, TerminationStatus::Optimal, Claim::Global);
        pruned += result.tree.nodes == 3 ? 1 : 0;
    }
    EXPECT_GT(pruned, 0U);
    EXPECT_LT(pruned, kPairs);
}

TEST_F(BoundTest, Enumerated)
{
    unsigned global = 0;
    unsigned above = 0;
    for (unsigned seed = 1; seed <= kTrees; ++seed)
    {
        Sampled explorer(seed);
        const Result result = searched(explorer, kLevels);
        const Real optimum = explorer.optimum();
        EXPECT_LE(result.tree.proven, optimum);
        EXPECT_LE(result.tree.proven, result.tree.bound);
        above += result.tree.bound > optimum ? 1 : 0;
        if (result.report.claim != Claim::Global)
        {
            continue;
        }
        ++global;
        const bool empty = !std::isfinite(optimum);
        EXPECT_EQ(result.report.status == TerminationStatus::Infeasible, empty);
        EXPECT_EQ(result.tree.incumbent.has_value(), !empty);
        if (result.tree.incumbent)
        {
            EXPECT_LE(result.tree.incumbent->objective, optimum + 1.0);
        }
    }
    EXPECT_GT(global, 0U);
    EXPECT_LT(global, kTrees);
    EXPECT_GT(above, 0U);
}
