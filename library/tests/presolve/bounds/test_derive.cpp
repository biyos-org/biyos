#include "candidates.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "lines.hpp"
#include "model/model.hpp"
#include "presolve/bounds/derive.hpp"
#include "presolve/bounds/side.hpp"
#include "presolve/matrix.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <limits>
#include <optional>

namespace
{

using biyos::Band;
using biyos::identical;
using biyos::Index;
using biyos::kEpsilon;
using biyos::kInfinity;
using biyos::kLargest;
using biyos::Model;
using biyos::Noisy;
using biyos::Real;
using biyos::Tolerances;
using biyos::presolve::Candidate;
using biyos::presolve::Candidates;
using biyos::presolve::candidates_of;
using biyos::presolve::Derived;
using biyos::presolve::kNone;
using biyos::presolve::Limits;
using biyos::presolve::Matrix;
using biyos::presolve::meet;
using biyos::presolve::Outcome;
using biyos::presolve::Reach;
using biyos::presolve::Relation;
using biyos::presolve::Side;
using biyos::presolve::tighten;
using biyos::test::candidate_at;
using biyos::test::column;
using biyos::test::Line;
using biyos::test::model_of;
using biyos::test::tolerances_at;

constexpr Real kFeastol = 1e-6;
constexpr Real kRounding = 1e-15;
constexpr Real kSlack = 1e-14;
constexpr Band kBand{.absolute = kFeastol, .relative = kFeastol};

Limits box(Real lower, Real upper)
{
    return biyos::test::boxed(lower, upper, kBand);
}

Candidate at_lower(Real value, Real slack)
{
    return candidate_at(Side::Lower, value, slack, kRounding);
}

Candidate at_upper(Real value, Real slack)
{
    return candidate_at(Side::Upper, value, slack, kRounding);
}

Relation shifted(Real shift)
{
    return {.constant = {.value = 3.0, .noise = 0.0},
            .coefficient = 2.0,
            .shift = {.value = shift, .noise = 0.0},
            .chained = 0.0,
            .bounds = {.lower = 5.0, .upper = kInfinity, .band = kBand}};
}

Relation mismatched(Real mismatch)
{
    Relation relation = shifted(0.0);
    relation.mismatch = mismatch;
    return relation;
}

Real shifted_noise()
{
    const Real unit = 2.0 * kEpsilon;
    return unit * 2.0 + unit * tolerances_at(kFeastol).allowance(5.0, kBand);
}

Model pinned_row()
{
    const std::array columns{column(2.0, 2.0),
                             column(-3.0, -3.0),
                             column(0.5, 0.5),
                             column(0.0, 10.0)};
    const std::array lines{Line{.constant = 1.0,
                                .terms = {{.variable = 0, .coefficient = 3.0},
                                          {.variable = 1, .coefficient = 2.0},
                                          {.variable = 2, .coefficient = -4.0},
                                          {.variable = 3, .coefficient = 1.0}},
                                .lower = 0.0,
                                .upper = 1.0}};
    return model_of(columns, lines);
}

Model cancelling()
{
    const std::array columns{column(1.0, 1.0), column(1e16, 1e16), column(-1e16, -1e16)};
    const std::array lines{Line{.constant = 0.0,
                                .terms = {{.variable = 0, .coefficient = 1.0},
                                          {.variable = 1, .coefficient = 1.0},
                                          {.variable = 2, .coefficient = 1.0}},
                                .lower = 0.0,
                                .upper = 0.0}};
    return model_of(columns, lines);
}

Matrix booked(const Model &model, std::span<const Index> order)
{
    Matrix matrix(model);
    for (const Index j : order)
    {
        matrix.book(j);
    }
    return matrix;
}

}

TEST(DerivationTest, Unbooked)
{
    const Matrix matrix(pinned_row());
    const std::optional<Noisy> constant = biyos::presolve::constant_of(matrix, 0);
    ASSERT_TRUE(constant.has_value());
    EXPECT_TRUE(identical(constant->value, 1.0));
    EXPECT_TRUE(identical(constant->noise, 0.0));
}

