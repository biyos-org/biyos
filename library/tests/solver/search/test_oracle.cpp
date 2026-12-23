#include "core/numbers.hpp"
#include "core/stopping/convergence/optgap.hpp"
#include "mixed.hpp"
#include "model/model.hpp"
#include "oracle.hpp"
#include "random.hpp"
#include "rig.hpp"
#include "solver/search/explorer.hpp"
#include "tree/search.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <utility>

namespace
{

using biyos::Real;
using biyos::test::Mixed;
using biyos::test::Oracle;
using biyos::test::Recorder;
using biyos::test::Rig;
using biyos::test::Visit;

constexpr std::uint64_t kModels = 12;

Mixed flipped(Mixed mixed)
{
    for (Real &value : mixed.linear)
    {
        value = -value;
    }
    for (Real &value : mixed.squares)
    {
        value = -value;
    }
    mixed.sense = biyos::ObjectiveSense::Maximize;
    return mixed;
}

Mixed varied(std::uint64_t seed)
{
    biyos::test::Engine engine(seed);
    Mixed mixed = biyos::test::drawn(engine);
    return seed % 2 == 0 ? mixed : flipped(std::move(mixed));
}

void expect_bounds(Rig &rig, Oracle &oracle, const Recorder &recorder)
{
    for (const Visit &visit : recorder.visits)
    {
        const biyos::tree::Evaluation &evaluation = visit.evaluation;
        if (!evaluation.proved || evaluation.outcome == biyos::tree::Outcome::Unresolved)
        {
            continue;
        }
        const Real best = oracle.best(visit.lower, visit.upper);
        if (evaluation.outcome == biyos::tree::Outcome::Infeasible)
        {
            EXPECT_FALSE(std::isfinite(best));
        }
        else if (std::isfinite(best))
        {
            EXPECT_LE(evaluation.bound, best + rig.noise(best));
        }
    }
}

void expect_optimum(Rig &rig, Real best, const biyos::tree::Result &result)
{
    if (!std::isfinite(best))
    {
        EXPECT_FALSE(result.tree.incumbent);
        return;
    }
    ASSERT_TRUE(result.tree.incumbent);
    const Real found = result.tree.incumbent->objective;
    const biyos::stopping::OptimalityGap gap(rig.lookup);
    EXPECT_LE(found, best + gap.allowance(found) + rig.noise(best));
    EXPECT_GE(found, best - rig.noise(best));
}

TEST(OracleTest, Enumerated)
{
    for (std::uint64_t seed = 0; seed < kModels; ++seed)
    {
        SCOPED_TRACE(seed);
        const Mixed mixed = varied(seed);
        Rig rig(biyos::test::built(mixed), {.presolve = seed % 4 < 2});
        biyos::solver::search::Explorer explorer(rig.node,
                                                 rig.env.registry(),
                                                 rig.lookup,
                                                 rig.deadline,
                                                 rig.timing);
        Recorder recorder(explorer);
        biyos::tree::Search search(rig.env.registry(), rig.lookup, rig.node.box());
        const biyos::tree::Result result = search.run(recorder, rig.deadline, rig.timing);
        Oracle oracle(mixed);
        const biyos::tree::Box root = rig.node.box();
        expect_optimum(rig, oracle.best(root.lower(), root.upper()), result);
        expect_bounds(rig, oracle, recorder);
    }
}

}
