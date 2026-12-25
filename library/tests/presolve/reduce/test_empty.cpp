#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/options.hpp"
#include "corner.hpp"
#include "expr/forms/terms.hpp"
#include "lines.hpp"
#include "model/model.hpp"
#include "presolve/duals.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduce/reduce.hpp"
#include "presolve/reduction.hpp"
#include "registered.hpp"
#include "sides.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <memory>
#include <span>
#include <vector>

namespace
{

using biyos::Family;
using biyos::identical;
using biyos::Index;
using biyos::kInfinity;
using biyos::Model;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::basis::Status;
using biyos::presolve::Cause;
using biyos::presolve::Multipliers;
using biyos::presolve::Presolver;
using biyos::presolve::Queue;
using biyos::presolve::Reduction;
using biyos::test::column;
using biyos::test::Corner;
using biyos::test::Line;
using biyos::test::model_of;
using biyos::test::reduction_of;
using biyos::test::sides_of;
using biyos::test::slack_corner;

Model pinned_sum(Real lower, Real upper)
{
    const std::array columns{column(0.1, 0.1), column(0.2, 0.2), column(0.0, 1.0)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}},
             .lower = lower,
             .upper = upper},
        Line{.constant = 0.0,
             .terms = {{.variable = 1, .coefficient = 1.0}, {.variable = 2, .coefficient = 1.0}},
             .lower = 0.0,
             .upper = 1.0},
    };
    return model_of(columns, lines);
}

Line zero_line(Real constant)
{
    return {.constant = constant,
            .terms = {{.variable = 0, .coefficient = -0.0}, {.variable = 1, .coefficient = 0.0}},
            .lower = 1.0,
            .upper = 2.0};
}

Model zero_rows(std::span<const Line> lines)
{
    const std::array columns{column(0.0, 1.0), column(0.0, 1.0)};
    return model_of(columns, lines);
}

Model zero_row(Real constant)
{
    return zero_rows(std::array{zero_line(constant)});
}

Model pinned_huge(Real first, Real second, Real upper)
{
    const std::array columns{column(first, first), column(second, second), column(0.0, 1.0)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1e10}, {.variable = 1, .coefficient = 1e10}},
             .lower = -1.0,
             .upper = upper},
    };
    return model_of(columns, lines);
}

const Queue kRows{.rows = {0, 1}, .columns = {}};
const Queue kRow{.rows = {0}, .columns = {}};
const Queue kColumns{.rows = {}, .columns = {0, 1, 2}};

class EmptyTest : public biyos::test::Registered
{
  protected:
    std::unique_ptr<Presolver> made_at(Real feastol)
    {
        env_.options().set_double(Option::FeasAbs, feastol);
        env_.options().set_double(Option::FeasRel, feastol);
        return made("empty");
    }

    Reduction fixed_then_empty(const Model &model, Real feastol)
    {
        Reduction reduction = reduction_of(model);
        Queue changes;
        made("fixed")->reduce(kColumns, reduction, changes);
        const Queue rows{.rows = changes.rows, .columns = {}};
        made_at(feastol)->reduce(rows, reduction, changes);
        return reduction;
    }
};

}

TEST_F(EmptyTest, SignedZeros)
{
    Reduction reduction = reduction_of(zero_row(1.5));
    Queue changes;
    made("empty")->reduce(kRow, reduction, changes);
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    ASSERT_EQ(reduction.steps.size(), 1U);
    EXPECT_EQ(reduction.steps[0].row, 0);
    EXPECT_FALSE(reduction.conflict.has_value());
}

TEST_F(EmptyTest, EmptiedByFixing)
{
    const Reduction reduction = fixed_then_empty(pinned_sum(0.0, 1.0), 1e-6);
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(reduction.matrix.row(1).kept);
    ASSERT_EQ(reduction.steps.size(), 3U);
    EXPECT_EQ(reduction.steps[2].row, 0);
}

TEST_F(EmptyTest, ConflictBelow)
{
    const Reduction reduction = fixed_then_empty(pinned_sum(0.4, 1.0), 1e-6);
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->family, Family::Constraint);
    EXPECT_EQ(reduction.conflict->index, 0);
    EXPECT_EQ(reduction.conflict->cause, Cause::Constant);
    EXPECT_TRUE(reduction.matrix.row(0).kept);
}

TEST_F(EmptyTest, ConflictAbove)
{
    const Reduction reduction = fixed_then_empty(pinned_sum(-kInfinity, 0.2), 1e-6);
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->index, 0);
}

TEST_F(EmptyTest, WithinMargin)
{
    const Reduction reduction = fixed_then_empty(pinned_sum(0.3 + 5e-7, kInfinity), 1e-6);
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_FALSE(reduction.matrix.row(0).kept);
}

TEST_F(EmptyTest, PinnedSlack)
{
    const Reduction reduction = fixed_then_empty(pinned_sum(0.3 + 2e-6, kInfinity), 1e-6);
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->index, 0);
    EXPECT_TRUE(reduction.matrix.row(0).kept);
}

TEST_F(EmptyTest, BeyondMargin)
{
    const Reduction reduction = fixed_then_empty(pinned_sum(0.3 + 4e-6, kInfinity), 1e-6);
    EXPECT_TRUE(reduction.conflict.has_value());
}

TEST_F(EmptyTest, RoundingAtZeroTolerance)
{
    const Reduction reduction = fixed_then_empty(pinned_sum(0.3, 0.3), 0.0);
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->index, 0);
    EXPECT_TRUE(reduction.matrix.row(0).kept);
}

