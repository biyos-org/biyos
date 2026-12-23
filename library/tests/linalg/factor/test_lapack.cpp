#include "linalg/factor/factor.hpp"
#include "linalg/factor/lapack.hpp"

#include "contract.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "entries.hpp"
#include "environment.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Lookup;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::linalg::Block;
using biyos::linalg::Hints;
using biyos::linalg::Inertia;
using biyos::linalg::Lapack;
using biyos::linalg::LinearSolver;
using biyos::linalg::Matrix;
using biyos::linalg::Part;
using biyos::linalg::Report;
using biyos::test::assemble;
using biyos::test::linalg_env;
using biyos::test::refusal;
using biyos::test::registered;

constexpr Real kLarge = 0x1p1023;
constexpr Real kScale = 0x1p20;
constexpr Real kTiny = 0x1p-35;
constexpr Real kLoose = 0x1p-1;
constexpr Real kSpread = 1e9;

Matrix pair(Real diagonal, Real coupling)
{
    return assemble(2, {{0, 0, diagonal}, {1, 0, coupling}, {1, 1, diagonal}});
}

Matrix stiff()
{
    return assemble(3, {{0, 0, 1e16}, {2, 0, -1.0}, {1, 1, 1e16}, {2, 1, 1.0}, {2, 2, -1e-8}});
}

class LapackSolverTest : public testing::Test
{
  protected:
    std::unique_ptr<LinearSolver> made() const
    {
        return env_->registry().make<LinearSolver>("lapack", Lookup(env_->options()));
    }

    const Report &factored(LinearSolver &solver, const Matrix &a, const Hints &hints = {})
    {
        solver.analyse(a.pattern(), hints, timing_);
        return solver.factor(a.values(), timing_);
    }

    void solved(LinearSolver &solver, Part part, Block &b) { solver.solve(part, b, timing_); }

    std::unique_ptr<Env> env_ = linalg_env();

  private:
    TimingTree tree_;
    Timing timing_{env_->stream(), tree_};
};

}

TEST_F(LapackSolverTest, Listed)
{
    EXPECT_EQ((registered<LinearSolver, linalg_env>()),
              (std::vector<std::string>{"lapack", "multifrontal"}));
    EXPECT_TRUE(env_->registry().options<LinearSolver>("lapack").empty());
}

TEST_F(LapackSolverTest, Selected)
{
    env_->options().set_string(Option::LinalgFactor, "lapack");
    const auto named = env_->registry().select<LinearSolver>(Lookup(env_->options()));
    EXPECT_NE(dynamic_cast<Lapack *>(named.get()), nullptr);
}

TEST_F(LapackSolverTest, Capabilities)
{
    const LinearSolver::Capabilities claimed = made()->capabilities();
    EXPECT_TRUE(claimed.inertia);
    EXPECT_FALSE(claimed.certified);
    EXPECT_TRUE(claimed.reentrant);
    EXPECT_TRUE(claimed.repeatable);
    EXPECT_FALSE(claimed.threads);
    EXPECT_FALSE(claimed.invariant);
    EXPECT_FALSE(claimed.quasidefinite);
    EXPECT_FALSE(claimed.inexact);
    EXPECT_FALSE(claimed.parallel_solve);
    EXPECT_FALSE(claimed.sparse_side);
    EXPECT_FALSE(claimed.schur);
    EXPECT_FALSE(claimed.bordering);
    EXPECT_FALSE(claimed.rank_update);
    EXPECT_FALSE(claimed.partial_refactor);
    EXPECT_FALSE(claimed.null_basis);
    EXPECT_FALSE(claimed.mixed_precision);
    EXPECT_FALSE(claimed.gpu);
    EXPECT_FALSE(claimed.out_of_core);
    EXPECT_FALSE(claimed.low_rank);
    EXPECT_TRUE(claimed.partial);
    EXPECT_FALSE(made()->improve());
}

TEST_F(LapackSolverTest, Statistics)
{
    const auto solver = made();
    const Report &report = factored(*solver, pair(2.0, 1.0));
    EXPECT_EQ(report.statistics.entries, Offset{3});
    EXPECT_EQ(report.statistics.stored, Offset{3});
    EXPECT_EQ(report.statistics.supernodes, 1);
    EXPECT_EQ(report.statistics.front, 2);
    EXPECT_EQ(report.statistics.depth, 1);
    EXPECT_EQ(report.statistics.stack, Offset{0});
    EXPECT_EQ(factored(*solver, assemble(0, {})).statistics.supernodes, 0);
}

TEST_F(LapackSolverTest, Exact)
{
    env_->options().set_double(Option::ZeroTol, kLoose);
    const auto solver = made();
    const Report near = factored(*solver, pair(kScale, kScale * (1.0 - kTiny)));
    EXPECT_EQ(near.inertia, (Inertia{.positive = 2, .negative = 0, .zero = 0}));
    EXPECT_TRUE(near.zeros.empty());
    EXPECT_EQ(near.rank, 2);
    const Report &singular = factored(*solver, pair(1.0, 1.0));
    EXPECT_EQ(singular.inertia, (Inertia{.positive = 1, .negative = 0, .zero = 1}));
    EXPECT_EQ(singular.zeros, (std::vector<Index>{1}));
    EXPECT_EQ(singular.rank, 1);
    EXPECT_EQ(singular.claim, Report::Claim::Exact);
}

