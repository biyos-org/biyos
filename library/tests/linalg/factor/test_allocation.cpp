#include "linalg/factor/factor.hpp"

#include "allocations.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "environment.hpp"
#include "linalg/sparse/matrix.hpp"
#include "systems.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace
{

using biyos::Lookup;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::linalg::Hints;
using biyos::linalg::LinearSolver;
using biyos::linalg::Matrix;
using biyos::test::allocations;
using biyos::test::failures;
using biyos::test::indefinite;
using biyos::test::kSizes;
using biyos::test::linalg_env;

constexpr std::size_t kAttempts = 5000;

Matrix indefinite_matrix()
{
    return indefinite(1, kSizes).matrix;
}

void expect_quiet(const Matrix &a, const Hints &hints)
{
    const auto env = linalg_env();
    TimingTree tree;
    const Timing timing{env->stream(), tree};
    const Lookup lookup(env->options());
    for (const std::string &name : env->registry().names<LinearSolver>())
    {
        SCOPED_TRACE(name);
        const auto warm = env->registry().make<LinearSolver>(name, lookup);
        warm->analyse(a.pattern(), hints, timing);
        warm->factor(a.values(), timing);
        const auto solver = env->registry().make<LinearSolver>(name, lookup);
        solver->analyse(a.pattern(), hints, timing);
        const std::size_t first = allocations();
        solver->factor(a.values(), timing);
        solver->factor(a.values(), timing);
        EXPECT_EQ(allocations(), first);
    }
}

void expect_thrown(const Matrix &a, const std::string &name)
{
    const auto env = linalg_env();
    TimingTree tree;
    const Timing timing{env->stream(), tree};
    const Lookup lookup(env->options());
    const auto run = [&]
    {
        const auto solver = env->registry().make<LinearSolver>(name, lookup);
        solver->analyse(a.pattern(), {}, timing);
        solver->factor(a.values(), timing);
    };
    run();
    const std::size_t found = failures(kAttempts, run);
    EXPECT_GT(found, 0U);
    EXPECT_LT(found, kAttempts);
}

}

TEST(AllocationTest, Factor)
{
    expect_quiet(indefinite_matrix(), {});
}

TEST(AllocationTest, Failed)
{
    const Matrix a = indefinite_matrix();
    for (const std::string &name : linalg_env()->registry().names<LinearSolver>())
    {
        SCOPED_TRACE(name);
        expect_thrown(a, name);
    }
}

TEST(AllocationTest, Hinted)
{
    const Matrix a = indefinite_matrix();
    const std::vector<Real> scale(to_size(a.pattern().size()), 2.0);
    expect_quiet(a, {.scale = scale});
}
