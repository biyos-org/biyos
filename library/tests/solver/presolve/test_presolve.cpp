#include "conflicts.hpp"
#include "core/env/env.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "lines.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "solver/bricks.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <map>
#include <numeric>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

using biyos::Checking;
using biyos::Claim;
using biyos::Complement;
using biyos::Constraint;
using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Family;
using biyos::identical;
using biyos::Index;
using biyos::kEpsilon;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::Objective;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::ResultStatus;
using biyos::Session;
using biyos::TerminationStatus;
using biyos::Tolerances;
using biyos::solver::Result;
using biyos::test::column;
using biyos::test::continuous;
using biyos::test::crossed_sides;
using biyos::test::Line;
using biyos::test::model_of;
using biyos::test::parallel;
using biyos::test::past_bound;
using biyos::test::pinned_empty;
using biyos::test::pinned_singleton;
using biyos::test::row;
using biyos::test::term;
using biyos::test::two_singletons;

using Reals = std::vector<Real>;
using Texts = std::vector<std::string>;

constexpr Real kNear = 1e-6;
constexpr Index kPinned = 1;
constexpr Real kFeastol = 1e-6;
constexpr Real kCoarse = 1e-3;
constexpr Real kTight = 1e-9;
constexpr Real kFar = 1e8;
constexpr std::string_view kConflict =
    "presolve: constraint 1 cannot be met after presolve, so the solve runs without presolve";
constexpr std::string_view kNamedConflict =
    "presolve: constraint 'cap' cannot be met after presolve, so the solve runs without presolve";
constexpr std::string_view kMergeConflict =
    "presolve: constraint 0 and constraint 'cap' cannot both be met after presolve, so the solve "
    "runs without presolve";
constexpr std::string_view kBoundConflict =
    "presolve: constraint 1 and the upper bound of variable 1 cannot both be met after presolve, "
    "so the solve runs without presolve";
constexpr std::string_view kDropped = ", so the solve runs without presolve";
constexpr std::string_view kInfeasible = ", so the model is infeasible";
constexpr std::string_view kProved =
    "presolve: constraint 2 cannot be met, so the model is infeasible";
constexpr std::string_view kNamedProved =
    "presolve: constraint 'cap' cannot be met, so the model is infeasible";
constexpr std::string_view kProvedBound =
    "presolve: constraint 'cap' and the upper bound of variable 'y' cannot both be met, "
    "so the model is infeasible";
constexpr std::string_view kProvedLower =
    "presolve: constraint 0 and the lower bound of variable 1 cannot both be met, "
    "so the model is infeasible";
constexpr std::string_view kProvedRows =
    "presolve: constraint 1 and constraint 0 cannot both be met, so the model is infeasible";
constexpr std::string_view kProvedSides =
    "presolve: constraint 0 cannot be met, so the model is infeasible";
constexpr std::string_view kSummary =
    "presolve: free: removed 0, tightened 0, pinned 0, booked 0, batches 2; "
    "fixed: removed 0, tightened 0, pinned 0, booked 1, batches 1; "
    "empty: removed 1, tightened 0, pinned 0, booked 0, batches 1; "
    "singleton: removed 0, tightened 0, pinned 0, booked 0, batches 1; "
    "duplicate: removed 0, tightened 0, pinned 0, booked 0, batches 1";
constexpr std::string_view kCapped =
    "presolve: free: removed 0, tightened 0, pinned 0, booked 0, batches 2; "
    "fixed: removed 0, tightened 0, pinned 0, booked 0, batches 2; "
    "empty: removed 0, tightened 0, pinned 0, booked 0, batches 2; "
    "singleton: removed 1, tightened 1, pinned 0, booked 0, batches 1; "
    "duplicate: removed 0, tightened 0, pinned 0, booked 0, batches 1";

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

Model complemented(Model model)
{
    model.add_complements(
        std::array{Complement{.function = 2, .lower = 0.0, .upper = kInfinity, .multiplier = 1}});
    return model;
}

Model maximised(Model model)
{
    Objective objective = model.objective(0);
    objective.sense = ObjectiveSense::Maximize;
    model.set_objectives(std::array<Index, 1>{0}, std::array{objective});
    return model;
}

