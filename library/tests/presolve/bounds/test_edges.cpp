#include "candidates.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "lines.hpp"
#include "presolve/bounds/edges.hpp"
#include "presolve/bounds/side.hpp"
#include "presolve/matrix.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <optional>

namespace
{

using biyos::Band;
using biyos::identical;
using biyos::kInfinity;
using biyos::Real;
using biyos::Tolerances;
using biyos::presolve::accept;
using biyos::presolve::band_within;
using biyos::presolve::Candidates;
using biyos::presolve::Column;
using biyos::presolve::confine;
using biyos::presolve::farthest;
using biyos::presolve::inside;
using biyos::presolve::Limits;
using biyos::presolve::narrower;
using biyos::presolve::Range;
using biyos::presolve::Side;
using biyos::test::boxed;
using biyos::test::candidate_at;

constexpr Real kFeastol = 1e-6;
constexpr Real kRounding = 1e-15;
constexpr Band kBand{.absolute = kFeastol, .relative = kFeastol};

Range open()
{
    return {.lower = -kInfinity, .upper = kInfinity};
}

Column column_of(Real lower, Real upper, Band band)
{
    return {boxed(lower, upper, band), open(), false};
}

Candidates lower_at(Real value, Real slack)
{
    return {candidate_at(Side::Lower, value, slack, kRounding), std::nullopt};
}

Candidates upper_at(Real value, Real slack)
{
    return {std::nullopt, candidate_at(Side::Upper, value, slack, kRounding)};
}

class EdgeTest : public testing::Test
{
  protected:
    const Tolerances tolerances = biyos::test::tolerances_at(kFeastol);
};

}

TEST_F(EdgeTest, AcceptLower)
{
    Range edges = open();
    EXPECT_TRUE(accept(edges, lower_at(2.0, 0.5)));
    EXPECT_TRUE(identical(edges.lower, 2.0 - (0.5 - kRounding)));
    EXPECT_TRUE(identical(edges.upper, kInfinity));
}

TEST_F(EdgeTest, AcceptUpper)
{
    Range edges = open();
    EXPECT_TRUE(accept(edges, upper_at(2.0, 0.5)));
    EXPECT_TRUE(identical(edges.upper, 2.0 + (0.5 - kRounding)));
    EXPECT_TRUE(identical(edges.lower, -kInfinity));
}

TEST_F(EdgeTest, AcceptInward)
{
    Range edges = open();
    ASSERT_TRUE(accept(edges, lower_at(2.0, 0.5)));
    const Real edge = edges.lower;
    EXPECT_FALSE(accept(edges, lower_at(1.0, 0.1)));
    EXPECT_TRUE(identical(edges.lower, edge));
    EXPECT_TRUE(accept(edges, lower_at(1.9, 0.01)));
    EXPECT_TRUE(identical(edges.lower, 1.9 - (0.01 - kRounding)));
}

TEST_F(EdgeTest, AcceptNone)
{
    Range edges = open();
    EXPECT_FALSE(accept(edges, Candidates{}));
    EXPECT_TRUE(identical(edges.lower, -kInfinity));
    EXPECT_TRUE(identical(edges.upper, kInfinity));
}

TEST_F(EdgeTest, ConfineLower)
{
    Range extent = open();
    EXPECT_TRUE(confine(extent, lower_at(2.0, 0.5)));
    EXPECT_TRUE(identical(extent.lower, 2.0 - (0.5 + kRounding)));
    EXPECT_TRUE(identical(extent.upper, kInfinity));
}

TEST_F(EdgeTest, ConfineUpper)
{
    Range extent = open();
    EXPECT_TRUE(confine(extent, upper_at(2.0, 0.5)));
    EXPECT_TRUE(identical(extent.upper, 2.0 + (0.5 + kRounding)));
    EXPECT_TRUE(identical(extent.lower, -kInfinity));
}

TEST_F(EdgeTest, ConfineInward)
{
    Range extent = open();
    ASSERT_TRUE(confine(extent, upper_at(2.0, 0.5)));
    const Real edge = extent.upper;
    EXPECT_FALSE(confine(extent, upper_at(3.0, 0.1)));
    EXPECT_TRUE(identical(extent.upper, edge));
    EXPECT_TRUE(confine(extent, upper_at(2.1, 0.01)));
    EXPECT_TRUE(identical(extent.upper, 2.1 + (0.01 + kRounding)));
}

TEST_F(EdgeTest, ConfineOpen)
{
    Range extent = open();
    EXPECT_FALSE(confine(extent, upper_at(2.0, kInfinity)));
    EXPECT_TRUE(identical(extent.upper, kInfinity));
    EXPECT_FALSE(confine(extent, Candidates{}));
}

