#include "adapted.hpp"
#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "pinned.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/pinned.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Env;
using biyos::Evaluation;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::Tolerances;
using biyos::solver::Standing;
using biyos::solver::standing_of;
using biyos::solver::nlp::Problem;
using biyos::test::adapted;
using biyos::test::chained;
using biyos::test::kUnderflow;
using biyos::test::shaped;

Standing standing_at(const Model &model)
{
    Env env;
    const Lookup lookup(env.options());
    Evaluation evaluation(model, env.stream(), env.pool());
    const Problem problem = adapted(model, evaluation, lookup);
    TimingTree tree;
    const Timing timing{env.stream(), tree};
    return standing_of(problem, problem.variable_bounds(), model, Tolerances(lookup), timing);
}

TEST(StandingTest, Sides)
{
    const Standing held = standing_at(shaped(BIYOS_OP_LOG, 1.0, 0.0));
    EXPECT_TRUE(held.met);
    EXPECT_FALSE(held.miss.has_value());
    const Standing lost = standing_at(shaped(BIYOS_OP_LOG, 1.0, -1.0));
    EXPECT_FALSE(lost.met);
    EXPECT_TRUE(lost.miss.has_value());
}

TEST(StandingTest, Defined)
{
    const std::vector<int> root{BIYOS_OP_EXP, BIYOS_OP_NEG, BIYOS_OP_SQRT};
    const Standing within = standing_at(chained(root, -kUnderflow, 1.0, 1.0));
    EXPECT_FALSE(within.met);
    EXPECT_FALSE(within.miss.has_value());
    const Standing beyond = standing_at(chained(root, -kUnderflow, 1.0, -1.0));
    EXPECT_FALSE(beyond.met);
    EXPECT_TRUE(beyond.miss.has_value());
    const Standing open = standing_at(chained(root, -kUnderflow, 1.0, kInfinity));
    EXPECT_TRUE(open.met);
    EXPECT_FALSE(open.miss.has_value());
}

TEST(StandingTest, Empty)
{
    for (const Real upper : {-1.0, 0.0, 1.0})
    {
        SCOPED_TRACE(upper);
        const Standing standing = standing_at(shaped(BIYOS_OP_LOG, -1.0, upper));
        EXPECT_FALSE(standing.met);
        EXPECT_FALSE(standing.miss.has_value());
    }
}

}
