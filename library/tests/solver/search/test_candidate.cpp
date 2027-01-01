#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "edges.hpp"
#include "mixed.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "oracle.hpp"
#include "rig.hpp"
#include "solver/search/candidate.hpp"
#include "solver/search/explorer.hpp"
#include "solver/search/node.hpp"
#include "timed.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"
#include "tree/store.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using biyos::Box;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::identical;
using biyos::Real;
using biyos::TimingTree;
using biyos::VariableKind;
using biyos::solver::search::Explorer;
using biyos::solver::search::pin_of;
using biyos::test::bowl;
using biyos::test::built;
using biyos::test::continuous;
using biyos::test::integer;
using biyos::test::Mixed;
using biyos::test::Rig;
using biyos::test::sliding;
using biyos::test::under;
using biyos::tree::Candidate;
using biyos::tree::Evaluation;
using biyos::tree::Node;
using biyos::tree::Outcome;

constexpr Real kDrift = 8e-6;
constexpr Real kCrossed = 2.000005;
constexpr std::array kCentres{1.4, 2.6, 0.3, 0.7};
constexpr std::array kNearest{1.0, 3.0, 0.0};
constexpr Real kCap = 1.9999995;
constexpr Real kShort = 1e-7;
constexpr Real kFixed = 0.3;
constexpr Real kPrice = 1e5;
constexpr Real kApart = 5e-9;
constexpr std::string_view kLeft =
    "the convergence tests leave out the gain from bounds missed within tolerance";

struct Ceiling
{
    Real upper;
    Real integer;
};

constexpr std::array kCeilings{Ceiling{.upper = 1.999995, .integer = 1.0},
                               Ceiling{.upper = kCap, .integer = 2.0}};
constexpr std::array kEmptyLower{0.0, 0.0};
constexpr std::array kEmptyUpper{0.0, 1.0};

struct Pin
{
    Real value;
    Box node;
    Real pin;
};

constexpr std::array kPins{Pin{.value = 0.5, .node = {.lower = 0.0, .upper = 4.0}, .pin = 0.0},
                           Pin{.value = 0.4, .node = {.lower = 1.0, .upper = 4.0}, .pin = 1.0},
                           Pin{.value = 3.6, .node = {.lower = 0.0, .upper = 3.0}, .pin = 3.0},
                           Pin{.value = 2.000004, .node = {.lower = 0.0, .upper = 4.0}, .pin = 2.0},
                           Pin{.value = -0.3, .node = {.lower = -2.0, .upper = 2.0}, .pin = 0.0}};

constexpr Node kRoot{.id = 0,
                     .bound = -biyos::kInfinity,
                     .proven = -biyos::kInfinity,
                     .estimate = -biyos::kInfinity,
                     .parent = -1,
                     .depth = 0,
                     .start = 0,
                     .count = 0,
                     .live = 0,
                     .state = biyos::tree::State::Open};
constexpr Node kChild{.id = 1,
                      .bound = -biyos::kInfinity,
                      .proven = -biyos::kInfinity,
                      .estimate = -biyos::kInfinity,
                      .parent = 0,
                      .depth = 1,
                      .start = 0,
                      .count = 0,
                      .live = 0,
                      .state = biyos::tree::State::Open};
constexpr std::array kNodes{kRoot, kChild};

struct Found
{
    std::string objective;
    std::string brick;
    std::string rank;
    std::string module;
};

Mixed near()
{
    return {
        .columns = {integer(0.0, 4.0), continuous(0.0, 4.0)},
        .linear = {-2.0 * (1.0 + kDrift), -4.6},
        .squares = {1.0, 1.0},
        .rows = {{.linear = {1.0, 1.0}, .squares = {}, .lower = -biyos::kInfinity, .upper = 5.0}},
        .sense = biyos::ObjectiveSense::Minimize};
}

