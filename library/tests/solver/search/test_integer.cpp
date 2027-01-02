#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/convergence/optgap.hpp"
#include "core/stopping/stopping.hpp"
#include "core/text/text.hpp"
#include "core/timing/clock.hpp"
#include "edges.hpp"
#include "mixed.hpp"
#include "model/expressions/callbacks.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "oracle.hpp"
#include "random.hpp"
#include "solver/bricks.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Fit;
using biyos::identical;
using biyos::Index;
using biyos::kInfinity;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Option;
using biyos::Real;
using biyos::Request;
using biyos::ResultStatus;
using biyos::TerminationStatus;
using biyos::solver::Result;
using biyos::test::bent;
using biyos::test::binary;
using biyos::test::bowl;
using biyos::test::built;
using biyos::test::continuous;
using biyos::test::integer;
using biyos::test::kSlide;
using biyos::test::Mixed;
using biyos::test::negated;
using biyos::test::sliding;
using biyos::test::stepped;

constexpr Real kNear = 1e-5;
constexpr Real kLimit = 60.0;
constexpr std::uint64_t kModels = 24;
constexpr Real kHalf = 4.0;
constexpr biyos::Offset kPoints = 512;
constexpr int kEarly = 5;
constexpr int kProved = 18;
constexpr int kFew = 500;
constexpr std::string_view kTraded =
    "a better point within the gap tolerance fails the convergence tests";

struct Known
{
    Mixed mixed;
    Real optimum;
};

struct Ending
{
    TerminationStatus status;
    Claim claim;
};

constexpr Ending kLocal{.status = TerminationStatus::LocallySolved, .claim = Claim::Local};
constexpr Ending kGlobal{.status = TerminationStatus::Optimal, .claim = Claim::Global};
constexpr Ending kInfeasible{.status = TerminationStatus::Infeasible, .claim = Claim::Global};
constexpr Ending kUnsearched{.status = TerminationStatus::NotSolved, .claim = Claim::None};
constexpr Ending kStuck{.status = TerminationStatus::LocallyInfeasible, .claim = Claim::Local};

Mixed::Row row(std::vector<Real> linear, Real lower, Real upper)
{
    return {.linear = std::move(linear), .squares = {}, .lower = lower, .upper = upper};
}

Mixed::Row hole(std::vector<Real> squares, Real lower)
{
    std::vector<Real> linear(squares.size());
    return {.linear = std::move(linear),
            .squares = std::move(squares),
            .lower = lower,
            .upper = kInfinity};
}

Mixed knapsack()
{
    return {.columns = {integer(0.0, 4.0), integer(0.0, 3.0)},
            .linear = {5.0, 4.0},
            .squares = {},
            .rows = {row({6.0, 4.0}, -kInfinity, 24.0), row({1.0, 2.0}, -kInfinity, 5.5)},
            .sense = ObjectiveSense::Maximize};
}

Mixed cover()
{
    return {.columns = {binary(), binary(), binary(), continuous(0.0, 2.0)},
            .linear = {3.0, 2.0, 2.5, 1.5},
            .squares = {},
            .rows = {row({1.0, 1.0, 1.0, 1.0}, 2.5, kInfinity)},
            .sense = ObjectiveSense::Minimize};
}

Mixed disc()
{
    const Mixed::Row inside{.linear = {0.0, 0.0},
                            .squares = {1.0, 1.0},
                            .lower = -kInfinity,
                            .upper = 6.0};
    return {.columns = {integer(0.0, 3.0), continuous(0.0, 3.0)},
            .linear = {1.0, 1.0},
            .squares = {},
            .rows = {inside},
            .sense = ObjectiveSense::Maximize};
}

Mixed split()
{
    return {.columns = {binary(), binary()},
            .linear = {1.0, 2.0},
            .squares = {},
            .rows = {row({1.0, 1.0}, 0.4, 0.6)},
            .sense = ObjectiveSense::Minimize};
}

Mixed bounded()
{
    Mixed mixed = bowl();
    mixed.rows.push_back(
        {.linear = {0.0, 0.0}, .squares = {1.0, 1.0}, .lower = -kInfinity, .upper = 30.0});
    return mixed;
}

Mixed distant()
{
    const Mixed::Row outside{.linear = {0.0, 0.0},
                             .squares = {1.0, 1.0},
                             .lower = 5.0,
                             .upper = kInfinity};
    return {.columns = {binary(), continuous(0.0, 1.0)},
            .linear = {1.0, 1.0},
            .squares = {},
            .rows = {outside},
            .sense = ObjectiveSense::Minimize};
}

Mixed hollow(Real curvature)
{
    const Mixed::Row outside{.linear = {0.0, -1.0},
                             .squares = {0.0, 1.0},
                             .lower = 0.5,
                             .upper = kInfinity};
    return {.columns = {binary(), continuous(0.0, 1.0)},
            .linear = {1.0, 1.0},
            .squares = {0.0, curvature},
            .rows = {outside},
            .sense = ObjectiveSense::Minimize};
}

Mixed curbed(Mixed::Row curb)
{
    return {
        .columns = {integer(0.0, 4.0), integer(0.0, 4.0), integer(0.0, 4.0), continuous(0.0, 3.0)},
        .linear = {-0.08, -0.26, -0.52, 1.0},
        .squares = {0.1, 0.1, 0.1, 0.0},
        .rows = {std::move(curb)},
        .sense = ObjectiveSense::Minimize};
}

Mixed halved(Mixed::Row curb)
{
    std::vector<biyos::Variable> columns(9, binary());
    columns.push_back(continuous(0.0, 3.0));
    return {.columns = std::move(columns),
            .linear = {-1.0, -1.0, -1.0, -1.0, -1.0, -1.0, -1.0, -1.0, -1.0, 0.0},
            .squares = {},
            .rows = {row({2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 0.0}, -kInfinity, 9.0),
                     std::move(curb)},
            .sense = ObjectiveSense::Minimize};
}