TEST_F(EmptyTest, CancelledTerms)
{
    const Real second = -std::nextafter(1.0, 0.0);
    const Reduction reduction = fixed_then_empty(pinned_huge(1.0, second, 0.0), 1e-6);
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->index, 0);
}

TEST_F(EmptyTest, ConflictAtZeroTolerance)
{
    const Reduction reduction = fixed_then_empty(pinned_sum(0.3 + 1e-12, 0.4), 0.0);
    EXPECT_TRUE(reduction.conflict.has_value());
}

TEST_F(EmptyTest, ConstantOutside)
{
    Reduction reduction = reduction_of(zero_row(3.0));
    Queue changes;
    made("empty")->reduce(kRow, reduction, changes);
    EXPECT_TRUE(reduction.conflict.has_value());
}

TEST_F(EmptyTest, StopsAtConflict)
{
    Reduction reduction = reduction_of(zero_rows(std::array{zero_line(3.0), zero_line(1.5)}));
    Queue changes;
    made("empty")->reduce(kRows, reduction, changes);
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->index, 0);
    EXPECT_TRUE(reduction.matrix.row(1).kept);
    EXPECT_TRUE(reduction.steps.empty());
}

TEST_F(EmptyTest, NanConstantKept)
{
    const Reduction reduction = fixed_then_empty(pinned_huge(1e300, -1e300, 1.0), 1e-6);
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(reduction.matrix.row(0).kept);
}

TEST_F(EmptyTest, InfiniteConstantKept)
{
    const Reduction reduction = fixed_then_empty(pinned_huge(1e300, 0.0, 6.0), 1e-6);
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(reduction.matrix.row(0).kept);
}

TEST_F(EmptyTest, LiveRowKept)
{
    Reduction reduction = reduction_of(pinned_sum(0.0, 1.0));
    Queue changes;
    made("empty")->reduce(kRows, reduction, changes);
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(reduction.steps.empty());
}

TEST_F(EmptyTest, QuadraticKept)
{
    Model model = pinned_sum(0.0, 1.0);
    model.add_quadratic_terms(std::array<Index, 1>{0},
                              std::array<Offset, 2>{0, 1},
                              {{.row = 2, .column = 2, .coefficient = 1.0}});
    const Reduction reduction = fixed_then_empty(model, 1e-6);
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_EQ(reduction.steps.size(), 2U);
}

TEST_F(EmptyTest, RemovedOnce)
{
    Reduction reduction = reduction_of(zero_row(1.5));
    Queue changes;
    const std::unique_ptr<Presolver> empty = made("empty");
    empty->reduce(kRow, reduction, changes);
    empty->reduce(kRow, reduction, changes);
    EXPECT_EQ(reduction.steps.size(), 1U);
}

TEST_F(EmptyTest, Undo)
{
    const Reduction reduction = fixed_then_empty(pinned_sum(0.0, 1.0), 1e-6);
    ASSERT_EQ(reduction.steps.size(), 3U);
    std::array<Real, 2> lambda{2.0, 5.0};
    std::array<Real, 3> z{0.5, -0.5, 0.25};
    made("empty")->undo(reduction.matrix,
                        reduction.steps[2],
                        sides_of(reduction.matrix).box(),
                        Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], 0.0));
    EXPECT_TRUE(identical(lambda[1], 5.0));
    EXPECT_TRUE(identical(z[0], 2.5));
    EXPECT_TRUE(identical(z[1], 1.5));
    EXPECT_TRUE(identical(z[2], 0.25));
}

TEST_F(EmptyTest, Forward)
{
    const Reduction reduction = fixed_then_empty(pinned_sum(0.0, 1.0), 1e-6);
    ASSERT_EQ(reduction.steps.size(), 3U);
    std::array<Real, 2> lambda{-1.0, 5.0};
    std::array<Real, 3> z{0.5, -0.5, 0.25};
    made("empty")->forward(reduction.matrix,
                           reduction.steps[2],
                           Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], 0.0));
    EXPECT_TRUE(identical(z[0], -0.5));
    EXPECT_TRUE(identical(z[1], -1.5));
}

TEST_F(EmptyTest, BasisUndo)
{
    const Reduction reduction = fixed_then_empty(pinned_sum(0.0, 1.0), 1e-6);
    ASSERT_EQ(reduction.steps.size(), 3U);
    Corner corner = slack_corner(reduction.matrix);
    corner.lambda = {2.0, 5.0};
    corner.rows = {Status::Upper, Status::Lower};
    corner.columns = {Status::Lower, Status::Lower, Status::Basic};
    made("empty")->undo(reduction.matrix,
                        reduction.steps[2],
                        sides_of(reduction.matrix).box(),
                        corner.vertex());
    EXPECT_EQ(corner.rows, (std::vector{Status::Basic, Status::Lower}));
    EXPECT_EQ(corner.columns, (std::vector{Status::Lower, Status::Lower, Status::Basic}));
    EXPECT_TRUE(identical(corner.lambda[0], 0.0));
    EXPECT_TRUE(identical(corner.z[0], 2.0));
}

TEST_F(EmptyTest, BasisForward)
{
    const Reduction reduction = fixed_then_empty(pinned_sum(0.0, 1.0), 1e-6);
    ASSERT_EQ(reduction.steps.size(), 3U);
    Corner corner = slack_corner(reduction.matrix);
    corner.rows = {Status::Lower, Status::Upper};
    made("empty")->forward(reduction.matrix, reduction.steps[2], corner.statuses());
    EXPECT_EQ(corner.rows, (std::vector{Status::Basic, Status::Upper}));
}