Mixed edge()
{
    const Mixed::Row cap{.linear = {1.0, -1.0},
                         .squares = {},
                         .lower = -biyos::kInfinity,
                         .upper = kDrift};
    const Mixed::Row floor{.linear = {1.0, 1.0},
                           .squares = {},
                           .lower = 2.0 + kDrift,
                           .upper = biyos::kInfinity};
    return {.columns = {integer(0.0, 4.0), continuous(0.0, 4.0)},
            .linear = {-1.0, 2.0},
            .squares = {},
            .rows = {cap, floor},
            .sense = biyos::ObjectiveSense::Minimize};
}

Mixed stuck()
{
    Mixed mixed = edge();
    mixed.columns[1] = continuous(0.0, 1.0 + kDrift / 2.0);
    return mixed;
}

Mixed discrete()
{
    Mixed mixed = bowl();
    mixed.columns[1] = integer(0.0, 4.0);
    return mixed;
}

Mixed whole()
{
    Mixed mixed = discrete();
    mixed.linear = {-2.0, -4.0};
    mixed.squares = {1.0, 1.0};
    return mixed;
}

Mixed fractional()
{
    Mixed mixed{
        .columns = {integer(0.0, 4.0), integer(0.0, 4.0), integer(0.0, 4.0), continuous(0.0, 4.0)},
        .linear = {},
        .squares = {1.0, 1.0, 1.0, 1.0},
        .rows = {},
        .sense = biyos::ObjectiveSense::Minimize};
    for (const Real centre : kCentres)
    {
        mixed.linear.push_back(-2.0 * centre);
    }
    return mixed;
}

Mixed crossing()
{
    Mixed mixed = near();
    mixed.columns[0] = integer(kCrossed, 5.0);
    mixed.linear[0] = -2.0;
    return mixed;
}

Mixed ceiling(Real upper)
{
    Mixed mixed = near();
    mixed.columns[0] = integer(0.0, upper);
    mixed.linear[0] = -6.0;
    return mixed;
}

Mixed capped()
{
    Mixed mixed = near();
    mixed.linear[0] = -6.0;
    mixed.rows = {{.linear = {1.0, 0.0}, .squares = {}, .lower = -biyos::kInfinity, .upper = kCap}};
    return mixed;
}

Mixed shallow()
{
    const Mixed::Row floor{.linear = {1.0, 1.0, 0.0},
                           .squares = {},
                           .lower = 3.0 - kShort,
                           .upper = biyos::kInfinity};
    return {.columns = {integer(0.0, 4.0), integer(0.0, 4.0), continuous(kFixed, kFixed)},
            .linear = {1.0, 2.0, 1.0},
            .squares = {},
            .rows = {floor},
            .sense = biyos::ObjectiveSense::Minimize};
}

Mixed squeezed()
{
    const Mixed::Row floor{.linear = {0.0, 1.0},
                           .squares = {},
                           .lower = 0.0,
                           .upper = biyos::kInfinity};
    const Mixed::Row cap{.linear = {0.0, 1.0},
                         .squares = {},
                         .lower = -biyos::kInfinity,
                         .upper = -kApart};
    return {.columns = {integer(0.0, 4.0), continuous(-1.0, 1.0)},
            .linear = {1.0, -kPrice},
            .squares = {},
            .rows = {floor, cap},
            .sense = biyos::ObjectiveSense::Minimize};
}

Mixed tied()
{
    Mixed mixed = discrete();
    mixed.linear = {-2.0 * (1.0 + kDrift), -2.0 * (2.0 - kDrift)};
    mixed.squares = {1.0, 1.0};
    return mixed;
}

Mixed sloped()
{
    return {
        .columns = {integer(0.0, 4.0), continuous(0.0, 4.0)},
        .linear = {-3.0 - 2.0 * kDrift, -1.0},
        .squares = {1.0, 0.0},
        .rows = {{.linear = {1.0, 1.0}, .squares = {}, .lower = -biyos::kInfinity, .upper = 3.0}},
        .sense = biyos::ObjectiveSense::Minimize};
}

Mixed flipped()
{
    Mixed mixed = bowl();
    mixed.linear = {2.8, 4.6};
    mixed.squares = {-1.0, -1.0};
    mixed.sense = biyos::ObjectiveSense::Maximize;
    return mixed;
}

std::string value_of(const Event &event, std::string_view name)
{
    for (const biyos::Field &field : event.fields)
    {
        if (field.name == name)
        {
            return field.value;
        }
    }
    return {};
}