Mixed idle()
{
    return halved(hole({0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 1.0}, 1.0));
}

Mixed slanted(Real slope, Real upper)
{
    return {.columns = {integer(0.0, 10.0), continuous(0.0, 10.0)},
            .linear = {1.0, -1000.0},
            .squares = {},
            .rows = {row({slope, slope}, -kInfinity, upper)},
            .sense = ObjectiveSense::Maximize};
}

Mixed capped(Real slope, Real upper)
{
    return {.columns = {integer(0.0, 10.0)},
            .linear = {1.0},
            .squares = {},
            .rows = {row({slope}, -kInfinity, upper)},
            .sense = ObjectiveSense::Maximize};
}

std::vector<Known> crowded()
{
    const Mixed first{
        .columns = {integer(-1.0, 2.0), integer(-1.0, 3.0), integer(0.0, 3.0), integer(-1.0, 0.0)},
        .linear = {-500.0, -200.0, 0.0, -2.0},
        .squares = {},
        .rows = {row({2e7, -3e7, 3e7, -2e7}, -kInfinity, 0.0),
                 row({-3.0, -2.0, 3.0, -3.0}, -kInfinity, 7.000003),
                 row({0.001, -0.003, -0.002, 0.0}, -0.0060000503, -0.0060000503)},
        .sense = ObjectiveSense::Maximize};
    const Mixed second{.columns = {integer(0.0, 1.0), integer(1.0, 5.0), integer(0.0, 1.0)},
                       .linear = {500.0, 200.0, -2.0},
                       .squares = {},
                       .rows = {row({1e7, 2e7, 3e7}, 60000000.0000007, 60000000.0000007),
                                row({-0.003, -0.002, -0.001}, -kInfinity, -0.0059999988)},
                       .sense = ObjectiveSense::Maximize};
    return {{.mixed = first, .optimum = 302.0}, {.mixed = second, .optimum = 698.0}};
}

Mixed parallel()
{
    const std::vector<Real> equality{0.5, 0.5, 1.5, 0.5, 0.0};
    const std::vector<Real> scaled{0.829239821625173,
                                   0.829239821625173,
                                   2.4877194648755188,
                                   0.829239821625173,
                                   0.0};
    const std::vector<Real> floor{0.0, -1.5, 1.5, -1.5, 1.5};
    const std::vector<Real> ceiling{0.0,
                                    -12.928933403986758,
                                    12.928933403986758,
                                    -12.928933403986758,
                                    12.928933403986758};
    const std::vector<Real> mixed{-1.5, 1.5, 0.0, 1.5, 1.5};
    const std::vector<Real> steep{-33.5708920975496,
                                  33.5708920975496,
                                  0.0,
                                  33.5708920975496,
                                  33.5708920975496};
    return {.columns = {continuous(-2.0, 1.0),
                        integer(1.0, 2.0),
                        continuous(1.0, 3.0),
                        continuous(-3.0, 1.0),
                        integer(-2.0, 0.0)},
            .linear = {1.4788097694405504,
                       1.4695914756906197,
                       2.5630389253412833,
                       -0.8679422568399628,
                       1.497301904958186},
            .squares = {0.0, 1.86697550476272, 0.9980135976837405, 0.0, 0.53213055462864065},
            .rows = {row(equality, 4.0, 4.0),
                     row(scaled, -kInfinity, 6.633909927455698),
                     row(floor, 0.0, kInfinity),
                     row(ceiling, -kInfinity, 9.375146123216922e-07),
                     row(mixed, -1.5, kInfinity),
                     row(steep, -33.570875373966906, kInfinity)},
            .sense = ObjectiveSense::Minimize};
}

Mixed concave()
{
    return {.columns = {integer(0.0, 3.0), continuous(0.0, 1.0)},
            .linear = {2.6, 0.5},
            .squares = {-1.0, 1.0},
            .rows = {},
            .sense = ObjectiveSense::Minimize};
}

Mixed single(biyos::Variable column, Real cost)
{
    return {.columns = {column},
            .linear = {cost},
            .squares = {},
            .rows = {},
            .sense = ObjectiveSense::Minimize};
}

Mixed odd()
{
    return {.columns = {binary(), binary(), binary()},
            .linear = {0.0, 0.0, 0.0},
            .squares = {},
            .rows = {row({2.0, 2.0, 2.0}, 3.0, 3.0)},
            .sense = ObjectiveSense::Minimize};
}

Mixed uneven(Real top)
{
    return {.columns = {integer(0.0, top), integer(0.0, top), binary()},
            .linear = {1.0, 0.0, 10.0},
            .squares = {},
            .rows = {row({4.0, -4.0, 3.0}, 3.0, 3.0)},
            .sense = ObjectiveSense::Minimize};
}

Mixed tied(Real top)
{
    return {
        .columns = {integer(0.0, top), integer(0.0, top), binary(), binary(), binary(), binary()},
        .linear = {0.0, 0.0, 12.0, -12.0, -7.0, -3.0},
        .squares = {},
        .rows = {row({4.0, -4.0, 3.0, 0.0, 0.0, 0.0}, 3.0, 3.0),
                 row({0.0, 0.0, 0.0, 14.0, 7.0, 3.0}, -kInfinity, 14.0),
                 row({0.0, 0.0, -29.0, 14.0, 7.0, 3.0}, -kInfinity, 0.0),
                 row({1.0, 0.0, top, 0.0, 0.0, 0.0}, -kInfinity, top)},
        .sense = ObjectiveSense::Minimize};
}