TEST_F(LapackSolverTest, Floored)
{
    env_->options().set_string(Option::LinalgScale, "none");
    const Matrix a = assemble(2, {{0, 0, 1.0}, {1, 0, 1.0}, {1, 1, 1.0 + 1e-9}});
    env_->options().set_double(Option::PivotThresholdSmall, 1e-8);
    const auto loose = made();
    EXPECT_EQ(factored(*loose, a).zeros, (std::vector<Index>{1}));
    env_->options().set_double(Option::PivotThresholdSmall, 1e-10);
    const auto tight = made();
    EXPECT_TRUE(factored(*tight, a).zeros.empty());
}

TEST_F(LapackSolverTest, Small)
{
    env_->options().set_string(Option::LinalgScale, "none");
    env_->options().set_double(Option::PivotThresholdSmall, 1e-8);
    const auto solver = made();
    const Report &report = factored(*solver, assemble(2, {{0, 0, 1e6}, {1, 1, 1e-3}}));
    EXPECT_TRUE(report.zeros.empty());
    EXPECT_EQ(report.inertia.positive, 2);
}

TEST_F(LapackSolverTest, Tiny)
{
    const Matrix a = assemble(2, {{0, 0, 1e-6}, {1, 1, 1.0}});
    const Inertia full{.positive = 2, .negative = 0, .zero = 0};
    env_->options().set_double(Option::PivotThresholdSmall, 1e-4);
    const auto ruiz = made();
    EXPECT_EQ(factored(*ruiz, a).inertia, full);
    env_->options().set_string(Option::LinalgScale, "none");
    const auto unscaled = made();
    EXPECT_EQ(factored(*unscaled, a).inertia, full);
}

TEST_F(LapackSolverTest, Interchanged)
{
    env_->options().set_string(Option::LinalgScale, "none");
    env_->options().set_double(Option::PivotThresholdSmall, 1e-8);
    const auto solver = made();
    const Matrix a = assemble(2, {{0, 0, 1.01e-4}, {1, 0, 1.0}, {1, 1, 1e6}});
    const Report &report = factored(*solver, a);
    EXPECT_TRUE(report.zeros.empty());
    EXPECT_EQ(report.inertia.positive, 2);
}

TEST_F(LapackSolverTest, Stiff)
{
    const Inertia full{.positive = 2, .negative = 1, .zero = 0};
    const auto ruiz = made();
    EXPECT_EQ(factored(*ruiz, stiff()).inertia, full);
    env_->options().set_string(Option::LinalgScale, "none");
    const auto unscaled = made();
    EXPECT_EQ(factored(*unscaled, stiff()).inertia, full);
    const std::vector<Real> scale{1e-8, 1e-8, 1e4};
    EXPECT_EQ(factored(*unscaled, stiff(), {.scale = scale}).inertia, full);
}

TEST_F(LapackSolverTest, Spread)
{
    const auto solver = made();
    const Report &report = factored(*solver, assemble(2, {{0, 0, kSpread}, {1, 1, 1.0}}));
    EXPECT_EQ(report.inertia, (Inertia{.positive = 2, .negative = 0, .zero = 0}));
    EXPECT_TRUE(report.zeros.empty());
    EXPECT_EQ(report.rank, 2);
    EXPECT_EQ(report.claim, Report::Claim::Exact);
}

TEST_F(LapackSolverTest, Overflow)
{
    const auto solver = made();
    const Report &report = factored(*solver, pair(kLarge, kLarge));
    EXPECT_EQ(report.claim, Report::Claim::None);
    EXPECT_EQ(report.inertia, (Inertia{.positive = 0, .negative = 0, .zero = 0}));
    EXPECT_TRUE(report.zeros.empty());
    EXPECT_EQ(report.rank, 0);
    Block b(2, 1);
    for (const Part part : {Part::All, Part::Lower, Part::Upper})
    {
        EXPECT_EQ(refusal([&] { solved(*solver, part, b); }),
                  "invalid argument: solve: factor claims nothing");
    }
    const Report &again = factored(*solver, pair(2.0, 1.0));
    EXPECT_EQ(again.claim, Report::Claim::Exact);
    EXPECT_EQ(again.rank, 2);
    EXPECT_EQ(factored(*solver, pair(kLarge, kLarge)).rank, 0);
}

TEST_F(LapackSolverTest, Growth)
{
    const auto solver = made();
    const Real s = (std::numeric_limits<Real>::max)() / 1.7;
    const Matrix grown = assemble(2, {{0, 0, 0.65 * s}, {1, 0, s}, {1, 1, -0.65 * s}});
    const Report report = factored(*solver, grown);
    EXPECT_EQ(report.claim, Report::Claim::None);
    EXPECT_TRUE(report.zeros.empty());
    EXPECT_EQ(report.inertia, (Inertia{.positive = 0, .negative = 0, .zero = 0}));
    const Matrix kept = assemble(2, {{0, 0, 1.0}, {1, 0, s}, {1, 1, 1.0}});
    const Report &again = factored(*solver, kept);
    EXPECT_EQ(again.claim, Report::Claim::Exact);
    EXPECT_EQ(again.inertia, (Inertia{.positive = 1, .negative = 1, .zero = 0}));
}

TEST_F(LapackSolverTest, Coupling)
{
    const auto solver = made();
    const Real d = (std::numeric_limits<Real>::max)() / 4.25;
    const Matrix coupled = assemble(4,
                                    {{0, 0, d},
                                     {2, 0, 1.5 * d},
                                     {3, 0, 1.5 * d},
                                     {1, 1, -d},
                                     {2, 1, -1.5 * d},
                                     {3, 1, 1.5 * d},
                                     {2, 2, 1.0},
                                     {3, 3, 1.0}});
    const Report &report = factored(*solver, coupled);
    EXPECT_EQ(report.claim, Report::Claim::None);
    EXPECT_EQ(report.rank, 0);
    EXPECT_TRUE(report.zeros.empty());
}
