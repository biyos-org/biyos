#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/stopping/convergence/optgap.hpp"
#include "mixed.hpp"
#include "model/kinds.hpp"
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
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Band;
using biyos::Real;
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

void expect_bounds(Rig &rig, Oracle &oracle, const Mixed &mixed, const Recorder &recorder)
{
    for (const Visit &visit : recorder.visits)
    {
        const biyos::tree::Evaluation &evaluation = visit.evaluation;
        if (!evaluation.proved || evaluation.outcome == biyos::tree::Outcome::Unresolved)
        {
            continue;
        }
        const Region region = region_of(visit, rig.node.box().value(), mixed);
        const Real best = oracle.best(region.lower, region.upper);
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

Real row_value(const Mixed::Row &row, std::span<const Real> x)
{
    Real value = 0.0;
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        value += row.linear[j] * x[j];
        value += row.squares.empty() ? 0.0 : row.squares[j] * x[j] * x[j];
    }
    return value;
}

void expect_accepted(Rig &rig, const Mixed &mixed, std::span<const Real> x, Real found)
{
    ASSERT_EQ(x.size(), mixed.columns.size());
    EXPECT_TRUE(biyos::identical(found, rig.problem.objective(x)));
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        const biyos::Variable &column = mixed.columns[j];
        EXPECT_TRUE(biyos::holds(column.kind, x[j], rig.tolerances));
        EXPECT_TRUE(rig.tolerances.satisfies(x[j], column.lower, column.upper, Band{}));
    }
    for (const Mixed::Row &row : mixed.rows)
    {
        const Real value = row_value(row, x);
        EXPECT_TRUE(rig.tolerances.satisfies(value, row.lower, row.upper, Band{}));
    }
}

void expect_optimum(Rig &rig,
                    Oracle &oracle,
                    const Mixed &mixed,
                    std::span<const Real> incumbent,
                    const biyos::tree::Result &result)
{
    const Region whole = whole_of(mixed);
    const Real best = oracle.best(whole.lower, whole.upper);
    if (!std::isfinite(best))
    {
        EXPECT_FALSE(result.tree.incumbent);
        return;
    }
    ASSERT_TRUE(result.tree.incumbent);
    const Real found = result.tree.incumbent->objective;
    const biyos::stopping::OptimalityGap gap(rig.lookup);
    EXPECT_LE(found, best + gap.allowance(found) + rig.noise(best));
    expect_accepted(rig, mixed, incumbent, found);
}

void explore(std::uint64_t seed)
{
    SCOPED_TRACE(seed);
    const Mixed mixed = varied(seed);
    const bool presolve = seed % 4 < 2;
    Rig rig(biyos::test::built(mixed), {.presolve = presolve});
    biyos::solver::search::Explorer explorer(rig.node,
                                             rig.env.registry(),
                                             rig.lookup,
                                             rig.deadline,
                                             rig.timing);
    Recorder recorder(explorer);
    biyos::tree::Search search(rig.env.registry(), rig.lookup, rig.node.box());
    const biyos::tree::Result result = search.run(recorder, rig.deadline, rig.timing);
    Oracle oracle(mixed, {.presolve = !presolve});
    expect_optimum(rig, oracle, mixed, explorer.incumbent(), result);
    expect_bounds(rig, oracle, mixed, recorder);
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

}