TEST(DerivationTest, Constant)
{
    const Matrix matrix = booked(pinned_row(), std::array<Index, 3>{0, 1, 2});
    const std::optional<Noisy> constant = biyos::presolve::constant_of(matrix, 0);
    ASSERT_TRUE(constant.has_value());
    EXPECT_TRUE(identical(constant->value, -1.0));
    EXPECT_TRUE(identical(constant->noise, 45.0 * kEpsilon));
}

TEST(DerivationTest, PinOrder)
{
    const Matrix ordered = booked(cancelling(), std::array<Index, 3>{0, 1, 2});
    const Matrix shuffled = booked(cancelling(), std::array<Index, 3>{2, 0, 1});
    const std::optional<Noisy> first = biyos::presolve::constant_of(ordered, 0);
    const std::optional<Noisy> second = biyos::presolve::constant_of(shuffled, 0);
    ASSERT_TRUE(first.has_value() && second.has_value());
    EXPECT_TRUE(identical(first->value, 0.0));
    EXPECT_TRUE(identical(first->value, second->value));
    EXPECT_TRUE(identical(first->noise, second->noise));
}

TEST(DerivationTest, Overflow)
{
    const std::array columns{column(1e300, 1e300)};
    const std::array lines{Line{.constant = 0.0,
                                .terms = {{.variable = 0, .coefficient = 1e10}},
                                .lower = 0.0,
                                .upper = 0.0}};
    const Matrix matrix = booked(model_of(columns, lines), std::array<Index, 1>{0});
    EXPECT_FALSE(biyos::presolve::constant_of(matrix, 0).has_value());
}

TEST(DerivationTest, SizeOverflow)
{
    const std::array columns{column(1e300, 1e300), column(1e300, 1e300)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1e8}, {.variable = 1, .coefficient = -1e8}},
             .lower = 0.0,
             .upper = 0.0}};
    const Matrix matrix = booked(model_of(columns, lines), std::array<Index, 2>{0, 1});
    EXPECT_FALSE(biyos::presolve::constant_of(matrix, 0).has_value());
}

TEST(DerivationTest, Chained)
{
    const Matrix matrix = booked(pinned_row(), std::array<Index, 3>{0, 1, 2});
    const Tolerances tolerances = tolerances_at(kFeastol);
    EXPECT_NEAR(biyos::presolve::chained_of(matrix, 0, tolerances), 16e-6, 1e-20);
}

TEST(DerivationTest, ChainedUnbooked)
{
    const Matrix matrix(pinned_row());
    EXPECT_TRUE(identical(biyos::presolve::chained_of(matrix, 0, tolerances_at(kFeastol)), 0.0));
}

TEST(DerivationTest, Spread)
{
    const Matrix matrix = booked(pinned_row(), std::array<Index, 3>{0, 1, 2});
    const Real spread = biyos::presolve::spread_of(matrix, 0, tolerances_at(kFeastol));
    EXPECT_GE(spread, 16e-6);
    EXPECT_NEAR(spread, 16e-6, 1e-14);
}

TEST(DerivationTest, SpreadRounding)
{
    const std::array columns{column(0.0, 0.0)};
    const std::array lines{Line{.constant = 0.0,
                                .terms = {{.variable = 0, .coefficient = 1.0}},
                                .lower = 0.0,
                                .upper = 0.0}};
    const Matrix matrix = booked(model_of(columns, lines), std::array<Index, 1>{0});
    const Tolerances tolerances = tolerances_at(kFeastol);
    const Real farthest = tolerances.accepted(0.0, 0.0, Band{}).upper;
    EXPECT_GT(biyos::presolve::spread_of(matrix, 0, tolerances), farthest);
}

TEST(DerivationTest, SpreadUnbooked)
{
    const Matrix matrix(pinned_row());
    EXPECT_TRUE(identical(biyos::presolve::spread_of(matrix, 0, tolerances_at(kFeastol)), 0.0));
}

TEST(DerivationTest, Reach)
{
    const Reach reach = biyos::presolve::reach_of(1e-6, 2e-6, 1e-16, 2.0);
    EXPECT_NEAR(reach.radius, (1e-6 - 1e-16) / 2.0, 1e-22);
    EXPECT_NEAR(reach.full, (3e-6 + 1e-16) / 2.0, 1e-22);
    EXPECT_TRUE(identical(biyos::presolve::reach_of(1e-16, 0.0, 1e-15, 1.0).radius, 0.0));
}

