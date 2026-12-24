#include "allocations.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "environment.hpp"
#include "model/model.hpp"
#include "relax/convexity.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <memory>
#include <vector>

using biyos::Constraint;
using biyos::Deadline;
using biyos::Env;
using biyos::Index;
using biyos::Lookup;
using biyos::Model;
using biyos::Offset;
using biyos::QuadraticTerm;
using biyos::TimingTree;
using biyos::Variable;
using biyos::VariableKind;
using biyos::relax::Convexity;
using biyos::test::failures;
using biyos::test::linalg_env;

namespace
{

constexpr std::size_t kAttempts = 5000;

Model disc()
{
    constexpr Variable kColumn{.kind = VariableKind::Continuous, .lower = -1.0, .upper = 1.0};
    constexpr std::array<Offset, 2> kNone{0, 0};
    constexpr std::array<Offset, 2> kStarts{0, 2};
    const std::vector<QuadraticTerm> squares{
        {.row = 0, .column = 0, .coefficient = 1.0},
        {.row = 1, .column = 1, .coefficient = 1.0},
    };
    Model model;
    model.add_variables(std::array{kColumn, kColumn});
    model.add_functions(std::array{0.0}, kNone, {});
    model.add_quadratic_terms(std::array<Index, 1>{0}, kStarts, squares);
    model.add_constraints(std::array{Constraint{.function = 0, .lower = -1.0, .upper = 1.0}});
    return model;
}

bool convex_above(const Model &model, Env &env)
{
    TimingTree tree;
    const Lookup lookup(env.options());
    const Deadline deadline(lookup, env.clock(), env.interrupt());
    const Convexity convexity(model, env.registry(), lookup, {env.stream(), tree}, deadline);
    return convexity.sides(0).upper;
}

}

TEST(AllocationTest, Convexity)
{
    const Model model = disc();
    const std::unique_ptr<Env> env = linalg_env();
    ASSERT_TRUE(convex_above(model, *env));
    bool proved = false;
    const std::size_t found = failures(kAttempts, [&] { proved = convex_above(model, *env); });
    EXPECT_GT(found, 0U);
    EXPECT_LT(found, kAttempts);
    EXPECT_TRUE(proved);
}