struct Keeper
{
    std::vector<Found> *found;

    void operator()(const Event &event) const
    {
        found->push_back({.objective = value_of(event, "objective"),
                          .brick = value_of(event, "brick"),
                          .rank = value_of(event, "rank"),
                          .module = event.module});
    }
};

struct Stopper
{
    Rig *rig;

    void operator()(const Event &event) const
    {
        if (biyos::test::at_edge(event, "solver", "round", "begin"))
        {
            rig->env.interrupt().request();
        }
    }
};

struct Halter
{
    Rig *rig;

    void operator()(const Event &) const { rig->env.interrupt().request(); }
};

Explorer explorer_of(Rig &rig)
{
    return {rig.node, rig.env.registry(), rig.lookup, rig.deadline, rig.timing};
}

biyos::tree::Result searched(Rig &rig, Explorer &explorer)
{
    biyos::tree::Search search(rig.env.registry(), rig.lookup, rig.node.box());
    return search.run(explorer, rig.deadline, rig.timing);
}

Evaluation evaluated(Rig &rig, Explorer &explorer, const Node &node)
{
    const biyos::tree::Box box = rig.node.box().value();
    return explorer.evaluate(node, box, biyos::kInfinity);
}

bool integral(std::span<const Real> x)
{
    for (const Real value : x)
    {
        if (!identical(value, std::round(value)))
        {
            return false;
        }
    }
    return true;
}

std::vector<Real> discrete_values(const Mixed &mixed, std::span<const Real> x)
{
    std::vector<Real> values;
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        if (mixed.columns[j].kind != biyos::VariableKind::Continuous)
        {
            values.push_back(x[j]);
        }
    }
    return values;
}

std::int64_t count_of(const TimingTree &tree, std::string_view name, std::string_view parent)
{
    std::int64_t count = 0;
    for (std::size_t at = 0; at < tree.nodes().size(); ++at)
    {
        const TimingTree::Node &timed = tree.nodes()[at];
        if (timed.name == name && (parent.empty() || under(tree, at, parent)))
        {
            count += timed.count;
        }
    }
    return count;
}

void expect_found(const Mixed &mixed, std::span<const Real> rounded)
{
    SCOPED_TRACE(rounded.size());
    Rig rig(built(mixed));
    std::vector<Found> found;
    rig.env.events().add_hook(EventKind::Solution, EventLevel::Info, Keeper{&found});
    Explorer explorer = explorer_of(rig);
    const biyos::tree::Result result = searched(rig, explorer);
    ASSERT_TRUE(result.tree.incumbent);
    const std::span<const Real> x = explorer.incumbent();
    biyos::test::expect_accepted(rig, mixed, x, result.tree.incumbent->objective);
    const std::vector<Real> values = discrete_values(mixed, x);
    EXPECT_TRUE(integral(values));
    if (!rounded.empty())
    {
        EXPECT_TRUE(std::ranges::equal(values, rounded, identical));
    }
    ASSERT_FALSE(found.empty());
    const Real objective = rig.problem.sense() * result.tree.incumbent->objective;
    EXPECT_EQ(found.back().objective, biyos::text_of(objective));
}

}

TEST(CandidateTest, Rounded)
{
    Rig rig(built(near()));
    Explorer explorer = explorer_of(rig);
    const Evaluation evaluation = evaluated(rig, explorer, kChild);
    ASSERT_TRUE(evaluation.candidate);
    explorer.accept(kChild);
    const std::span<const Real> x = explorer.incumbent();
    ASSERT_EQ(x.size(), 2U);
    EXPECT_TRUE(identical(x[0], 1.0));
    EXPECT_TRUE(identical(evaluation.candidate->objective, rig.problem.objective(x)));
    EXPECT_TRUE(evaluation.candidate->converged);
    EXPECT_EQ(count_of(rig.tree, "fix", "round"), 1);
}