TEST(DerivationTest, Radius)
{
    constexpr Real kScale = 2.089953750819294;
    const Relation relation{.constant = {.value = 0.0, .noise = 0.0},
                            .coefficient = kScale,
                            .shift = {.value = 0.0, .noise = 0.0},
                            .chained = 0.0,
                            .bounds = {.lower = 0.0, .upper = kInfinity, .band = Band{}}};
    const Tolerances tolerances = tolerances_at(kFeastol);
    const std::optional<Candidates> candidates = candidates_of(relation, tolerances);
    ASSERT_TRUE(candidates.has_value() && candidates->front().has_value());
    const Real radius = candidates->front()->derived.reach.radius;
    EXPECT_LE(kScale * radius, tolerances.allowance(0.0, Band{}));
}

TEST(DerivationTest, Thin)
{
    constexpr Real kCoefficient = 2.0;
    const Tolerances tolerances = tolerances_at(kFeastol);
    const Real allowance = tolerances.allowance(0.0, Band{});
    Relation relation{.constant = {.value = 0.0, .noise = 0.49 * allowance},
                      .coefficient = kCoefficient,
                      .shift = {.value = 0.0, .noise = 0.0},
                      .chained = 0.0,
                      .bounds = {.lower = 0.0, .upper = kInfinity, .band = Band{}}};
    EXPECT_TRUE(candidates_of(relation, tolerances).has_value());
    relation.constant.noise = 0.51 * allowance;
    EXPECT_FALSE(candidates_of(relation, tolerances).has_value());
}

TEST(DerivationTest, Largest)
{
    const Relation relation{.constant = {.value = 0.0, .noise = 0.0},
                            .coefficient = 3.0,
                            .shift = {.value = 0.0, .noise = 0.0},
                            .chained = 0.0,
                            .bounds = {.lower = -kInfinity, .upper = kLargest, .band = Band{}}};
    const std::optional<Candidates> candidates = candidates_of(relation, tolerances_at(kFeastol));
    ASSERT_TRUE(candidates.has_value() && candidates->back().has_value());
    EXPECT_TRUE(identical(candidates->back()->derived.value, kLargest / 3.0));
}

TEST(DerivationTest, Outward)
{
    const Relation relation{.constant = {.value = 0.0, .noise = 1e-7},
                            .coefficient = 2.0,
                            .shift = {.value = 0.0, .noise = 0.0},
                            .chained = 0.0,
                            .spread = 1e-3,
                            .bounds = {.lower = -kInfinity, .upper = 1.0, .band = Band{}}};
    const Tolerances tolerances = tolerances_at(kFeastol);
    const std::optional<Candidates> candidates = candidates_of(relation, tolerances);
    ASSERT_TRUE(candidates.has_value() && candidates->back().has_value());
    const Derived &derived = candidates->back()->derived;
    const Real slack = tolerances.accepted(-kInfinity, 1.0, Band{}).upper - 1.0;
    const Real width = (slack + 1e-7 + 1e-3) / 2.0;
    EXPECT_GE(derived.outward, width + kEpsilon);
    EXPECT_NEAR(derived.outward, width, 1e-15);
    EXPECT_GT(derived.outward, derived.reach.full);
}

TEST(DerivationTest, OutwardOpen)
{
    const Relation relation{.constant = {.value = 0.0, .noise = 0.0},
                            .coefficient = 1.0,
                            .shift = {.value = 0.0, .noise = 0.0},
                            .chained = 0.0,
                            .bounds = {.lower = 0.0, .upper = kInfinity, .band = Band{}}};
    const std::optional<Candidates> candidates = candidates_of(relation, tolerances_at(kFeastol));
    ASSERT_TRUE(candidates.has_value() && candidates->front().has_value());
    EXPECT_TRUE(identical(candidates->front()->derived.outward, kInfinity));
    EXPECT_TRUE(std::isfinite(candidates->front()->derived.reach.full));
}

TEST(DerivationTest, Given)
{
    const Noisy given = biyos::presolve::given_of(5.0, Band{}, tolerances_at(kFeastol));
    EXPECT_TRUE(identical(given.value, 5.0));
    EXPECT_NEAR(given.noise, 5e-6, 1e-21);
}

