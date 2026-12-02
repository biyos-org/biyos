#include "entered.hpp"
#include "handles.hpp"
#include "script.hpp"
#include "solvers.hpp"
#include "wrapped.hpp"

#include "biyos/biyos.h"
#include "capi/bricks/bricks.hpp"
#include "capi/bricks/solver.hpp"
#include "capi/utils/firewall.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/bricks.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/pattern.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::capi::guard;
using biyos::capi::remove_brick;
using biyos::capi::UserSolver;
using biyos::linalg::add_bricks;
using biyos::linalg::Block;
using biyos::linalg::Hints;
using biyos::linalg::LinearSolver;
using biyos::linalg::Part;
using biyos::linalg::Pattern;
using biyos::linalg::Report;
using biyos::test::added;
using biyos::test::entered;
using biyos::test::factor_env;
using biyos::test::made;
using biyos::test::older_table;
using biyos::test::Script;
using biyos::test::scripted_table;
using biyos::test::Solver;
using biyos::test::solver_name;
using biyos::test::SolverTest;

constexpr Index kSize = 3;
constexpr Index kPanel = LinearSolver::kPanel;

class FactorTest : public testing::Test
{
  protected:
    void analyse(LinearSolver &solver, const Hints &hints = {})
    {
        solver.analyse(Pattern(kSize, {0, 1, 2, 3}, {0, 1, 2}), hints, timing_);
    }

    const Report &factored(LinearSolver &solver)
    {
        analyse(solver);
        return solver.factor(values_, timing_);
    }

    void solve(LinearSolver &solver, Block &block, Part part = Part::All)
    {
        solver.solve(part, block, timing_);
    }

    template <typename Run> BIYOS_status guarded(const Run &run)
    {
        return guard(env.stream(), run);
    }

    std::string message() const { return env.last_error().text; }

    Env env;
    Script script;

  private:
    TimingTree tree_;
    Timing timing_{env.stream(), tree_};
    std::vector<Real> values_ = std::vector<Real>(kSize, 1.0);
};

}

TEST_F(FactorTest, Current)
{
    const BIYOS_factor table = scripted_table();
    script.flags = BIYOS_FACTORFLG_INERTIA | BIYOS_FACTORFLG_REENTRANT;
    ASSERT_EQ(added(env, &table, script), BIYOS_OK);
    const auto solver = made(env);
    EXPECT_TRUE(solver->capabilities().inertia);
    EXPECT_TRUE(solver->capabilities().reentrant);
    EXPECT_FALSE(solver->capabilities().repeatable);
    EXPECT_FALSE(solver->capabilities().partial);
    const Report &report = factored(*solver);
    EXPECT_EQ(report.claim, Report::Claim::Exact);
    EXPECT_EQ(report.inertia.positive, 3);
    EXPECT_EQ(report.rank, 3);
    EXPECT_EQ(script.seen, sizeof(BIYOS_factorrep));
    EXPECT_EQ(script.counts, (std::vector<BIYOS_offset>{1, 1, 1}));
    EXPECT_TRUE(solver->improve());
}

TEST_F(FactorTest, Older)
{
    const BIYOS_factor table = older_table();
    ASSERT_EQ(added(env, &table, script), BIYOS_OK);
    const auto solver = made(env);
    EXPECT_FALSE(solver->capabilities().inertia);
    EXPECT_EQ(script.made, 0);
    const Report &report = factored(*solver);
    EXPECT_EQ(report.inertia.positive, 0);
    EXPECT_EQ(report.rank, 3);
    Block block(kSize, 1);
    solve(*solver, block);
    EXPECT_EQ(script.widths, (std::vector<BIYOS_index>{1}));
    EXPECT_FALSE(solver->improve());
}

TEST_F(FactorTest, Newer)
{
    struct Grown
    {
        BIYOS_factor table;
        int (*later)(void *);
    };
    Grown grown{.table = scripted_table(), .later = nullptr};
    grown.table.size = sizeof(Grown);
    ASSERT_EQ(added(env, &grown.table, script), BIYOS_OK);
    EXPECT_EQ(factored(*made(env)).rank, 3);
}

TEST_F(FactorTest, Smaller)
{
    BIYOS_factor table = scripted_table();
    table.size = UserSolver::kFirst - 1;
    EXPECT_EQ(added(env, &table, script), BIYOS_ERR_BADARG);
}