std::vector<Known> convex()
{
    return {{.mixed = knapsack(), .optimum = 20.0},
            {.mixed = cover(), .optimum = 4.25},
            {.mixed = bowl(), .optimum = -7.09},
            {.mixed = disc(), .optimum = 2.0 + std::sqrt(2.0)}};
}

Mixed flipped(Mixed mixed)
{
    std::ranges::for_each(mixed.linear, [](Real &value) { value = 0.0 - value; });
    std::ranges::for_each(mixed.squares, [](Real &value) { value = 0.0 - value; });
    mixed.sense = ObjectiveSense::Maximize;
    return mixed;
}

Mixed varied(std::uint64_t seed)
{
    biyos::test::Engine engine(seed);
    Mixed mixed = biyos::test::drawn(engine);
    if (seed % 3 == 0)
    {
        std::ranges::fill(mixed.squares, 0.0);
    }
    if (seed % 3 == 1)
    {
        biyos::test::add_equality(engine, mixed);
    }
    return seed % 2 == 0 ? mixed : flipped(std::move(mixed));
}

Real optimum_of(const Mixed &mixed)
{
    std::vector<Real> lower;
    std::vector<Real> upper;
    for (const biyos::Variable &column : mixed.columns)
    {
        lower.push_back(column.lower);
        upper.push_back(column.upper);
    }
    const Real sense = mixed.sense == ObjectiveSense::Minimize ? 1.0 : -1.0;
    return sense * biyos::test::Oracle(mixed, {}).best(lower, upper);
}

int square(const Request &request, std::span<Real> out, void *)
{
    const Real away = request.x[0] - 1.4;
    out[0] = away * away;
    return 0;
}

int slope(const Request &request, std::span<Real> out, void *)
{
    out[0] = 2.0 * (request.x[0] - 1.4);
    return 0;
}

Model called()
{
    Model model;
    model.add_variables(std::array{integer(0.0, 4.0)});
    model.add_functions(std::array{0.0}, std::array<biyos::Offset, 2>{0, 0}, {});
    const std::array<Index, 1> covered{0};
    const Index callback = model.add_callback(covered, nullptr);
    model.set_callback_function(callback, square);
    model.set_callback_jacobian(callback, covered, std::array<Index, 1>{0}, slope);
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model cubic()
{
    Model model;
    model.add_variables(std::array{integer(-2.0, 2.0), continuous(-1.0, 1.0)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<biyos::Offset, 3>{0, 1, 2},
                        {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}});
    const std::array first{model.add_variable_node(0)};
    const std::array second{model.add_variable_node(1)};
    const std::array cubes{model.add_node(BIYOS_OP_CPOW, first, std::array{3.0}),
                           model.add_node(BIYOS_OP_CPOW, second, std::array{3.0})};
    const std::array fall{
        model.add_node(BIYOS_OP_SUM, std::span(cubes).last(1), std::array{0.0, -1.0})};
    model.attach_expressions(std::array<Index, 2>{0, 1}, std::array{fall[0], cubes[0]});
    model.add_constraints(std::array{biyos::Constraint{.function = 1, .lower = 0.5, .upper = 0.5}});
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

class IntegerTest : public testing::Test
{
  protected:
    IntegerTest() : IntegerTest(std::make_unique<biyos::FakeClock>()) {}

    explicit IntegerTest(std::unique_ptr<biyos::FakeClock> fake)
        : clock(*fake), env(std::move(fake))
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.events().add_hook(EventKind::Node, EventLevel::Info, keep());
    }

    biyos::Hook keep()
    {
        return [this](const Event &event) { nodes.push_back(text_of(event)); };
    }

    biyos::Hook keep_traded()
    {
        return [this](const Event &event)
        {
            if (event.text == kTraded)
            {
                traded.push_back(event.fields);
            }
        };
    }

    biyos::Hook keep_solutions()
    {
        return [this](const Event &event) { solutions.push_back(event.fields.front().value); };
    }

    static std::string text_of(const Event &event)
    {
        std::string text;
        for (const auto &[name, value] : event.fields)
        {
            text += std::string(name) + "=" + value + " ";
        }
        return text;
    }

    std::vector<int> order() const
    {
        std::vector<int> ids;
        for (const std::string &node : nodes)
        {
            ids.push_back(std::stoi(node.substr(node.find('=') + 1)));
        }
        return ids;
    }

    Result solve(Model model)
    {
        nodes.clear();
        biyos::Session session(env);
        session.change() = std::move(model);
        return biyos::solver::solve(session);
    }

    Result solve(const Mixed &mixed) { return solve(built(mixed)); }

    Result stopped_after(const Model &model, std::size_t last, const std::function<void()> &stop)
    {
        const auto read = [&](const Event &event)
        {
            if (nodes.size() == last && biyos::test::at_edge(event, "core", "stopping", "end"))
            {
                ++readings;
                stop();
            }
        };
        const int hook = env.events().add_hook(EventKind::Span, EventLevel::Info, read);
        const Result result = solve(model);
        env.events().delete_hook(hook);
        return result;
    }

    void expect_ending(const Result &result, const Ending &ending) const
    {
        EXPECT_EQ(result.termination, ending.status) << name_of(result.termination);
        EXPECT_EQ(result.claim, ending.claim);
        EXPECT_EQ(result.report.status, ending.status);
        EXPECT_EQ(result.report.claim, ending.claim);
        EXPECT_EQ(result.nodes, static_cast<biyos::Offset>(nodes.size()));
    }

    void expect_bounded(const Result &result, ObjectiveSense sense) const
    {
        const Real sign = sense == ObjectiveSense::Minimize ? 1.0 : -1.0;
        const biyos::Lookup lookup(env.options());
        const biyos::stopping::OptimalityGap gap(lookup);
        EXPECT_LE(sign * result.bound, sign * result.objective);
        EXPECT_TRUE(gap.closes(sign * result.objective, sign * result.bound));
    }

    void expect_short(const Result &result, ObjectiveSense sense, Real optimum) const
    {
        const Real sign = sense == ObjectiveSense::Minimize ? 1.0 : -1.0;
        const biyos::Lookup lookup(env.options());
        const biyos::stopping::OptimalityGap gap(lookup);
        const Real over = sign * (result.bound - optimum);
        EXPECT_TRUE(over <= 0.0 || gap.closes(sign * result.bound, sign * optimum));
    }

    void expect_found(const Result &result, const Mixed &mixed) const
    {
        const biyos::Tolerances tolerances(biyos::Lookup(env.options()));
        EXPECT_EQ(result.primal, ResultStatus::Feasible);
        EXPECT_EQ(result.point.bounds.size(), mixed.columns.size());
        EXPECT_EQ(result.point.rows.size(), mixed.rows.size());
        biyos::test::expect_feasible(tolerances, mixed, result.point.x);
    }

    void expect_nothing(const Result &result, const Mixed &mixed) const
    {
        const auto absent = [](Real value) { return std::isnan(value); };
        EXPECT_EQ(result.primal, ResultStatus::None);
        EXPECT_EQ(result.dual, ResultStatus::None);
        EXPECT_TRUE(absent(result.objective));
        EXPECT_EQ(result.point.x.size(), mixed.columns.size());
        EXPECT_EQ(result.point.bounds.size(), mixed.columns.size());
        EXPECT_EQ(result.point.rows.size(), mixed.rows.size());
        EXPECT_TRUE(std::ranges::all_of(result.point.x, absent));
        EXPECT_TRUE(std::ranges::all_of(result.point.rows, absent));
        EXPECT_TRUE(std::ranges::all_of(result.point.bounds, absent));
    }

    biyos::FakeClock &clock;
    biyos::Env env;
    std::vector<std::string> nodes;
    std::vector<std::string> solutions;
    std::vector<std::vector<biyos::Field>> traded;
    int readings = 0;
};

}