TEST(CandidateTest, Whole)
{
    for (const bool presolve : {true, false})
    {
        SCOPED_TRACE(presolve);
        Rig rig(built(shallow()), {.presolve = presolve});
        const biyos::tree::Box box = rig.node.box().value();
        const biyos::solver::search::NodeResult solved = rig.solve(box.lower(), box.upper());
        ASSERT_TRUE(solved.point);
        EXPECT_LT((*solved.point)[0], 3.0 - kShort / 2.0);
        ASSERT_TRUE(rig.node.round());
        const std::span<const Real> x = rig.node.settled().x;
        ASSERT_EQ(x.size(), 3U);
        EXPECT_TRUE(identical(x[0], 3.0));
        EXPECT_TRUE(identical(x[1], 0.0));
        EXPECT_TRUE(identical(x[2], kFixed));
    }
}

TEST(CandidateTest, Missed)
{
    Rig rig(built(squeezed()));
    std::vector<EventLevel> levels;
    const auto keep = [&levels](const Event &event)
    {
        if (event.text == kLeft)
        {
            levels.push_back(event.level);
        }
    };
    rig.env.events().add_hook(EventKind::Message, EventLevel::Debug, keep);
    Explorer explorer = explorer_of(rig);
    const Evaluation evaluation = evaluated(rig, explorer, kChild);
    ASSERT_TRUE(evaluation.candidate);
    EXPECT_TRUE(evaluation.candidate->converged);
    EXPECT_EQ(levels, std::vector{EventLevel::Debug});
}

TEST(CandidateTest, Settled)
{
    Rig rig(built(whole()));
    std::vector<Found> found;
    rig.env.events().add_hook(EventKind::Solution, EventLevel::Info, Keeper{&found});
    Explorer explorer = explorer_of(rig);
    const Evaluation evaluation = evaluated(rig, explorer, kChild);
    ASSERT_TRUE(evaluation.candidate);
    EXPECT_TRUE(evaluation.candidate->converged);
    EXPECT_EQ(count_of(rig.tree, "fix", "round"), 0);
    explorer.accept(kChild);
    ASSERT_EQ(found.size(), 1U);
    EXPECT_EQ(found[0].brick, "round");
}

TEST(CandidateTest, Unimproved)
{
    Rig rig(built(whole()));
    std::vector<Found> found;
    rig.env.events().add_hook(EventKind::Solution, EventLevel::Info, Keeper{&found});
    Explorer explorer = explorer_of(rig);
    const Evaluation evaluation = evaluated(rig, explorer, kRoot);
    ASSERT_TRUE(evaluation.candidate);
    EXPECT_EQ(count_of(rig.tree, "fix", "round"), 1);
    explorer.accept(kRoot);
    ASSERT_EQ(found.size(), 1U);
    EXPECT_EQ(found[0].brick, "round");
}

TEST(CandidateTest, Tied)
{
    Rig rig(built(tied()));
    std::vector<Found> found;
    rig.env.events().add_hook(EventKind::Solution, EventLevel::Info, Keeper{&found});
    Explorer explorer = explorer_of(rig);
    const Evaluation evaluation = evaluated(rig, explorer, kRoot);
    ASSERT_TRUE(evaluation.candidate);
    EXPECT_TRUE(evaluation.candidate->converged);
    EXPECT_EQ(count_of(rig.tree, "fix", "round"), 1);
    explorer.accept(kRoot);
    ASSERT_EQ(found.size(), 1U);
    EXPECT_EQ(found[0].brick, "fix");
}

TEST(CandidateTest, Repaired)
{
    const Mixed mixed = edge();
    Rig rig(built(mixed));
    std::vector<Found> found;
    rig.env.events().add_hook(EventKind::Solution, EventLevel::Info, Keeper{&found});
    Explorer explorer = explorer_of(rig);
    const Evaluation evaluation = evaluated(rig, explorer, kChild);
    ASSERT_TRUE(evaluation.candidate);
    explorer.accept(kChild);
    const std::span<const Real> x = explorer.incumbent();
    ASSERT_EQ(x.size(), 2U);
    EXPECT_TRUE(identical(x[0], 1.0));
    EXPECT_TRUE(rig.tolerances.satisfies_lower(x[0] + x[1], mixed.rows[1].lower));
    EXPECT_TRUE(identical(evaluation.candidate->objective, rig.problem.objective(x)));
    EXPECT_EQ(count_of(rig.tree, "fix", "round"), 1);
    ASSERT_EQ(found.size(), 1U);
    EXPECT_EQ(found[0].brick, "fix");
}