TEST(DerivationTest, BoundOf)
{
    Matrix matrix(pinned_row());
    const biyos::presolve::Bounds bounds{.lower = 1.0,
                                         .upper = 10.0,
                                         .band = {.absolute = 0.0, .relative = 0.0}};
    const biyos::presolve::Origins origins{.lower = {.row = 0, .reach = 3e-7},
                                           .upper = matrix.column(3).origins.upper};
    matrix.tighten_column(3, bounds, origins, matrix.column(3).edges);
    const Tolerances tolerances = tolerances_at(kFeastol);
    const Noisy lower = biyos::presolve::bound_of(matrix.column(3), Side::Lower, tolerances);
    const Noisy upper = biyos::presolve::bound_of(matrix.column(3), Side::Upper, tolerances);
    EXPECT_TRUE(identical(lower.value, 1.0));
    EXPECT_TRUE(identical(lower.noise, 3e-7));
    EXPECT_TRUE(identical(upper.value, 10.0));
    EXPECT_NEAR(upper.noise, 1e-5, 1e-20);
}

TEST(DerivationTest, Unshifted)
{
    const std::optional<Candidates> candidates =
        biyos::presolve::candidates_of(shifted(0.0), tolerances_at(kFeastol));
    ASSERT_TRUE(candidates.has_value());
    const std::optional<Candidate> &lower = (*candidates)[0];
    ASSERT_TRUE(lower.has_value());
    EXPECT_FALSE((*candidates)[1].has_value());
    EXPECT_TRUE(identical(lower->derived.value, 1.0));
    EXPECT_TRUE(identical(lower->derived.rounding, shifted_noise() / 2.0));
}

TEST(DerivationTest, Shifted)
{
    const std::optional<Candidates> candidates =
        biyos::presolve::candidates_of(shifted(1.0), tolerances_at(kFeastol));
    ASSERT_TRUE(candidates.has_value());
    const std::optional<Candidate> &lower = (*candidates)[0];
    ASSERT_TRUE(lower.has_value());
    EXPECT_TRUE(identical(lower->derived.value, 2.0));
    EXPECT_TRUE(identical(lower->derived.rounding, (shifted_noise() + 4.0 * kEpsilon) / 2.0));
}

TEST(DerivationTest, ShiftedTiny)
{
    const std::optional<Candidates> candidates =
        biyos::presolve::candidates_of(shifted(1e-300), tolerances_at(kFeastol));
    ASSERT_TRUE(candidates.has_value());
    const std::optional<Candidate> &lower = (*candidates)[0];
    ASSERT_TRUE(lower.has_value());
    EXPECT_TRUE(identical(lower->derived.rounding, shifted_noise() / 2.0));
}

TEST(DerivationTest, Mismatched)
{
    const Tolerances tolerances = tolerances_at(kFeastol);
    const std::optional<Candidates> candidates =
        biyos::presolve::candidates_of(mismatched(1e-6), tolerances);
    ASSERT_TRUE(candidates.has_value());
    const std::optional<Candidate> &lower = (*candidates)[0];
    ASSERT_TRUE(lower.has_value());
    const Real allowance = tolerances.allowance(5.0, kBand);
    EXPECT_TRUE(identical(lower->derived.rounding, shifted_noise() / 2.0));
    EXPECT_NEAR(lower->derived.reach.radius, (allowance - 1e-6) / 2.0, kSlack);
    EXPECT_NEAR(lower->derived.reach.full, (allowance + 1e-6) / 2.0, kSlack);
}

TEST(DerivationTest, MismatchedPast)
{
    const Tolerances tolerances = tolerances_at(kFeastol);
    const Real allowance = tolerances.allowance(5.0, kBand);
    EXPECT_TRUE(biyos::presolve::candidates_of(mismatched(0.499 * allowance), tolerances));
    EXPECT_FALSE(biyos::presolve::candidates_of(mismatched(0.501 * allowance), tolerances));
}

TEST(DerivationTest, MismatchedOpen)
{
    const Tolerances tolerances = tolerances_at(kFeastol);
    EXPECT_FALSE(biyos::presolve::candidates_of(mismatched(kInfinity), tolerances));
}