TEST_F(IntegerTest, Convex)
{
    const std::vector<Known> models = convex();
    for (std::size_t k = 0; k < models.size(); ++k)
    {
        SCOPED_TRACE(k);
        const Mixed &mixed = models[k].mixed;
        const Result result = solve(mixed);
        expect_ending(result, kGlobal);
        expect_found(result, mixed);
        expect_bounded(result, mixed.sense);
        EXPECT_NEAR(result.objective, models[k].optimum, kNear);
        EXPECT_NEAR(result.objective, optimum_of(mixed), kNear);
    }
}

TEST_F(IntegerTest, Preset)
{
    const std::vector<Known> models = convex();
    for (std::size_t k = 0; k < models.size(); ++k)
    {
        SCOPED_TRACE(k);
        env.options().set_int(Option::Stopping, BIYOS_STOP_AUTO);
        const Result usual = solve(models[k].mixed);
        const std::vector<std::string> searched = nodes;
        env.options().set_int(Option::Stopping, BIYOS_STOP_KKT);
        const Result chosen = solve(models[k].mixed);
        EXPECT_EQ(searched, nodes);
        EXPECT_TRUE(identical(usual.objective, chosen.objective));
        EXPECT_TRUE(identical(usual.bound, chosen.bound));
    }
}

TEST_F(IntegerTest, Stepped)
{
    Mixed least = knapsack();
    least.linear = {-5.0, -4.0};
    least.sense = ObjectiveSense::Minimize;
    Mixed flat = knapsack();
    flat.linear = {0.0, 0.0};
    const std::array models{Known{.mixed = knapsack(), .optimum = 20.0},
                            Known{.mixed = least, .optimum = -20.0},
                            Known{.mixed = flat, .optimum = 0.0}};
    for (const Known &known : models)
    {
        SCOPED_TRACE(known.optimum);
        const Result result = solve(known.mixed);
        expect_ending(result, kGlobal);
        EXPECT_EQ(result.objective, known.optimum);
        EXPECT_EQ(result.bound, known.optimum);
    }
}

TEST_F(IntegerTest, Enumerated)
{
    int proved = 0;
    for (std::uint64_t seed = 0; seed < kModels; ++seed)
    {
        SCOPED_TRACE(seed);
        env.options().set_bool(Option::Presolve, seed % 4 < 2);
        const Mixed mixed = varied(seed);
        const Real optimum = optimum_of(mixed);
        const Result result = solve(mixed);
        const bool global = result.claim == Claim::Global;
        proved += global ? 1 : 0;
        if (std::isfinite(optimum))
        {
            expect_ending(result, global ? kGlobal : kLocal);
            expect_found(result, mixed);
            expect_short(result, mixed.sense, optimum);
            EXPECT_NEAR(result.objective, optimum, kNear * (std::max)(1.0, std::abs(optimum)));
        }
        else
        {
            expect_ending(result, global ? kInfeasible : kStuck);
            expect_nothing(result, mixed);
        }
    }
    EXPECT_GE(proved, kProved);
}

TEST_F(IntegerTest, Report)
{
    const Result result = solve(bowl());
    std::vector<std::string> names;
    for (const biyos::stopping::Check &check : result.report.checks)
    {
        names.emplace_back(check.name);
    }
    EXPECT_EQ(names, (std::vector<std::string>{"optgap", "nodes", "deadline"}));
    EXPECT_EQ(result.dual, ResultStatus::Feasible);
}

TEST_F(IntegerTest, Multipliers)
{
    const Result result = solve(bowl());
    expect_ending(result, kGlobal);
    ASSERT_EQ(result.point.bounds.size(), 2U);
    EXPECT_TRUE(identical(result.point.x[0], 1.0));
    EXPECT_NEAR(result.point.x[1], 2.3, kNear);
    EXPECT_NEAR(result.point.bounds[0], -0.8, kNear);
    EXPECT_NEAR(result.point.bounds[1], 0.0, kNear);
    EXPECT_NEAR(result.point.rows[0], 0.0, kNear);
}