TEST(CandidateTest, Unrepaired)
{
    for (const Node &node : kNodes)
    {
        SCOPED_TRACE(node.depth);
        Rig rig(built(stuck()));
        Explorer explorer = explorer_of(rig);
        const Evaluation evaluation = evaluated(rig, explorer, node);
        EXPECT_EQ(evaluation.outcome, Outcome::Bounded);
        EXPECT_FALSE(evaluation.candidate);
        EXPECT_EQ(count_of(rig.tree, "fix", "round"), 1);
    }
}

TEST(CandidateTest, Referee)
{
    for (const Mixed &mixed : {bowl(), near(), edge(), discrete(), fractional(), flipped()})
    {
        expect_found(mixed, {});
    }
}

TEST(CandidateTest, Discrete)
{
    Rig rig(built(discrete()));
    std::vector<Found> found;
    rig.env.events().add_hook(EventKind::Solution, EventLevel::Info, Keeper{&found});
    Explorer explorer = explorer_of(rig);
    const Evaluation evaluation = evaluated(rig, explorer, kRoot);
    ASSERT_TRUE(evaluation.candidate);
    explorer.accept(kRoot);
    const std::span<const Real> x = explorer.incumbent();
    ASSERT_EQ(x.size(), 2U);
    EXPECT_TRUE(identical(x[0], 1.0));
    EXPECT_TRUE(identical(x[1], 2.0));
    EXPECT_TRUE(identical(evaluation.candidate->objective, rig.problem.objective(x)));
    EXPECT_TRUE(evaluation.candidate->converged);
    ASSERT_EQ(found.size(), 1U);
    EXPECT_EQ(found[0].brick, "fix");
}

TEST(CandidateTest, Crossing)
{
    for (const Node &node : kNodes)
    {
        SCOPED_TRACE(node.depth);
        Rig rig(built(crossing()));
        Explorer explorer = explorer_of(rig);
        const Evaluation evaluation = evaluated(rig, explorer, node);
        ASSERT_TRUE(evaluation.candidate);
        explorer.accept(node);
        const std::span<const Real> x = explorer.incumbent();
        ASSERT_EQ(x.size(), 2U);
        EXPECT_TRUE(identical(x[0], 3.0));
    }
}

TEST(CandidateTest, Ceiling)
{
    for (const Ceiling &side : kCeilings)
    {
        for (const Node &node : kNodes)
        {
            SCOPED_TRACE(node.depth);
            SCOPED_TRACE(side.upper);
            Rig rig(built(ceiling(side.upper)));
            Explorer explorer = explorer_of(rig);
            const Evaluation evaluation = evaluated(rig, explorer, node);
            ASSERT_TRUE(evaluation.candidate);
            EXPECT_TRUE(evaluation.candidate->converged);
            explorer.accept(node);
            EXPECT_TRUE(identical(explorer.incumbent()[0], side.integer));
        }
    }
}

TEST(CandidateTest, Semi)
{
    for (const VariableKind kind : {VariableKind::SemiContinuous, VariableKind::SemiInteger})
    {
        SCOPED_TRACE(static_cast<int>(kind));
        Mixed mixed = bowl();
        mixed.columns[0] = {.kind = kind, .lower = 1.0, .upper = 4.0};
        Rig rig(built(mixed));
        Explorer explorer = explorer_of(rig);
        const Evaluation evaluation = evaluated(rig, explorer, kRoot);
        EXPECT_FALSE(evaluation.candidate);
        EXPECT_EQ(count_of(rig.tree, "fix", "round"), 0);
    }
}

