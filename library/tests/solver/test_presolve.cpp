#include "core/env/env.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/options.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "solver/bricks.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using biyos::Checking;
using biyos::Constraint;
using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Family;
using biyos::identical;
using biyos::Index;
using biyos::kInfinity;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::Session;
using biyos::TerminationStatus;
using biyos::solver::Result;
using biyos::test::continuous;

using Reals = std::vector<Real>;

constexpr Real kNear = 1e-6;
constexpr Index kPinned = 1;
constexpr Real kFeastol = 1e-6;
constexpr Real kCoarse = 1e-3;
constexpr Real kTight = 1e-9;
constexpr std::string_view kConflict =
    "presolve: constraint 2 conflicts with its bounds, so the solve runs without presolve";
constexpr std::string_view kNamedConflict =
    "presolve: constraint 'cap' conflicts with its bounds, so the solve runs without presolve";
constexpr std::string_view kSummary =
    "presolve: fixed: removed 0, tightened 0, pinned 0, booked 1, batches 1; "
    "empty: removed 1, tightened 0, pinned 0, booked 0, batches 1; "
    "singleton: removed 0, tightened 0, pinned 0, booked 0, batches 1";
constexpr std::string_view kCapped =
    "presolve: fixed: removed 0, tightened 0, pinned 0, booked 0, batches 2; "
    "empty: removed 0, tightened 0, pinned 0, booked 0, batches 2; "
    "singleton: removed 1, tightened 1, pinned 0, booked 0, batches 1";

Model reducible()
{
    Model model;
    model.add_variables(
        std::array{continuous(-5.0, 5.0), continuous(1.0, 1.0), continuous(0.0, 10.0)});
    model.add_functions(std::array{9.0, 0.0, 0.0, 0.0},
                        std::array<Offset, 5>{0, 3, 4, 7, 8},
                        {{.variable = 0, .coefficient = -2.0},
                         {.variable = 1, .coefficient = -4.0},
                         {.variable = 2, .coefficient = -4.0},
                         {.variable = 1, .coefficient = 1.0},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 1.0},
                         {.variable = 2, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 1.0}});
    model.add_quadratic_terms(std::array<Index, 1>{0},
                              std::array<Offset, 2>{0, 3},
                              {{.row = 0, .column = 0, .coefficient = 1.0},
                               {.row = 1, .column = 1, .coefficient = 1.0},
                               {.row = 2, .column = 2, .coefficient = 1.0}});
    model.add_constraints(std::array{Constraint{.function = 1, .lower = -kInfinity, .upper = 3.0},
                                     Constraint{.function = 2, .lower = 5.5, .upper = kInfinity}});
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model conflicting()
{
    Model model = reducible();
    model.add_constraints(std::array{Constraint{.function = 3, .lower = -kInfinity, .upper = 0.5}});
    return model;
}

Model unpinned()
{
    Model model = reducible();
    const std::array<Index, 1> pinned{kPinned};
    model.set_variables(pinned, std::array{continuous(0.0, 3.0)});
    return model;
}

std::vector<std::string> fields_of(const Event &event)
{
    std::vector<std::string> fields;
    for (const biyos::Field &field : event.fields)
    {
        fields.push_back(field.name + "=" + field.value);
    }
    return fields;
}

Model singled(Real lower, Real upper)
{
    Model model = reducible();
    const std::array<Index, 1> pinned{kPinned};
    model.set_variables(pinned, std::array{continuous(0.0, 1.0)});
    const std::array<Index, 1> row{0};
    model.set_constraints(row,
                          std::array{Constraint{.function = 1, .lower = lower, .upper = upper}});
    return model;
}

Model capped(Real upper)
{
    Model model = reducible();
    const std::array<Index, 1> pinned{kPinned};
    model.set_variables(pinned, std::array{continuous(0.0, 10.0)});
    const std::array<Index, 1> row{0};
    model.set_constraints(
        row,
        std::array{Constraint{.function = 1, .lower = -kInfinity, .upper = upper}});
    return model;
}