TEST_F(IntegerTest, Expression)
{
    Model model = biyos::test::exponential();
    model.set_variables(std::array<Index, 1>{0}, std::array{integer(0.5, kInfinity)});
    const Result result = solve(std::move(model));
    expect_ending(result, kLocal);
    EXPECT_NEAR(result.objective, std::exp(1.0) + std::exp(-1.0), kNear);
    EXPECT_EQ(result.bound, -kInfinity);
}

TEST_F(IntegerTest, Nonconvex)
{
    for (const Mixed &mixed : {concave(), flipped(concave())})
    {
        const Real sign = mixed.sense == ObjectiveSense::Minimize ? 1.0 : -1.0;
        const Result result = solve(mixed);
        expect_ending(result, kLocal);
        expect_found(result, mixed);
        EXPECT_GE(sign * result.objective, sign * optimum_of(mixed) - kNear);
        EXPECT_EQ(sign * result.bound, -kInfinity);
    }
}

TEST_F(IntegerTest, Curbed)
{
    const Mixed straight = curbed(row({0.0, 0.0, 0.0, 1.0}, 1.0, kInfinity));
    const Mixed bent = curbed(hole({0.0, 0.0, 0.0, 1.0}, 1.0));
    const Real optimum = optimum_of(straight);
    const Result proved = solve(straight);
    expect_ending(proved, kGlobal);
    for (const Mixed &mixed : {bent, flipped(bent)})
    {
        const Real sign = mixed.sense == ObjectiveSense::Minimize ? 1.0 : -1.0;
        const Result result = solve(mixed);
        expect_ending(result, kLocal);
        expect_found(result, mixed);
        expect_short(result, mixed.sense, sign * optimum);
        EXPECT_NEAR(sign * result.objective, optimum, kNear);
        EXPECT_EQ(result.nodes, proved.nodes);
    }
}

TEST_F(IntegerTest, Idle)
{
    const Result proved =
        solve(halved(row({0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 1.0}, 1.0, kInfinity)));
    expect_ending(proved, kGlobal);
    for (const Mixed &mixed : {idle(), flipped(idle())})
    {
        const Result result = solve(mixed);
        expect_ending(result, kGlobal);
        expect_found(result, mixed);
        EXPECT_EQ(std::abs(result.objective), kHalf);
        EXPECT_EQ(result.bound, result.objective);
        EXPECT_EQ(result.nodes, proved.nodes);
    }
}

TEST_F(IntegerTest, Stopped)
{
    env.options().set_int(Option::IterationLimit, kEarly);
    for (const Mixed &mixed : {idle(), flipped(idle())})
    {
        const Result result = solve(mixed);
        expect_ending(result, kGlobal);
        expect_found(result, mixed);
        EXPECT_EQ(std::abs(result.objective), kHalf);
        EXPECT_EQ(result.bound, result.objective);
        EXPECT_EQ(result.dual, ResultStatus::Unknown);
        EXPECT_LT(result.nodes, kPoints);
    }
}

TEST_F(IntegerTest, Infeasible)
{
    env.options().set_bool(Option::PropTighten, false);
    for (const bool presolve : {true, false})
    {
        SCOPED_TRACE(presolve);
        env.options().set_bool(Option::Presolve, presolve);
        const Result result = solve(split());
        expect_ending(result, kInfeasible);
        expect_nothing(result, split());
        EXPECT_GT(result.nodes, 1);
        EXPECT_EQ(result.bound, kInfinity);
        EXPECT_EQ(solve(flipped(split())).bound, -kInfinity);
    }
}

TEST_F(IntegerTest, Unproved)
{
    env.options().set_bool(Option::PropTighten, false);
    for (const bool presolve : {true, false})
    {
        SCOPED_TRACE(presolve);
        env.options().set_bool(Option::Presolve, presolve);
        for (const auto &[mixed, bound] : {std::pair(distant(), kInfinity),
                                           std::pair(hollow(0.0), 0.0),
                                           std::pair(hollow(-1.0), -kInfinity)})
        {
            SCOPED_TRACE(bound);
            const Result result = solve(mixed);
            expect_ending(result, kStuck);
            expect_nothing(result, mixed);
            EXPECT_NEAR(result.bound, bound, kNear);
            EXPECT_NEAR(solve(flipped(mixed)).bound, 0.0 - bound, kNear);
        }
    }
}

TEST_F(IntegerTest, Fractional)
{
    env.options().set_bool(Option::PropTighten, false);
    for (const bool presolve : {true, false})
    {
        SCOPED_TRACE(presolve);
        env.options().set_bool(Option::Presolve, presolve);
        const Mixed mixed = single(integer(0.2, 0.8), 1.0);
        const Result result = solve(mixed);
        expect_ending(result, kInfeasible);
        expect_nothing(result, mixed);
        EXPECT_EQ(result.nodes, 0);
    }
}

TEST_F(IntegerTest, Crossed)
{
    constexpr Real kLarge = 1e9;
    for (const bool presolve : {true, false})
    {
        SCOPED_TRACE(presolve);
        env.options().set_bool(Option::Presolve, presolve);
        const Mixed mixed = single(integer(kLarge + 0.6, kLarge + 0.4), 1.0);
        const Result result = solve(mixed);
        expect_ending(result, kUnsearched);
        expect_nothing(result, mixed);
        EXPECT_EQ(result.nodes, 0);
        EXPECT_EQ(result.bound, -kInfinity);
    }
}

