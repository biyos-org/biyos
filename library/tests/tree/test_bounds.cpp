#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/options.hpp"
#include "explorers.hpp"
#include "fixture.hpp"
#include "nan.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"
#include "tree/store.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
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
using biyos::Option;
using biyos::Real;
using biyos::TerminationStatus;
using biyos::to_size;
using biyos::test::bounded;
using biyos::test::estimated;
using biyos::test::exact;
using biyos::test::expect;
using biyos::test::Fork;
using biyos::test::infeasible;
using biyos::test::kFound;
using biyos::test::kNaN;
using biyos::test::unresolved;
using biyos::tree::Bounds;
using biyos::tree::Box;
using biyos::tree::Branch;
using biyos::tree::Candidate;
using biyos::tree::Depths;
using biyos::tree::Evaluation;
using biyos::tree::Node;
using biyos::tree::Result;

constexpr Index kLevels = 5;
constexpr unsigned kTrees = 400;
constexpr unsigned kPairs = 200;
constexpr unsigned kMostValue = 40;
constexpr unsigned kMostSlack = 6;

using Values = std::array<Real, std::size_t{1} << kLevels>;

Real least_of(const Values &values, const Node &node, const Box &box)
{
    std::span<const Real> held(values);
    for (Index column = 0; column < node.depth; ++column)
    {
        const bool upper = identical(box.lower()[to_size(column)], 10.0);
        held = upper ? held.last(held.size() / 2) : held.first(held.size() / 2);
    }
    return (std::ranges::min)(held);
}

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

    const Values &values() const { return values_; }
    Real optimum() const { return (std::ranges::min)(values_); }

    Depths depths(const Box &) const override { return {.choices = kLevels, .reach = kLevels}; }

    Evaluation evaluate(const Node &node, const Box &box, Real) override
    {
        const Real least = least_of(values_, node, box);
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

    void hold(const Node &) override {}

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

    std::optional<Candidate> candidate(Real least)
    {
        if (!std::isfinite(least) || engine_() % 2 == 0)
        {
            return std::nullopt;
        }
        return Candidate{.objective = least + drawn(kMostSlack), .converged = engine_() % 2 == 0};
    }

    std::mt19937 engine_;
    Values values_{};
    Fork fork_;
};

class Tightened final : public biyos::tree::Explorer
{
  public:
    explicit Tightened(unsigned seed) : loose_(seed), engine_(~seed)
    {
        for (std::size_t i = 0; i < values_.size(); ++i)
        {
            values_[i] = engine_() % 3 == 0 ? kInfinity : loose_.values()[i] + slack();
        }
    }

    Real optimum() const { return (std::ranges::min)(values_); }

    Depths depths(const Box &box) const override { return loose_.depths(box); }

    Evaluation evaluate(const Node &node, const Box &box, Real incumbent) override
    {
        const Real bound = least_of(values_, node, box) - slack();
        const bool known = engine_() % 3 != 0;
        return exact(loose_.evaluate(node, box, incumbent), known ? bound : -kInfinity);
    }

    void accept(const Node &node) override { loose_.accept(node); }

    void hold(const Node &node) override { loose_.hold(node); }

    std::span<const Branch> split(const Node &node, const Box &box, const Bounds &bounds) override
    {
        return loose_.split(node, box, bounds);
    }

  private:
    Real slack() { return static_cast<Real>(engine_() % kMostSlack); }

    Sampled loose_;
    std::mt19937 engine_;
    Values values_{};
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
    options_.set_string(Option::NodeSelect, "best");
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

TEST_F(BoundTest, Exact)
{
    const Result result =
        scripted({{bounded(4.0), 2}, {bounded(10.0, kFound), 0}, {exact(estimated(9.5), 9.2), 2}});
    expect(result, TerminationStatus::Optimal, Claim::Global);
    EXPECT_EQ(result.tree.bound, 9.5);
    EXPECT_EQ(result.tree.proven, 9.2);
}

TEST_F(BoundTest, ExactBelow)
{
    const Result result =
        scripted({{bounded(4.0), 2}, {bounded(10.0, kFound), 0}, {exact(bounded(9.5), 3.0), 2}});
    expect(result, TerminationStatus::Optimal, Claim::Global);
    EXPECT_EQ(result.tree.proven, 9.5);
}

TEST_F(BoundTest, ExactInherited)
{
    const Result result =
        scripted({{exact(bounded(4.0), 9.5), 2}, {bounded(10.0, kFound), 0}, {unresolved(), 0}});
    expect(result, TerminationStatus::Optimal, Claim::Global);
    EXPECT_EQ(result.tree.nodes, 3);
    EXPECT_EQ(result.tree.bound, 9.5);
    EXPECT_EQ(result.tree.proven, 9.5);
    EXPECT_EQ(result.report.checks.front().value, 0.5);
}

TEST_F(BoundTest, ExactShort)
{
    const Result result =
        scripted({{exact(bounded(4.0), 8.5), 2}, {bounded(10.0, kFound), 0}, {unresolved(), 0}});
    expect(result, TerminationStatus::LocallySolved, Claim::Local);
    EXPECT_EQ(result.tree.proven, 8.5);
    EXPECT_EQ(result.report.checks.front().value, 1.5);
}

TEST_F(BoundTest, ExactNeverStops)
{
    const Candidate better{.objective = 6.0, .converged = true};
    for (const Real given : {9.5, kInfinity})
    {
        const Result result = scripted({{exact(bounded(4.0), given), 2},
                                        {bounded(10.0, kFound), 0},
                                        {bounded(4.5, better), 0}});
        expect(result, TerminationStatus::Optimal, Claim::Global);
        EXPECT_EQ(result.tree.nodes, 3);
        EXPECT_EQ(result.tree.incumbent->objective, 6.0);
        EXPECT_EQ(result.tree.proven, 6.0);
    }
}

TEST_F(BoundTest, ExactNotNumber)
{
    const Result result =
        scripted({{exact(bounded(5.0), kNaN), 2}, {bounded(10.0, kFound), 0}, {unresolved(), 0}});
    expect(result, TerminationStatus::LocallySolved, Claim::Local);
    EXPECT_EQ(result.tree.proven, 5.0);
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

TEST_F(BoundTest, EnumeratedExact)
{
    unsigned gained = 0;
    unsigned beyond = 0;
    for (unsigned seed = 1; seed <= kTrees; ++seed)
    {
        Sampled loose(seed);
        const Result plain = searched(loose, kLevels);
        Tightened explorer(seed);
        const Result result = searched(explorer, kLevels);
        EXPECT_EQ(result.tree.nodes, plain.tree.nodes);
        EXPECT_EQ(result.source, plain.source);
        EXPECT_LE(result.tree.proven, explorer.optimum());
        EXPECT_GE(result.tree.proven, plain.tree.proven);
        EXPECT_EQ(result.report.status == TerminationStatus::Infeasible,
                  plain.report.status == TerminationStatus::Infeasible);
        if (result.report.claim != Claim::Global || !result.tree.incumbent)
        {
            continue;
        }
        EXPECT_LE(result.tree.incumbent->objective, explorer.optimum() + 1.0);
        gained += plain.report.claim != Claim::Global ? 1U : 0U;
        beyond += result.tree.incumbent->objective > loose.optimum() + 1.0 ? 1U : 0U;
    }
    EXPECT_GT(gained, 0U);
    EXPECT_GT(beyond, 0U);
}