TEST(DerivationTest, Tighter)
{
    using biyos::presolve::tighter;
    EXPECT_FALSE(tighter(Side::Lower, {.value = 1.0 + 1e-12, .noise = 1e-10}, 1.0));
    EXPECT_TRUE(tighter(Side::Lower, {.value = 1.1, .noise = 1e-10}, 1.0));
    EXPECT_FALSE(tighter(Side::Lower, {.value = 0.9, .noise = 1e-10}, 1.0));
    EXPECT_TRUE(tighter(Side::Lower, {.value = 1.0, .noise = 0.0}, -kInfinity));
    EXPECT_TRUE(tighter(Side::Upper, {.value = 0.9, .noise = 1e-10}, 1.0));
    EXPECT_FALSE(tighter(Side::Upper, {.value = 1.0 - 1e-12, .noise = 1e-10}, 1.0));
    EXPECT_FALSE(tighter(Side::Upper, {.value = 1.1, .noise = 1e-10}, 1.0));
    EXPECT_TRUE(tighter(Side::Upper, {.value = 1.0, .noise = 0.0}, kInfinity));
}

TEST(DerivationTest, Meet)
{
    const Derived derived{.value = 1.0,
                          .rounding = 1e-12,
                          .reach = {.full = 1e-6, .radius = 4e-7},
                          .outward = 1e-6};
    const std::optional<Real> inside =
        meet(Side::Lower, derived, {.value = 1.0 - 1e-7, .noise = 1e-6});
    ASSERT_TRUE(inside.has_value());
    EXPECT_TRUE(identical(*inside, 1.0 - 1e-7));
    const std::optional<Real> clamped =
        meet(Side::Lower, derived, {.value = 1.0 - 5e-7, .noise = 1e-6});
    ASSERT_TRUE(clamped.has_value());
    EXPECT_TRUE(identical(*clamped, 1.0 - 4e-7));
    const std::optional<Real> upper =
        meet(Side::Upper, derived, {.value = 1.0 + 5e-7, .noise = 1e-6});
    ASSERT_TRUE(upper.has_value());
    EXPECT_TRUE(identical(*upper, 1.0 + 4e-7));
    EXPECT_FALSE(meet(Side::Lower, derived, {.value = 1.0 - 3e-6, .noise = 1e-6}).has_value());
    EXPECT_FALSE(meet(Side::Lower, derived, {.value = kInfinity, .noise = 1e-6}).has_value());
}

TEST(DerivationTest, MeetGap)
{
    const Derived derived{.value = 1.0,
                          .rounding = 1e-12,
                          .reach = {.full = 1e-6, .radius = 4e-7},
                          .outward = 1e-6};
    const std::optional<Real> inside =
        meet(Side::Lower, derived, {.value = 1.0 + 5e-13, .noise = 1e-6});
    ASSERT_TRUE(inside.has_value());
    EXPECT_TRUE(identical(*inside, 1.0 + 5e-13));
    EXPECT_FALSE(meet(Side::Lower, derived, {.value = 1.0 + 2e-12, .noise = 1e-6}).has_value());
    EXPECT_FALSE(meet(Side::Upper, derived, {.value = 1.0 - 2e-12, .noise = 1e-6}).has_value());
    EXPECT_TRUE(meet(Side::Upper, derived, {.value = 1.0 - 5e-13, .noise = 1e-6}).has_value());
}

TEST(DerivationTest, MeetNoRadius)
{
    const Derived derived{.value = 1.0,
                          .rounding = 1e-12,
                          .reach = {.full = 1e-6, .radius = 0.0},
                          .outward = 1e-6};
    const std::optional<Real> pinned =
        meet(Side::Lower, derived, {.value = 1.0 - 5e-7, .noise = 1e-6});
    ASSERT_TRUE(pinned.has_value());
    EXPECT_TRUE(identical(*pinned, 1.0));
}

TEST(DerivationTest, NarrowEqual)
{
    Limits limits = box(0.0, 1.0);
    const Candidates candidates{std::nullopt, at_upper(1.0, 1e-9)};
    EXPECT_EQ(tighten(limits, candidates, 0, tolerances_at(kFeastol)), Outcome::Narrowed);
    const Real edge = 1.0 + (1e-9 - kRounding);
    EXPECT_TRUE(identical(limits.edges.upper, edge));
    EXPECT_TRUE(identical(limits.bounds.band.absolute, edge - 1.0));
    EXPECT_TRUE(identical(limits.bounds.band.relative, 0.0));
    EXPECT_TRUE(identical(limits.bounds.upper, 1.0));
    EXPECT_EQ(limits.origins.upper.row, kNone);
}