TEST(CandidateTest, Presolved)
{
    for (const Node &node : kNodes)
    {
        SCOPED_TRACE(node.depth);
        Rig rig(built(capped()));
        Explorer explorer = explorer_of(rig);
        const Evaluation evaluation = evaluated(rig, explorer, node);
        ASSERT_TRUE(evaluation.candidate);
        explorer.accept(node);
        const std::span<const Real> x = explorer.incumbent();
        ASSERT_EQ(x.size(), 2U);
        EXPECT_TRUE(identical(x[0], 2.0));
        EXPECT_TRUE(evaluation.candidate->converged);
    }
}

TEST(CandidateTest, Pinned)
{
    Rig rig(built(bowl()));
    for (const Pin &pin : kPins)
    {
        SCOPED_TRACE(pin.value);
        const std::optional<Real> found =
            pin_of(VariableKind::Integer, pin.value, pin.node, rig.tolerances);
        ASSERT_TRUE(found);
        EXPECT_TRUE(identical(*found, pin.pin));
    }
}

TEST(CandidateTest, Branched)
{
    Rig rig(built(fractional()));
    Explorer explorer = explorer_of(rig);
    const Evaluation evaluation = evaluated(rig, explorer, kChild);
    EXPECT_EQ(evaluation.outcome, Outcome::Bounded);
    EXPECT_FALSE(evaluation.candidate);
    EXPECT_EQ(count_of(rig.tree, "fix", "round"), 0);
}

TEST(CandidateTest, Skipped)
{
    Rig rig(built(edge()));
    Explorer explorer = explorer_of(rig);
    const biyos::tree::Box box(kEmptyLower, kEmptyUpper);
    const Evaluation evaluation = explorer.evaluate(kRoot, box, biyos::kInfinity);
    EXPECT_EQ(evaluation.outcome, Outcome::Infeasible);
    EXPECT_FALSE(evaluation.candidate);
    EXPECT_EQ(count_of(rig.tree, "round", ""), 0);
}

TEST(CandidateTest, Better)
{
    Rig plain(built(sloped()));
    const biyos::tree::Box box = plain.node.box().value();
    static_cast<void>(plain.solve(box.lower(), box.upper()));
    const std::optional<biyos::tree::Candidate> rounded = plain.node.round();
    ASSERT_TRUE(rounded);
    Rig rig(built(sloped()));
    std::vector<Found> found;
    rig.env.events().add_hook(EventKind::Solution, EventLevel::Info, Keeper{&found});
    Explorer explorer = explorer_of(rig);
    const Evaluation evaluation = evaluated(rig, explorer, kRoot);
    ASSERT_TRUE(evaluation.candidate);
    EXPECT_LT(evaluation.candidate->objective, rounded->objective);
    explorer.accept(kRoot);
    ASSERT_EQ(found.size(), 1U);
    EXPECT_EQ(found[0].brick, "fix");
}

TEST(CandidateTest, Claimed)
{
    Rig rig(built(sliding()));
    std::vector<Found> found;
    rig.env.events().add_hook(EventKind::Solution, EventLevel::Info, Keeper{&found});
    Explorer explorer = explorer_of(rig);
    const Evaluation evaluation = evaluated(rig, explorer, kRoot);
    ASSERT_TRUE(evaluation.candidate);
    ASSERT_TRUE(evaluation.claimed);
    EXPECT_FALSE(evaluation.candidate->converged);
    EXPECT_TRUE(evaluation.claimed->converged);
    EXPECT_LT(evaluation.candidate->objective, evaluation.claimed->objective);
    explorer.accept(kRoot);
    explorer.hold(kRoot);
    const Real lowest = rig.problem.objective(explorer.incumbent());
    EXPECT_TRUE(identical(lowest, evaluation.candidate->objective));
    explorer.replace_incumbent();
    const Real claimed = rig.problem.objective(explorer.incumbent());
    EXPECT_TRUE(identical(claimed, evaluation.claimed->objective));
    ASSERT_EQ(found.size(), 2U);
    EXPECT_EQ(found[0].brick, "round");
    EXPECT_EQ(found[1].brick, "fix");
}

