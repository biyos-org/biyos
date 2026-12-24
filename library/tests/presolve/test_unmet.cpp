#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/forms/terms.hpp"
#include "lines.hpp"
#include "model/model.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduction.hpp"
#include "presolve/unmet.hpp"

#include <gtest/gtest.h>

#include <array>
#include <optional>

namespace
{

using biyos::Band;
using biyos::Family;
using biyos::Index;
using biyos::kInfinity;
using biyos::Model;
using biyos::Offset;
using biyos::QuadraticTerm;
using biyos::Real;
using biyos::presolve::Bounds;
using biyos::presolve::Conflict;
using biyos::presolve::kNone;
using biyos::presolve::Matrix;
using biyos::presolve::Origin;
using biyos::presolve::Origins;
using biyos::presolve::Range;
using biyos::presolve::unmet;
using biyos::test::column;
using biyos::test::Line;
using biyos::test::model_of;
using biyos::test::tolerances_at;

constexpr Real kFeastol = 1e-6;
constexpr Index kPinning = 0;
constexpr Index kKept = 1;
constexpr Origin kGiven{.row = kNone, .reach = 0.0};
constexpr Origin kDerived{.row = kPinning, .reach = kFeastol};
constexpr Range kEdges{.lower = 1.0, .upper = 1.0};

Model paired(Real lower, Real upper)
{
    const std::array columns{column(0.0, 10.0), column(0.0, upper)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0}},
             .lower = 1.0,
             .upper = 1.0},
        Line{.constant = 0.5,
             .terms = {{.variable = 0, .coefficient = 2.0}, {.variable = 1, .coefficient = 1.0}},
             .lower = lower,
             .upper = kInfinity}};
    return model_of(columns, lines);
}

void pin(Matrix &matrix)
{
    const Bounds bounds{.lower = 1.0, .upper = 1.0, .band = matrix.column(0).bounds.band};
    matrix.tighten_column(0, bounds, Origins{.lower = kDerived, .upper = kDerived}, kEdges);
    matrix.remove(kPinning);
}

std::optional<Conflict> judged(const Matrix &matrix)
{
    return unmet(matrix, tolerances_at(kFeastol));
}

}

TEST(UnmetTest, Reached)
{
    Matrix matrix(paired(3.5, 1.0));
    pin(matrix);
    EXPECT_FALSE(judged(matrix).has_value());
}

TEST(UnmetTest, PastPin)
{
    Matrix matrix(paired(3.6, 1.0));
    pin(matrix);
    const std::optional<Conflict> conflict = judged(matrix);
    ASSERT_TRUE(conflict.has_value());
    EXPECT_EQ(conflict->family, Family::Constraint);
    EXPECT_EQ(conflict->index, kKept);
}

TEST(UnmetTest, Booked)
{
    Matrix matrix(paired(3.6, 1.0));
    pin(matrix);
    matrix.book(0);
    EXPECT_TRUE(judged(matrix).has_value());
}

TEST(UnmetTest, WithinBands)
{
    Matrix matrix(paired(3.5 + 2.0 * kFeastol, 1.0));
    pin(matrix);
    EXPECT_FALSE(judged(matrix).has_value());
}

TEST(UnmetTest, OpenColumn)
{
    Matrix matrix(paired(1e6, kInfinity));
    pin(matrix);
    EXPECT_FALSE(judged(matrix).has_value());
}

TEST(UnmetTest, GivenBox)
{
    const Matrix matrix(paired(40.0, 1.0));
    EXPECT_FALSE(judged(matrix).has_value());
}

TEST(UnmetTest, NarrowedBand)
{
    Matrix matrix(paired(21.5 + 30.0 * kFeastol, 1.0));
    EXPECT_FALSE(judged(matrix).has_value());
    matrix.narrow_column(0, Band{.absolute = 0.0, .relative = 0.0}, matrix.column(0).edges);
    EXPECT_TRUE(judged(matrix).has_value());
}

TEST(UnmetTest, MergedRow)
{
    Matrix matrix(paired(3.5, 1.0));
    const Bounds bounds{.lower = 40.0, .upper = kInfinity, .band = matrix.row(kKept).bounds.band};
    const Range edges{.lower = 40.0, .upper = kInfinity};
    matrix.tighten_row(kKept, bounds, Origins{.lower = kDerived, .upper = kGiven}, edges);
    const std::optional<Conflict> conflict = judged(matrix);
    ASSERT_TRUE(conflict.has_value());
    EXPECT_EQ(conflict->index, kPinning);
}

TEST(UnmetTest, NarrowedRow)
{
    Matrix matrix(paired(21.5 + 30.0 * kFeastol, 1.0));
    EXPECT_FALSE(judged(matrix).has_value());
    matrix.narrow_row(kKept, Band{.absolute = 0.0, .relative = 0.0}, matrix.row(kKept).edges);
    EXPECT_TRUE(judged(matrix).has_value());
}

TEST(UnmetTest, Removed)
{
    Matrix matrix(paired(3.6, 1.0));
    pin(matrix);
    matrix.remove(kKept);
    EXPECT_FALSE(judged(matrix).has_value());
}

TEST(UnmetTest, Quadratic)
{
    Model model = paired(3.6, 1.0);
    model.add_quadratic_terms(std::array<Index, 1>{kKept},
                              std::array<Offset, 2>{0, 1},
                              {QuadraticTerm{.row = 1, .column = 1, .coefficient = 9.0}});
    Matrix matrix(model);
    pin(matrix);
    EXPECT_FALSE(judged(matrix).has_value());
}