TEST_F(IntegerTest, SignedZero)
{
    for (const biyos::Variable &column : {continuous(0.0, -0.0), integer(0.0, -0.0)})
    {
        Mixed mixed = knapsack();
        mixed.columns.push_back(column);
        mixed.linear.push_back(1.0);
        mixed.rows[0].linear.push_back(1.0);
        mixed.rows[1].linear.push_back(1.0);
        for (const bool presolve : {true, false})
        {
            SCOPED_TRACE(presolve);
            env.options().set_bool(Option::Presolve, presolve);
            const Result result = solve(mixed);
            expect_ending(result, kGlobal);
            expect_found(result, mixed);
            EXPECT_NEAR(result.objective, 20.0, kNear);
        }
    }
}

TEST_F(IntegerTest, Outside)
{
    const Mixed mixed = single(integer(2.000005, 5.0), 1.0);
    const Result result = solve(mixed);
    expect_ending(result, kGlobal);
    expect_found(result, mixed);
    EXPECT_NEAR(result.objective, 3.0, kNear);
}

TEST_F(IntegerTest, Missed)
{
    const Model model = biyos::test::short_row(integer(0.0, 10.0), 5e-7);
    for (const Model &missed : {model, biyos::test::doubled(model)})
    {
        for (const bool presolve : {true, false})
        {
            SCOPED_TRACE(presolve);
            env.options().set_bool(Option::Presolve, presolve);
            const Result result = solve(missed);
            expect_ending(result, kGlobal);
            EXPECT_EQ(result.primal, ResultStatus::Feasible);
            EXPECT_EQ(result.dual, ResultStatus::Feasible);
            EXPECT_TRUE(identical(result.point.x[0], 3.0));
            EXPECT_NEAR(result.objective, 3.0, kNear);
            EXPECT_TRUE(identical(result.bound, result.objective));
        }
    }
}

TEST_F(IntegerTest, Fit)
{
    for (const bool presolve : {true, false})
    {
        SCOPED_TRACE(presolve);
        env.options().set_bool(Option::Presolve, presolve);
        const Result missed = solve(capped(1e-4, 3e-4 - 5e-7));
        EXPECT_TRUE(identical(missed.point.x[0], 3.0));
        EXPECT_EQ(missed.fit, Fit::Tolerance);
        const Result met = solve(capped(1e-4, 3e-4 + 5e-7));
        EXPECT_TRUE(identical(met.point.x[0], 3.0));
        EXPECT_EQ(met.fit, Fit::Exact);
        const Result computed = solve(capped(0.1, 0.3));
        EXPECT_TRUE(identical(computed.point.x[0], 3.0));
        EXPECT_EQ(computed.fit, Fit::Exact);
        EXPECT_EQ(solve(capped(0.1 * 3.0, 0.3)).fit, Fit::Exact);
    }
}

TEST_F(IntegerTest, Unjudged)
{
    for (const bool presolve : {true, false})
    {
        SCOPED_TRACE(presolve);
        env.options().set_bool(Option::Presolve, presolve);
        EXPECT_EQ(solve(split()).fit, Fit::None);
        EXPECT_EQ(solve(single(integer(1e9 + 0.6, 1e9 + 0.4), 1.0)).fit, Fit::None);
        EXPECT_EQ(solve(single(continuous(0.0, 1.0), 1.0)).fit, Fit::None);
    }
}

TEST_F(IntegerTest, Allowed)
{
    for (const Real slope : {1e-4, 1.0})
    {
        for (const Real share : {0.5, 0.99})
        {
            SCOPED_TRACE(slope * share);
            const Mixed mixed = slanted(slope, 3.0 * slope - share * 1e-6);
            const Result result = solve(mixed);
            expect_ending(result, kGlobal);
            expect_found(result, mixed);
            expect_bounded(result, mixed.sense);
            EXPECT_NEAR(result.objective, 3.0, 1e-2);
        }
    }
}

TEST_F(IntegerTest, NoExactPoint)
{
    for (const Known &known : crowded())
    {
        SCOPED_TRACE(known.optimum);
        const Result result = solve(known.mixed);
        expect_ending(result, kGlobal);
        expect_found(result, known.mixed);
        EXPECT_NEAR(result.objective, known.optimum, kNear);
        expect_bounded(result, known.mixed.sense);
    }
}

TEST_F(IntegerTest, Parallel)
{
    env.options().set_bool(Option::PresolveDuplicate, false);
    const Mixed mixed = parallel();
    const Result result = solve(mixed);
    expect_ending(result, kGlobal);
    expect_found(result, mixed);
    expect_bounded(result, mixed.sense);
    EXPECT_NEAR(result.objective, 11.5867475, kNear);
}

TEST_F(IntegerTest, NeverInfeasible)
{
    Mixed mixed = slanted(1.0, 3.0 - 5e-7);
    mixed.columns[0].lower = 3.0;
    for (const bool presolve : {true, false})
    {
        for (const int limit : {0, 1, 2, 4, 8, 100})
        {
            SCOPED_TRACE(limit);
            env.options().set_bool(Option::Presolve, presolve);
            env.options().set_int(Option::IterationLimit, limit);
            const Result result = solve(mixed);
            EXPECT_NE(result.termination, TerminationStatus::Infeasible);
            const bool found = result.primal == ResultStatus::Feasible;
            EXPECT_TRUE(identical(result.bound, found ? result.objective : -kInfinity));
        }
    }
}

TEST_F(IntegerTest, NodeLimit)
{
    env.options().set_int(Option::NodeLimit, 1);
    const Mixed mixed = knapsack();
    const Result result = solve(mixed);
    expect_ending(result, {.status = TerminationStatus::NodeLimit, .claim = Claim::Local});
    expect_found(result, mixed);
    EXPECT_EQ(result.nodes, 1);
    EXPECT_EQ(result.bound, 20.0);
    EXPECT_EQ(result.fit, Fit::Exact);
}

