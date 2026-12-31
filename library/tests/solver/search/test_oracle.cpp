#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/stopping/convergence/optgap.hpp"
#include "core/stopping/stopping.hpp"
#include "mixed.hpp"
#include "model/model.hpp"
#include "oracle.hpp"
#include "random.hpp"
#include "rig.hpp"
#include "solver/search/explorer.hpp"
#include "tree/search.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Real;
using biyos::test::expect_accepted;
using biyos::test::Mixed;
using biyos::test::Oracle;
using biyos::test::Recorder;
using biyos::test::Rig;
using biyos::test::Visit;

struct Region
{
    std::vector<Real> lower;
    std::vector<Real> upper;
};

constexpr std::uint64_t kModels = 24;
constexpr std::uint64_t kNearInteger = 243;
constexpr int kProved = 21;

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
    if (seed % 3 == 1)
    {
        biyos::test::add_equality(engine, mixed);
    }
    if (seed % 3 == 2)
    {
        biyos::test::add_free(engine, mixed);
    }
    return seed % 2 == 0 ? mixed : flipped(std::move(mixed));
}

Mixed curved(std::uint64_t seed)
{
    biyos::test::Engine engine(seed);
    Mixed mixed = biyos::test::drawn(engine);
    biyos::test::add_curves(engine, mixed);
    return seed % 2 == 0 ? mixed : flipped(std::move(mixed));
}

Region whole_of(const Mixed &mixed)
{
    Region whole;
    for (const biyos::Variable &column : mixed.columns)
    {
        whole.lower.push_back(column.lower);
        whole.upper.push_back(column.upper);
    }
    return whole;
}

Region region_of(const Visit &visit, const biyos::tree::Box &root, const Mixed &mixed)
{
    Region region = whole_of(mixed);
    for (std::size_t j = 0; j < mixed.columns.size(); ++j)
    {
        if (!biyos::identical(visit.lower[j], root.lower()[j]))
        {
            region.lower[j] = visit.lower[j];
        }
        if (!biyos::identical(visit.upper[j], root.upper()[j]))
        {
            region.upper[j] = visit.upper[j];
        }
    }
    return region;
}

struct Explored
{
    Explored(Mixed drawn, bool presolve)
        : mixed(std::move(drawn)), rig(biyos::test::built(mixed), {.presolve = presolve}),
          explorer(rig.node, rig.env.registry(), rig.lookup, rig.deadline, rig.timing),
          recorder(explorer), search(rig.env.registry(), rig.lookup, rig.node.box()),
          result(search.run(recorder, rig.deadline, rig.timing)),
          oracle(mixed, {.presolve = !presolve})
    {
    }

    Mixed mixed;
    Rig rig;
    biyos::solver::search::Explorer explorer;
    Recorder recorder;
    biyos::tree::Search search;
    biyos::tree::Result result;
    Oracle oracle;
};

void expect_bounds(Explored &explored)
{
    Rig &rig = explored.rig;
    for (const Visit &visit : explored.recorder.visits)
    {
        const biyos::tree::Evaluation &evaluation = visit.evaluation;
        const Region region = region_of(visit, rig.node.box().value(), explored.mixed);
        const Real best = explored.oracle.best(region.lower, region.upper);
        if (!std::isfinite(best))
        {
            continue;
        }
        const Real highest = best + rig.noise(best);
        EXPECT_LE(evaluation.exact, highest);
        if (evaluation.proved && evaluation.outcome != biyos::tree::Outcome::Unresolved)
        {
            EXPECT_LE(evaluation.bound, highest);
        }
    }
}

void expect_optimum(Explored &explored)
{
    Rig &rig = explored.rig;
    const Region whole = whole_of(explored.mixed);
    const Real best = explored.oracle.best(whole.lower, whole.upper);
    const std::optional<biyos::stopping::Incumbent> &incumbent = explored.result.tree.incumbent;
    if (!std::isfinite(best))
    {
        EXPECT_FALSE(incumbent);
        return;
    }
    ASSERT_TRUE(incumbent);
    const Real found = incumbent->objective;
    const biyos::stopping::OptimalityGap gap(rig.lookup);
    EXPECT_LE(found, best + gap.allowance(found) + rig.noise(best));
    EXPECT_GE(found, explored.oracle.floor(whole.lower, whole.upper));
    expect_accepted(rig, explored.mixed, explored.explorer.incumbent(), found);
}

void explore(std::uint64_t seed)
{
    SCOPED_TRACE(seed);
    Explored explored(varied(seed), seed % 4 < 2);
    expect_optimum(explored);
    expect_bounds(explored);
}

TEST(OracleTest, Enumerated)
{
    for (std::uint64_t seed = 0; seed < kModels; ++seed)
    {
        explore(seed);
    }
}

TEST(OracleTest, NearInteger)
{
    explore(kNearInteger);
}

TEST(OracleTest, Curved)
{
    int proved = 0;
    for (std::uint64_t seed = 0; seed < kModels; ++seed)
    {
        SCOPED_TRACE(seed);
        Explored explored(curved(seed), seed % 4 < 2);
        expect_bounds(explored);
        if (explored.result.report.claim == biyos::Claim::Global)
        {
            expect_optimum(explored);
            ++proved;
        }
    }
    EXPECT_GE(proved, kProved);
}

}