Model objective_on(Model model)
{
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model below_bound()
{
    const std::array columns{column(1.0, 1.0), column(0.0, 1.0)};
    const std::array lines{row({term(0, 1.0), term(1, 1.0)}, -kInfinity, -1.0)};
    return objective_on(model_of(columns, lines));
}

Model fixed_cap(Real upper)
{
    const std::array columns{column(1.0, 1.0)};
    const std::array lines{row({term(0, 1.0)}, -kInfinity, upper)};
    return objective_on(model_of(columns, lines));
}

Model named(Model model, Family family, Index index, std::string_view name)
{
    const std::array<Index, 1> indices{index};
    const std::array<std::string_view, 1> names{name};
    model.set_names(family, indices, names);
    return model;
}

Model unpinned()
{
    Model model = reducible();
    const std::array<Index, 1> pinned{kPinned};
    model.set_variables(pinned, std::array{continuous(0.0, 3.0)});
    return model;
}

Texts fields_of(const Event &event)
{
    Texts fields;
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

struct Linear
{
    std::vector<biyos::Variable> columns;
    std::vector<Line> lines;
    Reals costs;
    Reals squares;
};

Model linear_model(const Linear &linear)
{
    Model model = model_of(linear.columns, linear.lines);
    std::vector<biyos::LinearTerm> terms;
    std::vector<biyos::QuadraticTerm> squares;
    for (std::size_t j = 0; j < linear.costs.size(); ++j)
    {
        terms.push_back({.variable = biyos::to_index(j), .coefficient = linear.costs[j]});
    }
    for (std::size_t j = 0; j < linear.squares.size(); ++j)
    {
        const Index column = biyos::to_index(j);
        squares.push_back({.row = column, .column = column, .coefficient = linear.squares[j]});
    }
    const auto objective = biyos::to_index(linear.lines.size());
    const std::array<Index, 1> functions{objective};
    const std::array<Offset, 2> spans{0, biyos::to_offset(terms.size())};
    const std::array<Offset, 2> quadratic{0, biyos::to_offset(squares.size())};
    model.add_functions(std::array{0.0}, spans, std::move(terms));
    model.add_quadratic_terms(functions, quadratic, std::move(squares));
    biyos::test::add_objective(model, objective, ObjectiveSense::Minimize);
    return model;
}

Line lone_line(Real coefficient, Real lower, Real upper)
{
    return {.constant = 0.0,
            .terms = {{.variable = 0, .coefficient = coefficient}},
            .lower = lower,
            .upper = upper};
}

Line scaled_pair(Real scale, Real lower, Real upper)
{
    return {.constant = 0.0,
            .terms = {{.variable = 0, .coefficient = scale}, {.variable = 1, .coefficient = scale}},
            .lower = lower,
            .upper = upper};
}

Line pair_line(Real lower, Real upper)
{
    return scaled_pair(1.0, lower, upper);
}

Linear boxed_pin()
{
    return {.columns = {continuous(0.0, 10.0), continuous(0.0, 10.0)},
            .lines = {lone_line(1000.0, -kInfinity, -9e-4), pair_line(1.0, kInfinity)},
            .costs = {1.0, 1.0},
            .squares = {}};
}

Linear ray_pin()
{
    return {.columns = {continuous(0.0, kInfinity)},
            .lines = {lone_line(10.0, -kInfinity, -5e-6)},
            .costs = {1.0},
            .squares = {}};
}

Linear chained_pin()
{
    return {.columns = {continuous(0.0, 5.0), continuous(1.0, 1.0)},
            .lines = {pair_line(2.0, kInfinity), lone_line(1.0, -kInfinity, 1.0 - 3.5 * kFeastol)},
            .costs = {1.0, 0.0},
            .squares = {}};
}

Linear capped_pin(Real k)
{
    return {.columns = {continuous(0.0, 10.0)},
            .lines = {lone_line(1.0, -kInfinity, 1.0),
                      lone_line(2.0, 2.0 + 2.0 * k * kFeastol, kInfinity)},
            .costs = {-1.0},
            .squares = {}};
}

Linear ordered(bool scaled_first)
{
    const Line scaled = lone_line(1e-6, 5.1e-6, kInfinity);
    const Line capped = lone_line(1.0, -kInfinity, 4.9);
    std::vector<Line> lines{scaled, capped};
    if (!scaled_first)
    {
        std::swap(lines[0], lines[1]);
    }
    return {.columns = {continuous(5.0, 10.0)}, .lines = lines, .costs = {1.0}, .squares = {}};
}

Model at_tolerances(const Linear &linear, const Reals &absolute)
{
    Model model = linear_model(linear);
    for (std::size_t i = 0; i < absolute.size(); ++i)
    {
        const std::array<Index, 1> row{biyos::to_index(i)};
        model.set_tolerances(Family::Constraint, row, std::array{absolute[i]}, std::array{0.0});
    }
    return model;
}

Linear twice_capped()
{
    return {.columns = {continuous(0.0, 10.0)},
            .lines = {lone_line(1.0, -kInfinity, 1.0 + 0.2 * kCoarse),
                      lone_line(1.0, -kInfinity, 1.0),
                      lone_line(1.0, 1.0 + 0.5 * kCoarse, kInfinity)},
            .costs = {-1.0},
            .squares = {}};
}

Linear fixed_pair()
{
    return {.columns = {continuous(0.0, 10.0)},
            .lines = {lone_line(1.0, 5.0, 5.0), lone_line(10.0, 50.00012, 50.00012)},
            .costs = {},
            .squares = {1.0}};
}

Linear contested()
{
    return {.columns = {continuous(0.0, 1.0), continuous(kFar, kFar)},
            .lines = {pair_line(-kInfinity, std::nextafter(kFar, kInfinity)),
                      lone_line(1.0, 1e-8, 1e-8)},
            .costs = {1.0, 0.0},
            .squares = {}};
}

Linear refused_pin()
{
    return {.columns = {continuous(0.0, 10.0), continuous(1.0, 10.0)},
            .lines = {lone_line(1.0, 1.0, 1.0),
                      Line{.constant = 0.0,
                           .terms = {{.variable = 0, .coefficient = 1e4},
                                     {.variable = 1, .coefficient = -1.0}},
                           .lower = 1e4 - 1.0 + 10.0 * kFeastol,
                           .upper = kInfinity}},
            .costs = {0.0, 1.0},
            .squares = {}};
}

Linear narrowed_box()
{
    return {.columns = {continuous(0.0, 10.0), continuous(0.0, 10.0)},
            .lines = {lone_line(1.0, -kInfinity, 10.0),
                      Line{.constant = 0.0,
                           .terms = {{.variable = 1, .coefficient = 1.0}},
                           .lower = -kInfinity,
                           .upper = 10.0},
                      pair_line(-kInfinity, -0.01 * kCoarse)},
            .costs = {1.0, 1.0},
            .squares = {}};
}

Linear replaced()
{
    return {.columns = {continuous(0.0, 10.0)},
            .lines = {lone_line(1.0, -kInfinity, 2.0),
                      lone_line(1.0, -kInfinity, 1.0),
                      lone_line(2.0, 2.0 + 1.8 * kFeastol, kInfinity)},
            .costs = {-1.0},
            .squares = {}};
}

Real activity_of(const Line &line, const Reals &x)
{
    Real activity = line.constant;
    for (const biyos::LinearTerm &term : line.terms)
    {
        activity += term.coefficient * x[static_cast<std::size_t>(term.variable)];
    }
    return activity;
}

bool solved(TerminationStatus termination)
{
    return termination == TerminationStatus::Optimal ||
           termination == TerminationStatus::LocallySolved;
}

Model doubled(Real lower)
{
    Model model = reducible();
    model.add_functions(std::array{0.0},
                        std::array<Offset, 2>{0, 3},
                        {{.variable = 0, .coefficient = 2.0},
                         {.variable = 1, .coefficient = 2.0},
                         {.variable = 2, .coefficient = 2.0}});
    model.add_constraints(
        std::array{Constraint{.function = 4, .lower = lower, .upper = kInfinity}});
    return model;
}

Real combined(const Result &result)
{
    return result.point.rows[1] + 2.0 * result.point.rows[2];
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
        env.options().set_bool(Option::PropTighten, false);
        env.events().add_hook(EventKind::Span, EventLevel::Info, keep_span());
        env.events().add_hook(EventKind::Message, EventLevel::Info, keep_message());
        env.events().add_hook(EventKind::Message, EventLevel::Warning, keep_dropped());
    }

    biyos::Hook keep_span()
    {
        return [this](const Event &event) { spans.insert(event.module + "/" + event.text); };
    }

    biyos::Hook keep_message()
    {
        return [this](const Event &event) { keep(event); };
    }

    void keep(const Event &event)
    {
        const std::string text = event.module + ": " + event.text;
        messages.insert(text);
        fields[text] = fields_of(event);
    }

    biyos::Hook keep_dropped()
    {
        return [this](const Event &event)
        {
            if (event.text.ends_with(kDropped))
            {
                warned = fields_of(event);
            }
        };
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

    void expect_within(Real value, Real lower, Real upper, biyos::Band own) const
    {
        const Tolerances tolerances{Lookup(env.options())};
        if (lower > -kInfinity)
        {
            EXPECT_LE(lower - value, tolerances.allowance(lower, own)) << value;
        }
        if (upper < kInfinity)
        {
            EXPECT_LE(value - upper, tolerances.allowance(upper, own)) << value;
        }
    }

    void expect_holds(const Model &model, std::span<const Line> lines, const Result &result) const
    {
        if (result.primal != ResultStatus::Feasible)
        {
            return;
        }
        for (Index j = 0; j < model.n_variables(); ++j)
        {
            const biyos::Variable &column = model.variable(j);
            const Real value = result.point.x[static_cast<std::size_t>(j)];
            const biyos::Band own = biyos::band_of(model.tolerance_of(Family::Variable, j));
            expect_within(value, column.lower, column.upper, own);
        }
        for (Index i = 0; i < biyos::to_index(lines.size()); ++i)
        {
            const Line &line = lines[static_cast<std::size_t>(i)];
            const Real activity = activity_of(line, result.point.x);
            const biyos::Band own = biyos::band_of(model.tolerance_of(Family::Constraint, i));
            expect_within(activity, line.lower, line.upper, own);
        }
    }

    Result expect_plain(const Model &model, std::span<const Line> lines)
    {
        const Result reduced = solve(model);
        const Result plain = solve_plain(model);
        EXPECT_EQ(reduced.termination, plain.termination);
        expect_holds(model, lines, reduced);
        return reduced;
    }

    void loosen()
    {
        env.options().set_double(Option::FeasAbs, kFeastol);
        env.options().set_double(Option::FeasRel, kFeastol);
    }

    Real margin()
    {
        const Lookup lookup =
            Lookup(env.options()).filled(biyos::stopping::fills_of(biyos::Stopping::Gap));
        const Tolerances tolerances(lookup);
        const Real chained = tolerances.allowance(1.0, {});
        const Real rounding = 2.0 * kEpsilon;
        return 2.0 * chained + rounding;
    }

    bool refuted() const
    {
        const auto ends = [](const std::string &message) { return message.ends_with(kInfeasible); };
        return std::ranges::any_of(messages, ends);
    }

    void expect_refuted(const Model &model, std::string_view text, const Texts &expected)
    {
        const Result reduced = solve(model);
        EXPECT_TRUE(messages.contains(std::string(text)));
        EXPECT_EQ(fields[std::string(text)], expected);
        EXPECT_EQ(reduced.termination, TerminationStatus::Infeasible);
        EXPECT_EQ(solve_plain(model).primal, ResultStatus::Infeasible);
    }

    void expect_edge(Real edge, Real outside, Real inside)
    {
        EXPECT_GT(outside, edge);
        EXPECT_LT(inside, edge);
        const Result proved = solve(fixed_cap(1.0 - outside));
        EXPECT_TRUE(refuted());
        EXPECT_EQ(proved.termination, TerminationStatus::Infeasible);
        EXPECT_EQ(solve_plain(fixed_cap(1.0 - outside)).primal, ResultStatus::Infeasible);
        messages.clear();
        const Result kept = solve(fixed_cap(1.0 - inside));
        EXPECT_FALSE(refuted());
        const Result plain = solve_plain(fixed_cap(1.0 - inside));
        EXPECT_EQ(kept.termination, plain.termination);
        EXPECT_EQ(kept.claim, plain.claim);
    }

    Env env;
    std::set<std::string> spans;
    std::set<std::string> messages;
    std::map<std::string, Texts> fields;
    Texts warned;
};

Linear merged(Real cost, const Line &first, const Line &second)
{
    return {.columns = {continuous(-1.0, 1.0), continuous(-1.0, 1.0)},
            .lines = {first, second},
            .costs = {cost, cost},
            .squares = {}};
}

Linear overlapping()
{
    Line shifted = pair_line(2.0001, kInfinity);
    shifted.terms.push_back({.variable = 2, .coefficient = 1.0});
    return {.columns = {continuous(-5.0, 5.0), continuous(-5.0, 5.0), continuous(1.0, 1.0)},
            .lines = {pair_line(-kInfinity, 1.0), shifted},
            .costs = {1.0},
            .squares = {}};
}

Real sum_of(const Result &result)
{
    return result.point.x[0] + result.point.x[1];
}

}

TEST_F(PresolveTest, Spans)
{
    solve(reducible());
    EXPECT_TRUE(spans.contains("presolve/reduce"));
    EXPECT_TRUE(spans.contains("presolve/postsolve"));
    EXPECT_TRUE(spans.contains("presolve/free"));
    EXPECT_TRUE(spans.contains("presolve/fixed"));
    EXPECT_TRUE(spans.contains("presolve/empty"));
    EXPECT_TRUE(spans.contains("presolve/singleton"));
    EXPECT_TRUE(spans.contains("presolve/duplicate"));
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
    EXPECT_EQ(reduced.termination, TerminationStatus::Optimal);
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
    EXPECT_EQ(cold.termination, TerminationStatus::Optimal);
    expect_near(cold.point.x, {7.0 / 6.0, 13.0 / 6.0, 13.0 / 6.0}, "x");
    expect_same(warm, cold);
}

TEST_F(PresolveTest, Conflict)
{
    const Model model = objective_on(pinned_empty());
    const Result reduced = solve(model);
    EXPECT_TRUE(messages.contains(std::string(kConflict)));
    EXPECT_EQ(warned, (Texts{"family=constraint", "index=1"}));
    const Result plain = solve_plain(model);
    EXPECT_EQ(reduced.termination, plain.termination);
    expect_identical(reduced.point.x, plain.point.x, "x");
    expect_identical(reduced.point.rows, plain.point.rows, "row");
    expect_identical(reduced.point.bounds, plain.point.bounds, "bound");
}

TEST_F(PresolveTest, NamedConflict)
{
    solve(named(objective_on(pinned_empty()), Family::Constraint, 1, "cap"));
    EXPECT_TRUE(messages.contains(std::string(kNamedConflict)));
}

TEST_F(PresolveTest, MergeConflict)
{
    const Linear linear = merged(1.0, pair_line(-kInfinity, 0.0), scaled_pair(2.0, 4.0, kInfinity));
    solve(named(linear_model(linear), Family::Constraint, 1, "cap"));
    EXPECT_TRUE(messages.contains(std::string(kMergeConflict)));
    EXPECT_EQ(warned, (Texts{"family=constraint", "index=0", "other=1"}));
}

TEST_F(PresolveTest, Proved)
{
    const Result reduced = solve(conflicting());
    EXPECT_TRUE(messages.contains(std::string(kProved)));
    EXPECT_EQ(fields[std::string(kProved)], (Texts{"family=constraint", "index=2"}));
    EXPECT_TRUE(warned.empty());
    EXPECT_EQ(reduced.termination, TerminationStatus::Infeasible);
    EXPECT_EQ(reduced.primal, ResultStatus::Infeasible);
    EXPECT_EQ(reduced.dual, ResultStatus::Unknown);
    EXPECT_EQ(reduced.claim, Claim::Global);
    EXPECT_EQ(reduced.report.status, TerminationStatus::Infeasible);
    EXPECT_EQ(reduced.report.claim, Claim::Global);
    EXPECT_TRUE(reduced.report.checks.empty());
    EXPECT_TRUE(identical(reduced.bound, kInfinity));
    expect_identical(reduced.point.x, {0.0, 1.0, 0.0}, "x");
    expect_identical(reduced.point.rows, {0.0, 0.0, 0.0}, "row");
    expect_identical(reduced.point.bounds, {0.0, 0.0, 0.0}, "bound");
    EXPECT_NEAR(reduced.objective, 6.0, kNear);
    EXPECT_FALSE(spans.contains("ipm/form"));
    EXPECT_EQ(solve_plain(conflicting()).primal, ResultStatus::Infeasible);
}

TEST_F(PresolveTest, ProvedMaximum)
{
    const Result reduced = solve(maximised(conflicting()));
    EXPECT_TRUE(messages.contains(std::string(kProved)));
    EXPECT_EQ(reduced.termination, TerminationStatus::Infeasible);
    EXPECT_NEAR(reduced.objective, 6.0, kNear);
    EXPECT_TRUE(identical(reduced.bound, -kInfinity));
}

TEST_F(PresolveTest, ProvedComplement)
{
    const Result reduced = solve(complemented(conflicting()));
    EXPECT_TRUE(messages.contains(std::string(kProved)));
    EXPECT_EQ(reduced.termination, TerminationStatus::Infeasible);
    expect_identical(reduced.point.x, {0.0, 1.0, 0.0}, "x");
    expect_identical(reduced.point.rows, {0.0, 0.0, 0.0}, "row");
    expect_identical(reduced.point.bounds, {0.0, 0.0, 0.0}, "bound");
}

TEST_F(PresolveTest, ProvedAgain)
{
    Session session(env);
    session.change() = conflicting();
    const Result first = biyos::solver::solve(session);
    EXPECT_TRUE(messages.contains(std::string(kProved)));
    messages.clear();
    const Result second = biyos::solver::solve(session);
    EXPECT_TRUE(messages.contains(std::string(kProved)));
    EXPECT_EQ(second.termination, first.termination);
    EXPECT_EQ(second.claim, first.claim);
    expect_identical(second.point.x, first.point.x, "x");

    messages.clear();
    const Constraint met{.function = 3, .lower = -kInfinity, .upper = 1.5};
    session.change().set_constraints(std::array<Index, 1>{2}, std::array{met});
    const Result changed = biyos::solver::solve(session);
    EXPECT_FALSE(refuted());
    EXPECT_EQ(changed.primal, ResultStatus::Feasible);
    EXPECT_NEAR(changed.objective, solve_plain(reducible()).objective, kNear);
}

TEST_F(PresolveTest, NamedProved)
{
    solve(named(conflicting(), Family::Constraint, 2, "cap"));
    EXPECT_TRUE(messages.contains(std::string(kNamedProved)));
}

TEST_F(PresolveTest, ProvedBound)
{
    const Model capped = named(objective_on(past_bound()), Family::Constraint, 0, "cap");
    const Texts expected{"family=constraint", "index=0", "variable=0", "bound=upper"};
    expect_refuted(named(capped, Family::Variable, 0, "y"), kProvedBound, expected);
}

TEST_F(PresolveTest, ProvedLower)
{
    const Texts expected{"family=constraint", "index=0", "variable=1", "bound=lower"};
    expect_refuted(below_bound(), kProvedLower, expected);
}

TEST_F(PresolveTest, ProvedRows)
{
    const Texts expected{"family=constraint", "index=1", "other=0", "variable=0"};
    expect_refuted(objective_on(two_singletons()), kProvedRows, expected);
}

TEST_F(PresolveTest, ProvedSides)
{
    const Result reduced = solve(objective_on(crossed_sides()));
    EXPECT_TRUE(messages.contains(std::string(kProvedSides)));
    EXPECT_EQ(fields[std::string(kProvedSides)],
              (Texts{"family=constraint", "index=0", "variable=0"}));
    EXPECT_EQ(reduced.termination, TerminationStatus::Infeasible);
}

TEST_F(PresolveTest, Unproved)
{
    for (const Model &model :
         {objective_on(pinned_empty()), objective_on(pinned_singleton()), objective_on(parallel())})
    {
        warned.clear();
        const Result reduced = solve(model);
        EXPECT_FALSE(warned.empty());
        const Result plain = solve_plain(model);
        EXPECT_EQ(reduced.termination, plain.termination);
        EXPECT_EQ(reduced.claim, plain.claim);
        expect_identical(reduced.point.x, plain.point.x, "x");
        expect_identical(reduced.point.rows, plain.point.rows, "row");
    }
}

TEST_F(PresolveTest, UnprovedBound)
{
    solve(objective_on(pinned_singleton()));
    EXPECT_TRUE(messages.contains(std::string(kBoundConflict)));
    EXPECT_EQ(warned, (Texts{"family=constraint", "index=1", "variable=1", "bound=upper"}));
}

TEST_F(PresolveTest, EdgeDefault)
{
    const Real edge = margin();
    expect_edge(edge, edge * (1.0 + 1e-6), edge * (1.0 - 1e-6));
}

TEST_F(PresolveTest, EdgeExact)
{
    env.options().set_double(Option::FeasAbs, 0.0);
    env.options().set_double(Option::FeasRel, 0.0);
    expect_edge(margin(), 0x1p-50, 0x1p-52);
}

TEST_F(PresolveTest, Checked)
{
    env.options().set_int(Option::Checking, static_cast<int>(Checking::Full));
    const Result reduced = solve(reducible());
    EXPECT_EQ(reduced.termination, TerminationStatus::Optimal);
    expect_same(reduced, solve_plain(reducible()));
}

TEST_F(PresolveTest, Capped)
{
    const Result reduced = solve(capped(1.5));
    EXPECT_TRUE(messages.contains(std::string(kCapped)));
    EXPECT_EQ(reduced.termination, TerminationStatus::Optimal);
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
    EXPECT_EQ(cold.termination, TerminationStatus::Optimal);
    expect_near(cold.point.x, {7.0 / 6.0, 13.0 / 6.0, 13.0 / 6.0}, "x");
    expect_same(warm, cold);
}

TEST_F(PresolveTest, UlpPast)
{
    const Real above = std::nextafter(1.0, 2.0);
    const Result reduced = solve(singled(above, above));
    EXPECT_EQ(reduced.termination, TerminationStatus::Optimal);
    EXPECT_TRUE(identical(reduced.point.x[1], 1.0));
}

TEST_F(PresolveTest, UlpBox)
{
    const Real below = std::nextafter(1.0, 0.0);
    const Result reduced = solve(singled(below, kInfinity));
    EXPECT_EQ(reduced.termination, TerminationStatus::Optimal);
    EXPECT_TRUE(identical(reduced.point.x[1], 1.0));
}

TEST_F(PresolveTest, CheckedCapped)
{
    env.options().set_int(Option::Checking, static_cast<int>(Checking::Full));
    const Result reduced = solve(capped(1.5));
    EXPECT_EQ(reduced.termination, TerminationStatus::Optimal);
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
    loosen();
    for (const Real k : {1.5, 1.9})
    {
        const Linear linear = capped_pin(k);
        const Model model = linear_model(linear);
        const Result reduced = solve(model);
        EXPECT_TRUE(solved(reduced.termination)) << k;
        expect_holds(model, linear.lines, reduced);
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
    EXPECT_EQ(reduced.termination, TerminationStatus::Optimal);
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

TEST_F(PresolveTest, PinOutsideBox)
{
    loosen();
    const Linear linear = boxed_pin();
    expect_plain(linear_model(linear), linear.lines);
}

TEST_F(PresolveTest, PinOnRay)
{
    loosen();
    const Linear linear = ray_pin();
    expect_plain(linear_model(linear), linear.lines);
}

TEST_F(PresolveTest, PinPastEdge)
{
    loosen();
    const Linear linear = chained_pin();
    expect_plain(linear_model(linear), linear.lines);
    EXPECT_EQ(warned, (Texts{"family=constraint", "index=1", "other=0", "variable=0"}));
}

TEST_F(PresolveTest, RowOrder)
{
    loosen();
    const Linear scaled = ordered(true);
    const Linear capped = ordered(false);
    const Result first = expect_plain(linear_model(scaled), scaled.lines);
    const Result second = expect_plain(linear_model(capped), capped.lines);
    EXPECT_EQ(first.termination, second.termination);
}

TEST_F(PresolveTest, TightFirst)
{
    const Linear linear = twice_capped();
    expect_plain(at_tolerances(linear, {kTight, kCoarse, kTight}), linear.lines);
    EXPECT_EQ(warned, (Texts{"family=constraint", "index=2", "other=1", "variable=0"}));
}

TEST_F(PresolveTest, FixedPair)
{
    loosen();
    const Linear linear = fixed_pair();
    const Result reduced = expect_plain(at_tolerances(linear, {0.03}), linear.lines);
    EXPECT_TRUE(solved(reduced.termination));
}

TEST_F(PresolveTest, Contested)
{
    const Linear linear = contested();
    const Result reduced = expect_plain(at_tolerances(linear, {1.0, 0.0}), linear.lines);
    EXPECT_TRUE(solved(reduced.termination));
    EXPECT_EQ(warned, (Texts{"family=constraint", "index=1"}));
}

TEST_F(PresolveTest, RefusedPin)
{
    const Linear linear = refused_pin();
    const Result reduced = expect_plain(at_tolerances(linear, {kFeastol, 1e-12}), linear.lines);
    EXPECT_TRUE(solved(reduced.termination));
    EXPECT_EQ(warned, (Texts{"family=constraint", "index=1"}));
}

TEST_F(PresolveTest, NarrowedBox)
{
    env.options().set_double(Option::FeasAbs, kCoarse);
    const Linear linear = narrowed_box();
    const Result reduced =
        expect_plain(at_tolerances(linear, {kTight, kTight, kTight}), linear.lines);
    EXPECT_TRUE(solved(reduced.termination));
    EXPECT_EQ(warned, (Texts{"family=constraint", "index=2"}));
}

TEST_F(PresolveTest, CheckedReplaced)
{
    loosen();
    env.options().set_int(Option::Checking, static_cast<int>(Checking::Full));
    const Linear linear = replaced();
    const Model model = linear_model(linear);
    const Result reduced = solve(model);
    EXPECT_TRUE(solved(reduced.termination));
    EXPECT_TRUE(solved(solve_plain(model).termination));
    expect_holds(model, linear.lines, reduced);
}

TEST_F(PresolveTest, Doubled)
{
    const Result reduced = solve(doubled(12.0));
    const Result plain = solve_plain(doubled(12.0));
    EXPECT_TRUE(solved(reduced.termination));
    EXPECT_EQ(reduced.termination, plain.termination);
    expect_near(reduced.point.x, plain.point.x, "x");
    expect_near(reduced.point.bounds, plain.point.bounds, "bound");
    EXPECT_NEAR(reduced.objective, plain.objective, kNear);
    EXPECT_NEAR(combined(reduced), combined(plain), kNear);
    EXPECT_TRUE(identical(reduced.point.rows[1], 0.0));
}

TEST_F(PresolveTest, MergedScaled)
{
    const Linear linear =
        merged(-1000.0, pair_line(-kInfinity, 0.0), scaled_pair(1000.0, -kInfinity, 0.0));
    const Result reduced = solve(linear_model(linear));
    EXPECT_TRUE(solved(reduced.termination));
    EXPECT_NEAR(sum_of(reduced), 0.0, kNear);
}

TEST_F(PresolveTest, MergedTight)
{
    const Linear linear = merged(-1.0, pair_line(-kInfinity, 1.0), pair_line(-kInfinity, 1.0));
    const Result reduced = solve(at_tolerances(linear, {kCoarse, kTight}));
    EXPECT_TRUE(solved(reduced.termination));
    EXPECT_LE(sum_of(reduced), 1.0 + kTight);
}

TEST_F(PresolveTest, MergedGap)
{
    env.options().set_double(Option::FeasAbs, kCoarse);
    env.options().set_double(Option::FeasRel, kCoarse);
    const Linear linear =
        merged(1.0, pair_line(0.0, 1.5), scaled_pair(kCoarse, kCoarse, kInfinity));
    const Result reduced = solve(linear_model(linear));
    EXPECT_TRUE(solved(reduced.termination));
    EXPECT_NEAR(sum_of(reduced), 1.0, kCoarse);
}

TEST_F(PresolveTest, CheckedDoubled)
{
    env.options().set_int(Option::Checking, static_cast<int>(Checking::Full));
    const Result reduced = solve(doubled(12.0));
    EXPECT_TRUE(solved(reduced.termination));
    expect_near(reduced.point.x, solve_plain(doubled(12.0)).point.x, "x");
}

TEST_F(PresolveTest, RefusedMerge)
{
    env.options().set_int(Option::Checking, static_cast<int>(Checking::Full));
    Model model = linear_model(overlapping());
    const std::array<Index, 1> fixed{2};
    model.set_tolerances(Family::Variable, fixed, std::array{kCoarse}, std::array{kCoarse});
    const Result reduced = solve(model);
    EXPECT_TRUE(warned.empty());
    EXPECT_FALSE(solved(reduced.termination));
    EXPECT_EQ(reduced.termination, solve_plain(model).termination);
}