TEST_F(IntegerTest, Unclaimed)
{
    env.options().set_int(Option::IterationLimit, 1);
    env.options().set_int(Option::NodeLimit, 1);
    const Mixed mixed = bowl();
    const Result result = solve(mixed);
    expect_ending(result, {.status = TerminationStatus::NodeLimit, .claim = Claim::None});
    expect_found(result, mixed);
    EXPECT_EQ(result.dual, ResultStatus::Unknown);
}

TEST_F(IntegerTest, Claimed)
{
    for (const Mixed &mixed : {bent(), negated(bent())})
    {
        const Result result = solve(mixed);
        expect_ending(result, kLocal);
        expect_found(result, mixed);
        EXPECT_EQ(result.dual, ResultStatus::Feasible);
        EXPECT_TRUE(identical(result.point.x[0], 1.0));
        EXPECT_NEAR(result.point.x[1], 101.0, 4e-6);
    }
}

TEST_F(IntegerTest, ClaimedProved)
{
    const Result result = solve(sliding());
    expect_ending(result, kGlobal);
    expect_bounded(result, ObjectiveSense::Minimize);
    EXPECT_EQ(result.dual, ResultStatus::Feasible);
}

TEST_F(IntegerTest, Traded)
{
    env.events().add_hook(EventKind::Message, EventLevel::Info, keep_traded());
    env.events().add_hook(EventKind::Solution, EventLevel::Info, keep_solutions());
    for (const Mixed &mixed : {bent(), negated(bent())})
    {
        traded.clear();
        solutions.clear();
        const Result result = solve(mixed);
        ASSERT_EQ(traded.size(), 1U);
        ASSERT_EQ(traded[0].size(), 3U);
        EXPECT_EQ(traded[0][0].value, biyos::text_of(result.objective));
        ASSERT_EQ(solutions.size(), 2U);
        EXPECT_EQ(traded[0][1].value, solutions[0]);
        EXPECT_EQ(traded[0][0].value, solutions[1]);
    }
}

TEST_F(IntegerTest, Untraded)
{
    env.events().add_hook(EventKind::Message, EventLevel::Info, keep_traded());
    EXPECT_EQ(solve(bowl()).claim, Claim::Global);
    env.options().set_double(Option::TreeGapAbs, 1e-6);
    env.options().set_double(Option::TreeGapRel, 0.0);
    EXPECT_EQ(solve(bent()).claim, Claim::None);
    EXPECT_TRUE(traded.empty());
}

TEST_F(IntegerTest, Weaker)
{
    env.events().add_hook(EventKind::Message, EventLevel::Info, keep_traded());
    env.options().set_double(Option::TreeGapAbs, 0.2);
    env.options().set_double(Option::TreeGapRel, 0.0);
    const Result wide = solve(stepped(sliding()));
    expect_ending(wide, kGlobal);
    EXPECT_EQ(wide.dual, ResultStatus::Feasible);
    EXPECT_EQ(traded.size(), 1U);
    env.options().set_double(Option::TreeGapAbs, wide.objective - wide.bound - 4e-6);
    const Result narrow = solve(stepped(sliding()));
    expect_ending(narrow, kGlobal);
    EXPECT_EQ(narrow.nodes, wide.nodes);
    EXPECT_EQ(narrow.dual, ResultStatus::Unknown);
    EXPECT_EQ(traded.size(), 1U);
}

TEST_F(IntegerTest, Open)
{
    env.options().set_double(Option::TreeGapAbs, 0.5);
    env.options().set_double(Option::TreeGapRel, 0.0);
    for (const Mixed &mixed : {stepped(bent()), negated(stepped(bent()))})
    {
        const Result wide = solve(mixed);
        expect_ending(wide, kLocal);
        env.options().set_double(Option::TreeGapAbs, wide.report.checks[0].value - 2e-6);
        const Result narrow = solve(mixed);
        expect_ending(narrow, kLocal);
        EXPECT_GT(narrow.nodes, wide.nodes);
        EXPECT_EQ(narrow.dual, ResultStatus::Feasible);
        env.options().set_double(Option::TreeGapAbs, 0.5);
    }
}

TEST_F(IntegerTest, TradedFit)
{
    const Mixed mixed = sliding(kSlide, 0.03);
    EXPECT_EQ(solve(mixed).fit, Fit::Exact);
    env.options().set_double(Option::TreeGapAbs, 0.0);
    env.options().set_double(Option::TreeGapRel, 0.0);
    EXPECT_EQ(solve(mixed).fit, Fit::None);
}

TEST_F(IntegerTest, Unconverged)
{
    env.options().set_int(Option::IterationLimit, 0);
    for (const bool presolve : {true, false})
    {
        SCOPED_TRACE(presolve);
        env.options().set_bool(Option::Presolve, presolve);
        const Result result = solve(biyos::test::tilted());
        EXPECT_EQ(result.primal, ResultStatus::Feasible);
        EXPECT_EQ(result.claim, Claim::None);
        EXPECT_NEAR(result.point.x[0], 2.0, kNear);
    }
}

TEST_F(IntegerTest, NothingFound)
{
    env.options().set_bool(Option::PropTighten, false);
    env.options().set_int(Option::NodeLimit, 1);
    const Result result = solve(split());
    expect_ending(result, {.status = TerminationStatus::NodeLimit, .claim = Claim::None});
    expect_nothing(result, split());
    EXPECT_EQ(result.bound, 1.0);
}