Model meeting()
{
    Model model;
    model.add_variables(std::array{continuous(0.0, 1.0 - 3.5e-6), continuous(1.0, 1.0)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 1, 3},
                        {{.variable = 0, .coefficient = 1.0},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 1.0}});
    model.add_constraints(std::array{Constraint{.function = 1, .lower = 2.0, .upper = kInfinity}});
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

struct Lone
{
    biyos::Variable column;
    Real coefficient;
    Real lower;
    Real upper;
    Real cost;
};

Model lone_model(const Lone &lone)
{
    Model model;
    model.add_variables(std::array{lone.column});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 1, 2},
                        {{.variable = 0, .coefficient = lone.cost},
                         {.variable = 0, .coefficient = lone.coefficient}});
    const Constraint row{.function = 1, .lower = lone.lower, .upper = lone.upper};
    model.add_constraints(std::array{row});
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model narrowed()
{
    const Lone lone{.column = continuous(0.0, 1.0),
                    .coefficient = 1.0,
                    .lower = 0.0,
                    .upper = 1.0,
                    .cost = -1.0};
    Model model = lone_model(lone);
    const std::array<Index, 1> row{0};
    model.set_tolerances(Family::Constraint, row, std::array{kTight}, std::array{kTight});
    return model;
}

std::vector<Index> indices_of(const Reals &values)
{
    std::vector<Index> indices(values.size());
    std::iota(indices.begin(), indices.end(), Index{0});
    return indices;
}

Model started(Model model, const Result &result)
{
    const biyos::solver::Point &point = result.point;
    model.set_starts(Family::Variable, indices_of(point.x), point.x);
    model.set_multiplier_starts(Family::Constraint, indices_of(point.rows), point.rows);
    model.set_multiplier_starts(Family::Variable, indices_of(point.bounds), point.bounds);
    return model;
}

void expect_near(const Reals &found, const Reals &expected, const char *what)
{
    ASSERT_EQ(found.size(), expected.size()) << what;
    for (std::size_t i = 0; i < found.size(); ++i)
    {
        EXPECT_NEAR(found[i], expected[i], kNear) << what << " " << i;
    }
}

void expect_identical(const Reals &found, const Reals &expected, const char *what)
{
    ASSERT_EQ(found.size(), expected.size()) << what;
    for (std::size_t i = 0; i < found.size(); ++i)
    {
        EXPECT_TRUE(identical(found[i], expected[i])) << what << " " << i;
    }
}

void expect_same(const Result &found, const Result &expected)
{
    EXPECT_EQ(found.termination, expected.termination);
    expect_near(found.point.x, expected.point.x, "x");
    expect_near(found.point.rows, expected.point.rows, "row");
    expect_near(found.point.bounds, expected.point.bounds, "bound");
    EXPECT_NEAR(found.objective, expected.objective, kNear);
}

class PresolveTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.events().add_hook(EventKind::Span, EventLevel::Info, keep_span());
        env.events().add_hook(EventKind::Message, EventLevel::Info, keep_message());
        env.events().add_hook(EventKind::Message, EventLevel::Warning, keep_fields());
    }

    biyos::Hook keep_span()
    {
        return [this](const Event &event) { spans.insert(event.module + "/" + event.text); };
    }

    biyos::Hook keep_message()
    {
        return [this](const Event &event) { messages.insert(event.module + ": " + event.text); };
    }

    biyos::Hook keep_fields()
    {
        return [this](const Event &event) { warned = fields_of(event); };
    }

    Result solve(const Model &model)
    {
        Session session(env);
        session.change() = model;
        return biyos::solver::solve(session);
    }

    Result solve_plain(const Model &model)
    {
        env.options().set_bool(Option::Presolve, false);
        const Result result = solve(model);
        env.options().set_bool(Option::Presolve, true);
        return result;
    }

    Env env;
    std::set<std::string> spans;
    std::set<std::string> messages;
    std::vector<std::string> warned;
};

}

