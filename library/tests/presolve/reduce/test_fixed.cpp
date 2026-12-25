#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "corner.hpp"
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
#include <memory>
#include <vector>

namespace
{

using biyos::identical;
using biyos::Index;
using biyos::Model;
using biyos::Real;
using biyos::to_size;
using biyos::basis::Status;
using biyos::presolve::Bounds;
using biyos::presolve::Column;
using biyos::presolve::kGiven;
using biyos::presolve::Multipliers;
using biyos::presolve::Origins;
using biyos::presolve::Presolver;
using biyos::presolve::Queue;
using biyos::presolve::Reduction;
using biyos::presolve::Step;
using biyos::test::column;
using biyos::test::Corner;
using biyos::test::Line;
using biyos::test::model_of;
using biyos::test::reduction_of;
using biyos::test::sides_of;
using biyos::test::slack_corner;

Model three_columns()
{
    const std::array columns{column(1.0, 1.0), column(0.0, 2.0), column(-0.0, 0.0)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}},
             .lower = 0.0,
             .upper = 4.0},
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 2.0}, {.variable = 2, .coefficient = 1.0}},
             .lower = 0.0,
             .upper = 4.0},
        Line{.constant = 0.0,
             .terms = {{.variable = 1, .coefficient = 1.0}},
             .lower = 0.0,
             .upper = 4.0},
    };
    return model_of(columns, lines);
}

const Queue kColumns{.rows = {}, .columns = {0, 1, 2}};

Reduction narrowed_column()
{
    Reduction reduction = reduction_of(three_columns());
    const Column &column = reduction.matrix.column(1);
    const Origins origins{.lower = {.row = 2, .reach = 0.0}, .upper = kGiven.upper};
    const Bounds bounds{.lower = 2.0, .upper = 2.0, .band = column.bounds.band};
    reduction.matrix.tighten_column(1, bounds, origins, column.edges);
    return reduction;
}

class FixedTest : public biyos::test::Registered
{
  protected:
    Reduction booked(Reduction reduction) const
    {
        Queue changes;
        fixed_->reduce(kColumns, reduction, changes);
        return reduction;
    }

    Status undone(const Reduction &reduction, Index column, Status status) const
    {
        Corner corner = slack_corner(reduction.matrix);
        corner.columns[to_size(column)] = status;
        for (const Step &step : reduction.steps)
        {
            fixed_->undo(reduction.matrix, step, sides_of(reduction.matrix).box(), corner.vertex());
        }
        return corner.columns[to_size(column)];
    }

    Status forwarded(const Reduction &reduction, Index column, Status status) const
    {
        Corner corner = slack_corner(reduction.matrix);
        corner.columns[to_size(column)] = status;
        for (const Step &step : reduction.steps)
        {
            fixed_->forward(reduction.matrix, step, corner.statuses());
        }
        return corner.columns[to_size(column)];
    }

    std::unique_ptr<Presolver> fixed_ = made("fixed");
};

}

TEST_F(FixedTest, BooksPinned)
{
    Reduction reduction = reduction_of(three_columns());
    Queue changes;
    fixed_->reduce(kColumns, reduction, changes);
    EXPECT_TRUE(reduction.matrix.column(0).booked);
    EXPECT_FALSE(reduction.matrix.column(1).booked);
    EXPECT_FALSE(reduction.matrix.column(2).booked);
    ASSERT_EQ(reduction.steps.size(), 1U);
    EXPECT_EQ(reduction.steps[0].column, 0);
    EXPECT_EQ(changes.rows, (std::vector<Index>{0, 1}));
    EXPECT_TRUE(changes.columns.empty());
    EXPECT_EQ(reduction.matrix.row(0).live, 1);
    EXPECT_EQ(reduction.matrix.row(1).live, 1);
    EXPECT_EQ(reduction.matrix.row(2).live, 1);
}

TEST_F(FixedTest, Once)
{
    Reduction reduction = reduction_of(three_columns());
    Queue changes;
    fixed_->reduce(kColumns, reduction, changes);
    fixed_->reduce(kColumns, reduction, changes);
    EXPECT_EQ(reduction.steps.size(), 1U);
    EXPECT_TRUE(changes.rows.empty());
    EXPECT_EQ(reduction.matrix.row(0).live, 1);
}

TEST_F(FixedTest, QueuedOnly)
{
    Reduction reduction = reduction_of(three_columns());
    Queue changes;
    fixed_->reduce({.rows = {0, 1, 2}, .columns = {1, 2}}, reduction, changes);
    EXPECT_FALSE(reduction.matrix.column(0).booked);
    EXPECT_TRUE(reduction.steps.empty());
}

TEST_F(FixedTest, Postsolve)
{
    Reduction reduction = reduction_of(three_columns());
    Queue changes;
    fixed_->reduce(kColumns, reduction, changes);
    ASSERT_EQ(reduction.steps.size(), 1U);
    std::array<Real, 3> lambda{1.0, 2.0, 3.0};
    std::array<Real, 3> z{0.5, -0.5, 0.25};
    const Multipliers multipliers{.rows = lambda, .bounds = z};
    fixed_->forward(reduction.matrix, reduction.steps[0], multipliers);
    fixed_->undo(reduction.matrix,
                 reduction.steps[0],
                 sides_of(reduction.matrix).box(),
                 multipliers);
    EXPECT_TRUE(identical(lambda[1], 2.0));
    EXPECT_TRUE(identical(z[0], 0.5));
}

TEST_F(FixedTest, BasisUndo)
{
    const Reduction reduction = booked(reduction_of(three_columns()));
    EXPECT_EQ(undone(reduction, 0, Status::Lower), Status::Lower);
    EXPECT_EQ(undone(reduction, 0, Status::Upper), Status::Lower);
    EXPECT_EQ(undone(reduction, 0, Status::Zero), Status::Lower);
    EXPECT_EQ(undone(reduction, 0, Status::Basic), Status::Basic);
    EXPECT_EQ(undone(reduction, 1, Status::Upper), Status::Upper);
}

TEST_F(FixedTest, BasisUndoDerived)
{
    const Reduction reduction = booked(narrowed_column());
    ASSERT_TRUE(reduction.matrix.column(1).booked);
    EXPECT_EQ(undone(reduction, 1, Status::Lower), Status::Lower);
    EXPECT_EQ(undone(reduction, 1, Status::Upper), Status::Upper);
    EXPECT_EQ(undone(reduction, 1, Status::Basic), Status::Basic);
}

TEST_F(FixedTest, BasisForward)
{
    const Reduction reduction = booked(reduction_of(three_columns()));
    EXPECT_EQ(forwarded(reduction, 0, Status::Basic), Status::Lower);
    EXPECT_EQ(forwarded(reduction, 0, Status::Lower), Status::Lower);
    EXPECT_EQ(forwarded(reduction, 0, Status::Upper), Status::Upper);
    EXPECT_EQ(forwarded(reduction, 1, Status::Basic), Status::Basic);
}