TEST_F(IntegerTest, TimeLimit)
{
    env.options().set_double(Option::TimeLimit, kLimit);
    const auto advance = [this](const Event &) { clock.advance_wall(std::chrono::hours(1)); };
    env.events().add_hook(EventKind::Solution, EventLevel::Info, advance);
    const Mixed mixed = knapsack();
    const Result result = solve(mixed);
    expect_ending(result, {.status = TerminationStatus::TimeLimit, .claim = Claim::Local});
    expect_found(result, mixed);
}

TEST_F(IntegerTest, Interrupted)
{
    const auto interrupt = [this](const Event &) { env.interrupt().request(); };
    env.events().add_hook(EventKind::Solution, EventLevel::Info, interrupt);
    const Mixed mixed = knapsack();
    const Result result = solve(mixed);
    expect_ending(result, {.status = TerminationStatus::UserStop, .claim = Claim::Local});
    expect_found(result, mixed);
}

TEST_F(IntegerTest, LateInterrupt)
{
    const Result whole = solve(cubic());
    expect_ending(whole, kLocal);
    EXPECT_NEAR(whole.objective, -0.125, kNear);
    const Result late = stopped_after(cubic(), nodes.size(), [this] { env.interrupt().request(); });
    expect_ending(late, kLocal);
    EXPECT_TRUE(identical(late.objective, whole.objective));
    EXPECT_TRUE(identical(late.bound, whole.bound));
    EXPECT_EQ(readings, 1);
}

TEST_F(IntegerTest, LateLimit)
{
    env.options().set_double(Option::TimeLimit, kLimit);
    const Result whole = solve(cubic());
    expect_ending(whole, kLocal);
    const auto advance = [this] { clock.advance_wall(std::chrono::hours(1)); };
    const Result late = stopped_after(cubic(), nodes.size(), advance);
    expect_ending(late, kLocal);
    EXPECT_TRUE(identical(late.objective, whole.objective));
    EXPECT_EQ(readings, 1);
}

TEST_F(IntegerTest, ProofStopped)
{
    int spans = 0;
    const auto interrupt = [&](const Event &event)
    {
        if (event.text == "factor")
        {
            ++spans;
            env.interrupt().request();
        }
    };
    env.events().add_hook(EventKind::Span, EventLevel::Info, interrupt);
    const Mixed mixed = bounded();
    Model model = built(mixed);
    model.add_quadratic_terms(std::array<Index, 1>{0},
                              std::array<biyos::Offset, 2>{0, 1},
                              {{.row = 0, .column = 1, .coefficient = 1.0}});
    const Result result = solve(std::move(model));
    expect_ending(result, {.status = TerminationStatus::UserStop, .claim = Claim::None});
    expect_nothing(result, mixed);
    EXPECT_EQ(result.nodes, 0);
    EXPECT_EQ(spans / 2, 1);
}

TEST_F(IntegerTest, Fixed)
{
    Mixed mixed = bowl();
    mixed.columns[0] = integer(3.0, 3.0);
    const Result result = solve(mixed);
    expect_ending(result, kGlobal);
    expect_found(result, mixed);
    EXPECT_EQ(result.nodes, 1);
    EXPECT_NEAR(result.objective, optimum_of(mixed), kNear);
}

TEST_F(IntegerTest, Unlimited)
{
    Mixed mixed = bowl();
    mixed.columns[0] = integer(-kInfinity, kInfinity);
    const Result result = solve(mixed);
    expect_ending(result, kGlobal);
    expect_found(result, mixed);
    EXPECT_NEAR(result.objective, -7.09, kNear);
}

TEST_F(IntegerTest, Callback)
{
    const Result result = solve(called());
    expect_ending(result, kLocal);
    ASSERT_EQ(result.point.x.size(), 1U);
    EXPECT_TRUE(identical(result.point.x[0], 1.0));
    EXPECT_NEAR(result.objective, 0.16, kNear);
}

TEST_F(IntegerTest, Repeated)
{
    const Result first = solve(cover());
    const std::vector<std::string> tree = nodes;
    const Result second = solve(cover());
    EXPECT_EQ(nodes, tree);
    EXPECT_FALSE(tree.empty());
    EXPECT_TRUE(identical(first.objective, second.objective));
    EXPECT_TRUE(std::ranges::equal(first.point.x, second.point.x, identical));
    EXPECT_TRUE(std::ranges::equal(first.point.rows, second.point.rows, identical));
    EXPECT_TRUE(std::ranges::equal(first.point.bounds, second.point.bounds, identical));
}

TEST_F(IntegerTest, Continuous)
{
    Mixed mixed = bowl();
    mixed.columns[0] = continuous(0.0, 4.0);
    const Result result = solve(mixed);
    EXPECT_TRUE(nodes.empty());
    EXPECT_EQ(result.nodes, 0);
    EXPECT_NEAR(result.objective, -7.25, kNear);
}

TEST_F(IntegerTest, BinaryTies)
{
    env.options().set_string(Option::NodeSelect, "best");
    const Result result = solve(odd());
    expect_ending(result, kInfeasible);
    EXPECT_EQ(order(), (std::vector<int>{0, 1, 3, 5, 6, 4, 2, 7, 9, 10, 8}));
}

TEST_F(IntegerTest, Uneven)
{
    env.options().set_int(Option::NodeLimit, kFew);
    const std::vector<Known> models{{.mixed = uneven(1000.0), .optimum = 10.0},
                                    {.mixed = uneven(kInfinity), .optimum = 10.0},
                                    {.mixed = tied(1e4), .optimum = 0.0}};
    for (const char *rule : {"best", "dive"})
    {
        env.options().set_string(Option::NodeSelect, rule);
        for (std::size_t k = 0; k < models.size(); ++k)
        {
            SCOPED_TRACE(std::string(rule) + " " + std::to_string(k));
            const Result result = solve(models[k].mixed);
            expect_ending(result, kGlobal);
            EXPECT_NEAR(result.objective, models[k].optimum, kNear);
        }
    }
}