TEST_F(PresolveTest, Spans)
{
    solve(reducible());
    EXPECT_TRUE(spans.contains("presolve/reduce"));
    EXPECT_TRUE(spans.contains("presolve/postsolve"));
    EXPECT_TRUE(spans.contains("presolve/fixed"));
    EXPECT_TRUE(spans.contains("presolve/empty"));
    EXPECT_TRUE(spans.contains("presolve/singleton"));
}

TEST_F(PresolveTest, Summary)
{
    solve(reducible());
    EXPECT_TRUE(messages.contains(std::string(kSummary)));
}

TEST_F(PresolveTest, Off)
{
    solve_plain(reducible());
    EXPECT_FALSE(spans.contains("presolve/fixed"));
    EXPECT_FALSE(messages.contains(std::string(kSummary)));
}

TEST_F(PresolveTest, Same)
{
    const Result reduced = solve(reducible());
    EXPECT_EQ(reduced.termination, TerminationStatus::LocallySolved);
    expect_near(reduced.point.x, {1.75, 1.0, 2.75}, "x");
    expect_near(reduced.point.rows, {0.0, 1.5}, "row");
    expect_near(reduced.point.bounds, {0.0, -3.5, 0.0}, "bound");
    expect_same(reduced, solve_plain(reducible()));
}

TEST_F(PresolveTest, State)
{
    const Result first = solve(reducible());
    const Result warm = solve(started(unpinned(), first));
    const Result cold = solve(unpinned());
    EXPECT_EQ(cold.termination, TerminationStatus::LocallySolved);
    expect_near(cold.point.x, {7.0 / 6.0, 13.0 / 6.0, 13.0 / 6.0}, "x");
    expect_same(warm, cold);
}

TEST_F(PresolveTest, Conflict)
{
    const Result reduced = solve(conflicting());
    EXPECT_TRUE(messages.contains(std::string(kConflict)));
    EXPECT_EQ(warned, (std::vector<std::string>{"family=constraint", "index=2"}));
    const Result plain = solve_plain(conflicting());
    EXPECT_EQ(reduced.termination, plain.termination);
    expect_identical(reduced.point.x, plain.point.x, "x");
    expect_identical(reduced.point.rows, plain.point.rows, "row");
    expect_identical(reduced.point.bounds, plain.point.bounds, "bound");
}

TEST_F(PresolveTest, NamedConflict)
{
    Model model = conflicting();
    const std::array<Index, 1> rows{2};
    const std::array<std::string_view, 1> names{"cap"};
    model.set_names(Family::Constraint, rows, names);
    solve(model);
    EXPECT_TRUE(messages.contains(std::string(kNamedConflict)));
}

TEST_F(PresolveTest, Checked)
{
    env.options().set_int(Option::Checking, static_cast<int>(Checking::Full));
    const Result reduced = solve(reducible());
    EXPECT_EQ(reduced.termination, TerminationStatus::LocallySolved);
    expect_same(reduced, solve_plain(reducible()));
}

TEST_F(PresolveTest, Capped)
{
    const Result reduced = solve(capped(1.5));
    EXPECT_TRUE(messages.contains(std::string(kCapped)));
    EXPECT_EQ(reduced.termination, TerminationStatus::LocallySolved);
    expect_near(reduced.point.x, {1.5, 1.5, 2.5}, "x");
    expect_near(reduced.point.rows, {-2.0, 1.0}, "row");
    expect_near(reduced.point.bounds, {0.0, 0.0, 0.0}, "bound");
    expect_same(reduced, solve_plain(capped(1.5)));
}

TEST_F(PresolveTest, Moved)
{
    const Result first = solve(capped(1.5));
    const Result warm = solve(started(capped(3.0), first));
    const Result cold = solve(capped(3.0));
    EXPECT_EQ(cold.termination, TerminationStatus::LocallySolved);
    expect_near(cold.point.x, {7.0 / 6.0, 13.0 / 6.0, 13.0 / 6.0}, "x");
    expect_same(warm, cold);
}