TEST(DerivationTest, NarrowLooser)
{
    Limits limits = box(0.0, 1.0);
    const Candidates candidates{std::nullopt, at_upper(1.0, 1e-3)};
    EXPECT_EQ(tighten(limits, candidates, 0, tolerances_at(kFeastol)), Outcome::Narrowed);
    EXPECT_TRUE(identical(limits.edges.upper, 1.0 + (1e-3 - kRounding)));
    EXPECT_TRUE(identical(limits.bounds.band.absolute, kBand.absolute));
    EXPECT_TRUE(identical(limits.bounds.band.relative, kBand.relative));
}

TEST(DerivationTest, NarrowTie)
{
    Limits limits = box(0.0, 1.0);
    const Candidates candidates{std::nullopt, at_upper(1.0, kFeastol)};
    EXPECT_EQ(tighten(limits, candidates, 0, tolerances_at(kFeastol)), Outcome::Narrowed);
    const Real edge = 1.0 + (kFeastol - kRounding);
    EXPECT_TRUE(identical(limits.bounds.band.absolute, edge - 1.0));
}

TEST(DerivationTest, NarrowSame)
{
    Limits limits = box(0.0, 1.0);
    const Candidates first{std::nullopt, at_upper(1.0, 1e-3)};
    const Candidates second{std::nullopt, at_upper(1.0, 2e-3)};
    const Tolerances tolerances = tolerances_at(kFeastol);
    EXPECT_EQ(tighten(limits, first, 0, tolerances), Outcome::Narrowed);
    EXPECT_EQ(tighten(limits, second, 1, tolerances), Outcome::Same);
}

TEST(DerivationTest, NarrowFar)
{
    Limits limits = box(0.0, 1000.0);
    const Candidates candidates{std::nullopt, at_upper(2000.0, 1e-9)};
    EXPECT_EQ(tighten(limits, candidates, 0, tolerances_at(kFeastol)), Outcome::Narrowed);
    EXPECT_TRUE(identical(limits.bounds.band.absolute, kBand.absolute));
    EXPECT_TRUE(identical(limits.bounds.band.relative, kBand.relative));
}

TEST(DerivationTest, NarrowOwnSide)
{
    Limits limits = box(0.0, 1000.0);
    const Candidates candidates{std::nullopt, at_upper(1000.0, 1e-5)};
    EXPECT_EQ(tighten(limits, candidates, 0, tolerances_at(kFeastol)), Outcome::Narrowed);
    EXPECT_TRUE(identical(limits.bounds.band.absolute, kFeastol));
    EXPECT_TRUE(identical(limits.bounds.band.relative, 0.0));
}

TEST(DerivationTest, TightenDistance)
{
    Limits limits = box(0.0, 10.0);
    const Candidates candidates{at_lower(1.0, 1e-3), std::nullopt};
    EXPECT_EQ(tighten(limits, candidates, 3, tolerances_at(kFeastol)), Outcome::Tightened);
    const Real upper = tolerances_at(kFeastol).allowance(10.0, kBand);
    EXPECT_TRUE(identical(limits.bounds.lower, 1.0));
    EXPECT_TRUE(identical(limits.bounds.band.absolute, upper));
    EXPECT_EQ(limits.origins.lower.row, 3);
    EXPECT_EQ(limits.origins.upper.row, kNone);
}

TEST(DerivationTest, TightenHuge)
{
    constexpr Real kHuge = 1e12;
    const Tolerances tolerances = tolerances_at(kFeastol);
    Limits loose = box(-kInfinity, kHuge);
    const Candidates wide{std::nullopt, at_upper(kHuge - 10.0, 1e7)};
    EXPECT_EQ(tighten(loose, wide, 3, tolerances), Outcome::Tightened);
    const Real given = tolerances.allowance(kHuge, kBand);
    EXPECT_TRUE(identical(loose.bounds.band.absolute, given + 10.0));
    Limits tight = box(-kInfinity, kHuge);
    const Candidates narrow{std::nullopt, at_upper(kHuge - 10.0, 1.0)};
    EXPECT_EQ(tighten(tight, narrow, 3, tolerances), Outcome::Tightened);
    EXPECT_TRUE(identical(tight.bounds.band.absolute, 1.0));
}