TEST(CandidateTest, Cheapest)
{
    Rig rig(built(sliding(3e-7)));
    std::vector<Found> found;
    rig.env.events().add_hook(EventKind::Solution, EventLevel::Info, Keeper{&found});
    Explorer explorer = explorer_of(rig);
    const Evaluation evaluation = evaluated(rig, explorer, kRoot);
    ASSERT_TRUE(evaluation.candidate);
    ASSERT_TRUE(evaluation.claimed);
    EXPECT_TRUE(evaluation.candidate->converged);
    EXPECT_TRUE(identical(evaluation.claimed->objective, evaluation.candidate->objective));
    explorer.accept(kRoot);
    ASSERT_EQ(found.size(), 1U);
    EXPECT_EQ(found[0].brick, "round");
}

TEST(CandidateTest, Maximum)
{
    const std::array rounded{1.0};
    expect_found(flipped(), rounded);
}

TEST(CandidateTest, Fractional)
{
    Rig rig(built(fractional()));
    std::vector<Found> found;
    rig.env.events().add_hook(EventKind::Solution, EventLevel::Info, Keeper{&found});
    Explorer explorer = explorer_of(rig);
    const Evaluation evaluation = evaluated(rig, explorer, kRoot);
    ASSERT_TRUE(evaluation.candidate);
    EXPECT_TRUE(evaluation.candidate->converged);
    explorer.accept(kRoot);
    const std::span<const Real> x = explorer.incumbent();
    ASSERT_EQ(x.size(), kCentres.size());
    EXPECT_TRUE(std::ranges::equal(x.first(kNearest.size()), kNearest, identical));
    EXPECT_TRUE(identical(evaluation.candidate->objective, rig.problem.objective(x)));
    ASSERT_EQ(found.size(), 1U);
    EXPECT_EQ(found[0].brick, "fix");
}

TEST(CandidateTest, Event)
{
    Rig rig(built(bowl()));
    std::vector<Found> found;
    rig.env.events().add_hook(EventKind::Solution, EventLevel::Info, Keeper{&found});
    Explorer explorer = explorer_of(rig);
    const biyos::tree::Result result = searched(rig, explorer);
    ASSERT_TRUE(result.tree.incumbent);
    ASSERT_FALSE(found.empty());
    for (const Found &each : found)
    {
        EXPECT_EQ(each.module, "solver");
        EXPECT_EQ(each.rank, "1");
        EXPECT_TRUE(each.brick == "round" || each.brick == "fix");
    }
    EXPECT_EQ(found[0].brick, "fix");
    const Real objective = rig.problem.sense() * result.tree.incumbent->objective;
    EXPECT_EQ(found.back().objective, biyos::text_of(objective));
}

TEST(CandidateTest, Interrupted)
{
    Rig rig(built(bowl()));
    rig.env.events().add_hook(EventKind::Span, EventLevel::Info, Stopper{&rig});
    Explorer explorer = explorer_of(rig);
    static_cast<void>(evaluated(rig, explorer, kRoot));
    Rig stopped(built(bowl()));
    stopped.env.interrupt().request();
    const biyos::tree::Box box = stopped.node.box().value();
    static_cast<void>(stopped.solve(box.lower(), box.upper()));
    Rig plain(built(bowl()));
    Explorer running = explorer_of(plain);
    static_cast<void>(evaluated(plain, running, kRoot));
    const std::int64_t least = count_of(stopped.tree, "iteration", "");
    EXPECT_EQ(count_of(rig.tree, "fix", "round"), 1);
    EXPECT_EQ(count_of(rig.tree, "iteration", "round"), least);
    EXPECT_GT(count_of(plain.tree, "iteration", "round"), least);
}

TEST(CandidateTest, Stopped)
{
    Rig rig(built(edge()));
    rig.env.events().add_hook(EventKind::Span, EventLevel::Info, Stopper{&rig});
    Explorer explorer = explorer_of(rig);
    const Evaluation evaluation = evaluated(rig, explorer, kChild);
    EXPECT_EQ(evaluation.outcome, Outcome::Bounded);
    EXPECT_FALSE(evaluation.candidate);
    EXPECT_EQ(count_of(rig.tree, "fix", "round"), 1);
}

