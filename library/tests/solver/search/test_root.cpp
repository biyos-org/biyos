#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "mixed.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "rig.hpp"
#include "solver/search/explorer.hpp"
#include "tolerances.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace
{

using biyos::Real;
using biyos::TerminationStatus;
using biyos::Variable;
using biyos::test::built;
using biyos::test::integer;
using biyos::test::Mixed;
using biyos::test::Rig;

constexpr Real kInfinity = biyos::kInfinity;
constexpr int kLimit = 100;

struct Pin
{
    Mixed mixed;
    Real whole;
};

Mixed::Row row_of(std::vector<Real> linear, Real lower, Real upper)
{
    return {.linear = std::move(linear), .squares = {}, .lower = lower, .upper = upper};
}

Mixed single(Variable column, Real cost, Mixed::Row row)
{
    return {.columns = {column},
            .linear = {cost},
            .squares = {},
            .rows = {std::move(row)},
            .sense = biyos::ObjectiveSense::Minimize};
}

Pin below(Real coefficient, Real side)
{
    return {.mixed =
                single(integer(side, 3.0), 1.0, row_of({coefficient}, -kInfinity, coefficient)),
            .whole = 1.0};
}

Pin above(Real coefficient, Real side)
{
    return {.mixed =
                single(integer(-3.0, side), -1.0, row_of({coefficient}, coefficient, kInfinity)),
            .whole = 1.0};
}

Pin fixed(Real coefficient, Real side)
{
    const Real value = coefficient * side;
    const Real cost = side < 0.5 ? 1.0 : -1.0;
    return {.mixed = single(biyos::test::binary(), cost, row_of({coefficient}, value, value)),
            .whole = std::round(side)};
}

Pin reviewed(Real coefficient, Real side)
{
    return {.mixed =
                single(integer(-2.0, side), 1.0, row_of({coefficient}, coefficient, coefficient)),
            .whole = 1.0};
}

std::vector<Pin> pins()
{
    std::vector<Pin> all = {below(1.0, 1.0000005),
                            above(1.0, 0.9999995),
                            below(0.5, 1.000001),
                            above(0.5, 0.9999995),
                            below(0.0758, 1.0000005),
                            above(0.0758, 0.9999995),
                            fixed(0.5, 0.999998),
                            fixed(1.0, 1e-6)};
    for (const Real coefficient : {1.0, 0.5, 0.0758})
    {
        for (const Real side : {1.000002, 1.000005, 1.00001})
        {
            all.push_back(reviewed(coefficient, side));
        }
    }
    return all;
}

biyos::tree::Result searched(Rig &rig, biyos::solver::search::Explorer &explorer)
{
    biyos::tree::Search search(rig.env.registry(), rig.lookup, rig.node.box());
    return search.run(explorer, rig.deadline, rig.timing);
}

biyos::solver::search::Explorer explorer_of(Rig &rig)
{
    return {rig.node, rig.env.registry(), rig.lookup, rig.deadline, rig.timing};
}

bool found(const biyos::solver::search::Explorer &explorer, std::size_t column, Real whole)
{
    const auto incumbent = explorer.incumbent();
    return column < incumbent.size() && biyos::identical(std::round(incumbent[column]), whole);
}

Mixed chain()
{
    return {.columns = {biyos::test::continuous(0.0, 2.0),
                        biyos::test::continuous(0.0, 2.0),
                        integer(0.0, 5.0)},
            .linear = {0.0, 0.0, -1.0},
            .squares = {},
            .rows = {row_of({1.0, 0.0, 0.0}, 1.0000005, 1.0000005),
                     row_of({0.0, 1.0, 0.0}, 0.9999995, 0.9999995),
                     row_of({1000.0, -1000.0, 1.0}, -kInfinity, 3.0)},
            .sense = biyos::ObjectiveSense::Minimize};
}

Real lowest_side(Real value, const biyos::Tolerances &tolerances)
{
    Real refused = value / 2.0;
    Real accepted = value;
    while (std::nextafter(refused, accepted) < accepted)
    {
        const Real middle = refused + (accepted - refused) / 2.0;
        if (tolerances.satisfies_upper(value, middle))
        {
            accepted = middle;
        }
        else
        {
            refused = middle;
        }
    }
    return accepted;
}

}

TEST(RootTest, Pinned)
{
    const std::vector<Pin> all = pins();
    for (std::size_t k = 0; k < all.size(); ++k)
    {
        for (const bool presolve : {true, false})
        {
            Rig rig(built(all[k].mixed), {.presolve = presolve});
            biyos::solver::search::Explorer explorer = explorer_of(rig);
            const biyos::tree::Result result = searched(rig, explorer);
            EXPECT_TRUE(found(explorer, 0, all[k].whole))
                << "pin " << k << " presolve " << presolve;
        }
    }
}

TEST(RootTest, Chain)
{
    Rig rig(built(chain()), {.limit = kLimit});
    const std::optional<biyos::tree::Box> box = rig.node.box();
    ASSERT_TRUE(box);
    EXPECT_TRUE(biyos::identical(box->upper()[2], 3.0));
    biyos::solver::search::Explorer explorer = explorer_of(rig);
    const biyos::tree::Result result = searched(rig, explorer);
    const bool global = result.report.claim == biyos::Claim::Global;
    EXPECT_TRUE(!global || found(explorer, 2, 3.0));
}

TEST(RootTest, Exact)
{
    const Mixed near = single(integer(0.0, 5.0), 1.0, row_of({1.0}, 2.000003, kInfinity));
    Rig rig(built(near));
    ASSERT_FALSE(rig.tolerances.satisfies_lower(2.0, 2.000003));
    const std::optional<biyos::tree::Box> box = rig.node.box();
    ASSERT_TRUE(box);
    EXPECT_TRUE(biyos::identical(box->lower()[0], 3.0));
}

TEST(RootTest, Rounding)
{
    const Real side = lowest_side(2.0, biyos::test::default_tolerances());
    const Mixed edge = single(integer(0.0, 3.0), -1.0, row_of({1.0}, -kInfinity, side));
    for (const bool presolve : {true, false})
    {
        Rig rig(built(edge), {.presolve = presolve});
        ASSERT_TRUE(rig.tolerances.satisfies_upper(2.0, side));
        biyos::solver::search::Explorer explorer = explorer_of(rig);
        const biyos::tree::Result result = searched(rig, explorer);
        EXPECT_TRUE(found(explorer, 0, 2.0));
    }
}

TEST(RootTest, Between)
{
    const Mixed between{.columns = {integer(0.0, 3.0)},
                        .linear = {1.0},
                        .squares = {},
                        .rows = {row_of({1.0}, 1.4, kInfinity), row_of({1.0}, -kInfinity, 1.6)},
                        .sense = biyos::ObjectiveSense::Minimize};
    for (const bool presolve : {true, false})
    {
        Rig rig(built(between), {.presolve = presolve});
        biyos::solver::search::Explorer explorer = explorer_of(rig);
        const biyos::tree::Result result = searched(rig, explorer);
        EXPECT_EQ(result.report.status, TerminationStatus::Infeasible);
        EXPECT_EQ(result.report.claim, biyos::Claim::Global);
        EXPECT_FALSE(result.tree.incumbent);
    }
}