TEST_F(PresolveTest, UlpPast)
{
    const Real above = std::nextafter(1.0, 2.0);
    const Result reduced = solve(singled(above, above));
    EXPECT_EQ(reduced.termination, TerminationStatus::LocallySolved);
    EXPECT_TRUE(identical(reduced.point.x[1], 1.0));
}

TEST_F(PresolveTest, UlpBox)
{
    const Real below = std::nextafter(1.0, 0.0);
    const Result reduced = solve(singled(below, kInfinity));
    EXPECT_EQ(reduced.termination, TerminationStatus::LocallySolved);
    EXPECT_TRUE(identical(reduced.point.x[1], 1.0));
}

TEST_F(PresolveTest, CheckedCapped)
{
    env.options().set_int(Option::Checking, static_cast<int>(Checking::Full));
    const Result reduced = solve(capped(1.5));
    EXPECT_EQ(reduced.termination, TerminationStatus::LocallySolved);
    expect_same(reduced, solve_plain(capped(1.5)));
}

TEST_F(PresolveTest, CheckedMeet)
{
    env.options().set_double(Option::FeasAbs, kFeastol);
    env.options().set_double(Option::FeasRel, kFeastol);
    env.options().set_int(Option::Checking, static_cast<int>(Checking::Full));
    EXPECT_NO_THROW(static_cast<void>(solve(meeting())));
}

TEST_F(PresolveTest, PinMeets)
{
    env.options().set_double(Option::FeasAbs, kFeastol);
    env.options().set_double(Option::FeasRel, kFeastol);
    for (const Real k : {1.5, 1.9})
    {
        const Lone lone{.column = continuous(0.0, 1.0),
                        .coefficient = 2.0,
                        .lower = 2.0 + 2.0 * k * kFeastol,
                        .upper = kInfinity,
                        .cost = -1.0};
        EXPECT_EQ(solve(lone_model(lone)).termination, TerminationStatus::LocallySolved) << k;
    }
}

TEST_F(PresolveTest, NearCap)
{
    const Lone lone{.column = continuous(-1.0, 0.0),
                    .coefficient = 1000.0,
                    .lower = -kInfinity,
                    .upper = 0.0,
                    .cost = -1000.0};
    const Result reduced = solve(lone_model(lone));
    EXPECT_EQ(reduced.termination, TerminationStatus::Optimal);
    EXPECT_NEAR(reduced.point.x[0], 0.0, kNear);
}

TEST_F(PresolveTest, SmallScaleGap)
{
    env.options().set_double(Option::FeasAbs, kCoarse);
    env.options().set_double(Option::FeasRel, kCoarse);
    const Lone lone{.column = continuous(0.0, 1.5),
                    .coefficient = kCoarse,
                    .lower = kCoarse,
                    .upper = kInfinity,
                    .cost = 1.0};
    const Result reduced = solve(lone_model(lone));
    EXPECT_EQ(reduced.termination, TerminationStatus::LocallySolved);
    EXPECT_NEAR(reduced.point.x[0], 1.0, kCoarse);
}

TEST_F(PresolveTest, CheckedNarrow)
{
    env.options().set_int(Option::Checking, static_cast<int>(Checking::Full));
    const Result reduced = solve(narrowed());
    EXPECT_EQ(reduced.termination, TerminationStatus::Optimal);
    EXPECT_LE(reduced.point.x[0], 1.0 + kTight);
}

TEST_F(PresolveTest, NarrowWarm)
{
    const Result first = solve(narrowed());
    const Result warm = solve(started(narrowed(), first));
    const Result cold = solve(narrowed());
    EXPECT_EQ(cold.termination, TerminationStatus::Optimal);
    expect_same(warm, cold);
}
