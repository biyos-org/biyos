#include "allocations.hpp"
#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "environment.hpp"
#include "model/model.hpp"
#include "relax/convexity.hpp"
#include "relax/extended/relaxation.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <memory>
#include <vector>

using biyos::Constraint;
using biyos::Deadline;
using biyos::Env;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::Offset;
using biyos::QuadraticTerm;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::Variable;
using biyos::VariableKind;
using biyos::relax::Convexity;
using biyos::relax::Relaxation;
using biyos::relax::relaxation_of;
using biyos::test::allocations;
using biyos::test::failures;
using biyos::test::linalg_env;

namespace
{

constexpr std::size_t kAttempts = 5000;
constexpr std::size_t kNodes = 16;
constexpr Variable kColumn{.kind = VariableKind::Continuous, .lower = -1.0, .upper = 1.0};
constexpr std::array<Offset, 2> kNone{0, 0};

Model disc()
{
    constexpr std::array<Offset, 2> kStarts{0, 4};
    const std::vector<QuadraticTerm> terms{
        {.row = 0, .column = 0, .coefficient = 1.0},
        {.row = 0, .column = 1, .coefficient = 0.5},
        {.row = 1, .column = 1, .coefficient = 1.0},
        {.row = 2, .column = 2, .coefficient = 0.0},
    };
    Model model;
    model.add_variables(std::array{kColumn, kColumn, kColumn});
    model.add_functions(std::array{0.0}, kNone, {});
    model.add_quadratic_terms(std::array<Index, 1>{0}, kStarts, terms);
    model.add_constraints(std::array{Constraint{.function = 0, .lower = -1.0, .upper = 1.0}});
    return model;
}

Model bilinear()
{
    Model model;
    model.add_variables(std::array{kColumn, kColumn});
    model.add_functions(std::array{0.0}, kNone, {});
    const Offset x = model.add_variable_node(0);
    const Offset y = model.add_variable_node(1);
    const Offset form = model.add_node(BIYOS_OP_SUM, std::array{x, y}, std::array{1.0, 1.0, 1.0});
    const Offset cross = model.add_node(BIYOS_OP_PROD, std::array{form, x}, std::array{1.0});
    const Offset square = model.add_node(BIYOS_OP_CPOW, std::array{form}, std::array{2.0});
    const std::array terms{cross, square};
    const Offset root = model.add_node(BIYOS_OP_SUM, terms, std::array{0.0, 1.0, 1.0});
    model.attach_expressions(std::array<Index, 1>{0}, std::array{root});
    model.add_constraints(std::array{Constraint{.function = 0, .lower = 1.0, .upper = 1.0}});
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

TEST(AllocationTest, Relaxation)
{
    const std::unique_ptr<Env> env = linalg_env();
    TimingTree tree;
    tree.reserve(kNodes);
    const Timing timing{env->stream(), tree};
    Relaxation relaxation =
        relaxation_of(bilinear(), env->registry(), Lookup(env->options()), timing);
    ASSERT_EQ(relaxation.layout().products.size(), 2U);
    const std::array<Real, 2> lower{0.0, 0.5};
    const std::array<Real, 2> upper{0.5, 0.5};
    const std::array<Real, 2> infinite{kInfinity, kInfinity};
    const std::size_t first = allocations();
    relaxation.update(lower, upper, timing);
    relaxation.update(lower, infinite, timing);
    relaxation.update(lower, upper, timing);
    EXPECT_EQ(allocations(), first);
}