TEST(CandidateTest, Halted)
{
    Rig rig(built(fractional()));
    std::vector<Found> found;
    rig.env.events().add_hook(EventKind::Solution, EventLevel::Info, Keeper{&found});
    rig.env.events().add_hook(EventKind::Span, EventLevel::Info, Stopper{&rig});
    Explorer explorer = explorer_of(rig);
    const Evaluation evaluation = evaluated(rig, explorer, kRoot);
    ASSERT_TRUE(evaluation.candidate);
    EXPECT_FALSE(evaluation.candidate->converged);
    explorer.accept(kRoot);
    const std::span<const Real> x = explorer.incumbent();
    ASSERT_EQ(x.size(), kCentres.size());
    EXPECT_TRUE(std::ranges::equal(x.first(kNearest.size()), kNearest, identical));
    ASSERT_EQ(found.size(), 1U);
    EXPECT_EQ(found[0].brick, "fix");
}

TEST(CandidateTest, Answered)
{
    Rig plain(built(fractional()));
    Explorer whole = explorer_of(plain);
    const biyos::tree::Result full = searched(plain, whole);
    Rig rig(built(fractional()));
    std::vector<Found> found;
    rig.env.events().add_hook(EventKind::Solution, EventLevel::Info, Keeper{&found});
    rig.env.events().add_hook(EventKind::Solution, EventLevel::Info, Halter{&rig});
    Explorer explorer = explorer_of(rig);
    const biyos::tree::Result result = searched(rig, explorer);
    EXPECT_EQ(result.report.status, biyos::TerminationStatus::UserStop);
    EXPECT_LT(result.tree.nodes, full.tree.nodes);
    ASSERT_EQ(found.size(), 1U);
    ASSERT_TRUE(result.tree.incumbent);
    const Real objective = rig.problem.sense() * result.tree.incumbent->objective;
    EXPECT_EQ(found[0].objective, biyos::text_of(objective));
    const Real value = rig.problem.objective(explorer.incumbent());
    EXPECT_TRUE(identical(value, result.tree.incumbent->objective));
}

TEST(CandidateTest, Timed)
{
    Rig rig(built(bowl()));
    Explorer explorer = explorer_of(rig);
    static_cast<void>(evaluated(rig, explorer, kRoot));
    EXPECT_EQ(count_of(rig.tree, "round", ""), 1);
    EXPECT_EQ(count_of(rig.tree, "round", "node"), 0);
    EXPECT_EQ(count_of(rig.tree, "fix", "round"), 1);
    EXPECT_EQ(count_of(rig.tree, "node", ""), 1);
    EXPECT_GT(count_of(rig.tree, "bound", "node"), 0);
    EXPECT_EQ(count_of(rig.tree, "bound", "fix"), 0);
}

TEST(CandidateTest, Kept)
{
    for (const Mixed &mixed : {bowl(), near(), edge(), stuck()})
    {
        for (const Node &node : kNodes)
        {
            SCOPED_TRACE(node.depth);
            Rig plain(built(mixed));
            const biyos::tree::Box box = plain.node.box().value();
            const Evaluation solved = plain.solve(box.lower(), box.upper()).evaluation;
            Rig rig(built(mixed));
            Explorer explorer = explorer_of(rig);
            const Evaluation evaluation = evaluated(rig, explorer, node);
            EXPECT_EQ(evaluation.outcome, solved.outcome);
            EXPECT_EQ(evaluation.proved, solved.proved);
            EXPECT_TRUE(identical(evaluation.bound, solved.bound));
        }
    }
}

TEST(CandidateTest, Repeated)
{
    for (const Mixed &mixed : {edge(), fractional()})
    {
        Rig first(built(mixed));
        Explorer one = explorer_of(first);
        const biyos::tree::Result once = searched(first, one);
        Rig second(built(mixed));
        Explorer other = explorer_of(second);
        const biyos::tree::Result twice = searched(second, other);
        ASSERT_TRUE(once.tree.incumbent);
        ASSERT_TRUE(twice.tree.incumbent);
        EXPECT_EQ(once.tree.nodes, twice.tree.nodes);
        EXPECT_TRUE(identical(once.tree.incumbent->objective, twice.tree.incumbent->objective));
        EXPECT_TRUE(std::ranges::equal(one.incumbent(), other.incumbent(), identical));
    }
}