TEST(DerivationTest, TightenPin)
{
    Limits limits = box(0.0, 1.0);
    const Candidates candidates{at_lower(1.0 + 1.5e-6, 2e-6), std::nullopt};
    EXPECT_EQ(tighten(limits, candidates, 2, tolerances_at(kFeastol)), Outcome::Tightened);
    EXPECT_TRUE(identical(limits.bounds.lower, limits.bounds.upper));
    EXPECT_EQ(limits.origins.lower.row, 2);
    EXPECT_EQ(limits.origins.upper.row, kNone);
    const Real edge = (1.0 + 1.5e-6) - (2e-6 - kRounding);
    EXPECT_TRUE(identical(limits.bounds.band.absolute, limits.bounds.lower - edge));
}

TEST(DerivationTest, TightenPastBox)
{
    Limits limits = box(0.0, 1.0);
    const Candidates candidates{at_lower(1.0 + 1.5e-6, 1e-6), std::nullopt};
    EXPECT_EQ(tighten(limits, candidates, 2, tolerances_at(kFeastol)), Outcome::Refused);
}

TEST(DerivationTest, TightenPastEdge)
{
    Limits limits = box(0.0, 10.0);
    limits.bounds.upper = 1.0;
    limits.origins.upper = {.row = 0, .reach = 1e-6};
    limits.edges.upper = 1.0 + 1e-7;
    const Candidates candidates{at_lower(1.0 + 1.5e-6, 1e-6), std::nullopt};
    EXPECT_EQ(tighten(limits, candidates, 2, tolerances_at(kFeastol)), Outcome::Refused);
}

TEST(DerivationTest, TightenCrossed)
{
    Limits limits = box(0.0, 1.0);
    const Candidates candidates{at_lower(1.0 + 5e-6, 1e-6), std::nullopt};
    EXPECT_EQ(tighten(limits, candidates, 2, tolerances_at(kFeastol)), Outcome::Crossed);
}

TEST(DerivationTest, Conflict)
{
    using biyos::presolve::conflicts;
    EXPECT_TRUE(
        conflicts(Side::Lower, {.value = 2.0, .noise = 1e-6}, {.value = 1.0, .noise = 1e-6}));
    EXPECT_FALSE(conflicts(Side::Lower,
                           {.value = 1.0 + 1e-6, .noise = 1e-6},
                           {.value = 1.0, .noise = 1e-6}));
    EXPECT_FALSE(
        conflicts(Side::Lower, {.value = 0.0, .noise = 0.0}, {.value = 1.0, .noise = 0.0}));
    EXPECT_TRUE(
        conflicts(Side::Upper, {.value = 1.0, .noise = 1e-6}, {.value = 2.0, .noise = 1e-6}));
    EXPECT_FALSE(
        conflicts(Side::Upper, {.value = 2.0, .noise = 0.0}, {.value = 1.0, .noise = 0.0}));
    EXPECT_FALSE(
        conflicts(Side::Lower, {.value = 1.0, .noise = 0.0}, {.value = kInfinity, .noise = 1e-6}));
}

TEST(DerivationTest, Admits)
{
    using biyos::presolve::admits;
    const Tolerances tolerances = tolerances_at(kFeastol);
    const biyos::presolve::Bounds user{.lower = 0.0,
                                       .upper = 1.0,
                                       .band = {.absolute = 0.0, .relative = 0.0}};
    const biyos::presolve::Origins origins{.lower = {.row = 0, .reach = 3e-6},
                                           .upper = {.row = 1, .reach = 5e-6}};
    const Real above = tolerances.allowance(user.upper, user.band);
    const Real below = tolerances.allowance(user.lower, user.band);
    EXPECT_TRUE(admits(origins, user.upper + above + 2e-6, user, tolerances));
    EXPECT_FALSE(admits(origins, user.upper + above + 4e-6, user, tolerances));
    EXPECT_TRUE(admits(origins, user.lower - below - 4e-6, user, tolerances));
    EXPECT_FALSE(admits(origins, user.lower - below - 6e-6, user, tolerances));
}