TEST_F(FactorTest, Required)
{
    BIYOS_factor table = scripted_table();
    table.solve = nullptr;
    EXPECT_EQ(added(env, &table, script), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: argument 'solve': is null");
}

TEST_F(FactorTest, Unpaired)
{
    BIYOS_factor table = scripted_table();
    table.newinst = nullptr;
    EXPECT_EQ(added(env, &table, script), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: argument 'table': has freeinst but no newinst");
}

TEST_F(FactorTest, Shared)
{
    BIYOS_factor table = scripted_table();
    table.newinst = nullptr;
    table.freeinst = nullptr;
    script.flags = BIYOS_FACTORFLG_REENTRANT | BIYOS_FACTORFLG_REPEATABLE;
    ASSERT_EQ(added(env, &table, script), BIYOS_OK);
    const auto solver = made(env);
    EXPECT_FALSE(solver->capabilities().reentrant);
    EXPECT_TRUE(solver->capabilities().repeatable);
}

TEST_F(FactorTest, Native)
{
    add_bricks(env.registry());
    EXPECT_EQ(entered<remove_brick<LinearSolver>>(env, "lapack"), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: factor brick 'lapack': is native, not removable");
}

TEST_F(FactorTest, Instances)
{
    const BIYOS_factor table = scripted_table();
    ASSERT_EQ(added(env, &table, script), BIYOS_OK);
    {
        const auto first = made(env);
        const auto second = made(env);
        EXPECT_EQ(script.made, 2);
        EXPECT_EQ(script.freed, 0);
    }
    EXPECT_EQ(script.freed, 2);
}

TEST_F(FactorTest, Failure)
{
    const BIYOS_factor table = scripted_table();
    script.failing = "factor";
    script.code = -3;
    ASSERT_EQ(added(env, &table, script), BIYOS_OK);
    const auto solver = made(env);
    EXPECT_EQ(guarded([&] { factored(*solver); }), BIYOS_ERR_BRICK);
    EXPECT_EQ(message(), "brick: factor brick 'user': factor returned -3");
    Block block(kSize, 1);
    EXPECT_NE(guarded([&] { solve(*solver, block); }), BIYOS_OK);
    EXPECT_TRUE(script.widths.empty());
}

TEST_F(FactorTest, Positive)
{
    const BIYOS_factor table = scripted_table();
    script.failing = "analyse";
    script.code = 2;
    ASSERT_EQ(added(env, &table, script), BIYOS_OK);
    const auto solver = made(env);
    EXPECT_EQ(guarded([&] { analyse(*solver); }), BIYOS_ERR_BRICK);
    EXPECT_EQ(message(), "brick: factor brick 'user': analyse returned 2");
}

TEST_F(FactorTest, Calls)
{
    const BIYOS_factor table = scripted_table();
    ASSERT_EQ(added(env, &table, script), BIYOS_OK);
    for (const std::string function : {"getflg", "newinst", "solve", "improve"})
    {
        script.failing = function;
        script.code = -1;
        const auto run = [&]
        {
            const auto solver = made(env);
            Block block(kSize, 1);
            factored(*solver);
            solve(*solver, block);
            solver->improve();
        };
        EXPECT_EQ(guarded(run), BIYOS_ERR_BRICK) << function;
        EXPECT_EQ(message(), "brick: factor brick 'user': " + function + " returned -1");
    }
    EXPECT_EQ(script.made, script.freed + 1);
}

TEST_F(FactorTest, Panels)
{
    const BIYOS_factor table = scripted_table();
    ASSERT_EQ(added(env, &table, script), BIYOS_OK);
    const auto solver = made(env);
    factored(*solver);
    Block block(kSize, 2 * kPanel + 5);
    solve(*solver, block);
    EXPECT_EQ(script.widths, (std::vector<BIYOS_index>{kPanel, kPanel, 5}));
}

TEST_F(FactorTest, Parts)
{
    const BIYOS_factor table = scripted_table();
    ASSERT_EQ(added(env, &table, script), BIYOS_OK);
    const auto solver = made(env);
    factored(*solver);
    Block block(kSize, 1);
    const auto run = [&] { solve(*solver, block, Part::Lower); };
    EXPECT_EQ(guarded(run), BIYOS_ERR_UNSUPPORTED);
    EXPECT_TRUE(script.widths.empty());
}

TEST_F(FactorTest, Signs)
{
    const BIYOS_factor table = scripted_table();
    ASSERT_EQ(added(env, &table, script), BIYOS_OK);
    const auto solver = made(env);
    analyse(*solver);
    EXPECT_FALSE(script.hinted);
    const std::vector<std::int8_t> signs{1, -1, 1};
    analyse(*solver, {.signs = signs});
    EXPECT_TRUE(script.hinted);
    EXPECT_EQ(script.signs, (std::vector<BIYOS_int>{1, -1, 1}));
}

TEST(EntryTest, Factor)
{
    const biyos::test::Env env;
    Script script;
    const BIYOS_factor table = scripted_table();
    EXPECT_EQ(BIYOS_addenvfactor(env.get(), "user", &table, &script), BIYOS_OK);
    EXPECT_EQ(BIYOS_addenvfactor(env.get(), "user", &table, &script), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), "invalid argument: factor brick 'user': is already registered");
    EXPECT_EQ(BIYOS_addenvfactor(env.get(), "other", nullptr, &script), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), "invalid argument: argument 'table': is null");
    EXPECT_EQ(BIYOS_delenvfactor(env.get(), "user"), BIYOS_OK);
    EXPECT_EQ(BIYOS_delenvfactor(env.get(), "user"), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_addenvfactor(env.get(), "", &table, &script), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), "invalid argument: brick name: is empty");
    EXPECT_EQ(BIYOS_delenvfactor(env.get(), "lapack"), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_addenvfactor(nullptr, "user", &table, &script), BIYOS_ERR_BADARG);
}

INSTANTIATE_TEST_SUITE_P(Table,
                         SolverTest,
                         testing::Values(Solver{.name = "table", .build = factor_env}),
                         solver_name);