TEST_F(EdgeTest, ConfineBeyondEdges)
{
    Range edges = open();
    Range extent = open();
    ASSERT_TRUE(accept(edges, lower_at(2.0, 0.5)));
    ASSERT_TRUE(confine(extent, lower_at(2.0, 0.5)));
    EXPECT_LT(extent.lower, edges.lower);
}

TEST_F(EdgeTest, FarthestExtent)
{
    Column column = column_of(0.0, 10.0, kBand);
    column.extent = {.lower = 1.0, .upper = 3.0};
    EXPECT_TRUE(identical(farthest(column, 2.5, tolerances), 1.5));
    EXPECT_TRUE(identical(farthest(column, 1.5, tolerances), 1.5));
}

TEST_F(EdgeTest, FarthestBox)
{
    const Column column = column_of(0.0, 10.0, kBand);
    const Real upper = tolerances.accepted(0.0, 10.0, kBand).upper;
    EXPECT_TRUE(identical(farthest(column, 2.0, tolerances), upper - 2.0));
    EXPECT_GE(upper, 10.0 + tolerances.allowance(10.0, kBand));
}

TEST_F(EdgeTest, FarthestOutside)
{
    Column column = column_of(0.0, 10.0, kBand);
    column.extent = {.lower = 1.0, .upper = 3.0};
    EXPECT_TRUE(identical(farthest(column, 4.0, tolerances), 3.0));
}

TEST_F(EdgeTest, FarthestOpen)
{
    const Column column = column_of(-kInfinity, kInfinity, kBand);
    EXPECT_TRUE(identical(farthest(column, 0.0, tolerances), kInfinity));
}

TEST_F(EdgeTest, BoxRoom)
{
    const Limits limits = boxed(0.0, 10.0, kBand);
    const Band band = band_within(limits, tolerances);
    EXPECT_TRUE(identical(band.absolute, tolerances.allowance(0.0, kBand)));
    EXPECT_TRUE(identical(band.relative, 0.0));
}

TEST_F(EdgeTest, EdgeRoom)
{
    Limits limits = boxed(0.0, 10.0, kBand);
    limits.bounds.lower = 1.0;
    limits.edges.lower = 1.0 - 3e-7;
    const Band band = band_within(limits, tolerances);
    EXPECT_TRUE(identical(band.absolute, limits.bounds.lower - limits.edges.lower));
}

TEST_F(EdgeTest, PassedSource)
{
    Limits limits = boxed(0.0, kInfinity, kBand);
    ASSERT_TRUE(accept(limits.edges, lower_at(2.0, 1.0)));
    ASSERT_TRUE(accept(limits.edges, lower_at(1.9, 0.01)));
    limits.bounds.lower = 2.0;
    const Band band = band_within(limits, tolerances);
    EXPECT_TRUE(identical(band.absolute, 2.0 - (1.9 - (0.01 - kRounding))));
}

TEST_F(EdgeTest, Unbounded)
{
    const Limits limits = boxed(-kInfinity, kInfinity, kBand);
    EXPECT_TRUE(identical(band_within(limits, tolerances).absolute, kInfinity));
    EXPECT_FALSE(narrower({.absolute = 0.0, .relative = 0.0}, limits, tolerances));
}

TEST_F(EdgeTest, Narrower)
{
    const Limits limits = boxed(0.0, 10.0, kBand);
    EXPECT_TRUE(narrower({.absolute = kFeastol / 2.0, .relative = 0.0}, limits, tolerances));
    EXPECT_FALSE(narrower({.absolute = 1e-3, .relative = 0.0}, limits, tolerances));
}

TEST_F(EdgeTest, Inside)
{
    Limits limits = boxed(0.0, 10.0, kBand);
    limits.edges = {.lower = 1.0, .upper = 2.0};
    EXPECT_TRUE(inside(limits, 1.0));
    EXPECT_TRUE(inside(limits, 2.0));
    EXPECT_FALSE(inside(limits, std::nextafter(1.0, 0.0)));
    EXPECT_FALSE(inside(limits, std::nextafter(2.0, 3.0)));
}

TEST_F(EdgeTest, InsideBox)
{
    const Limits limits = boxed(0.0, 1.0, kBand);
    EXPECT_TRUE(inside(limits, 1.0));
    EXPECT_FALSE(inside(limits, 1.0 + kFeastol / 2.0));
    EXPECT_FALSE(inside(limits, -kFeastol / 2.0));
}
