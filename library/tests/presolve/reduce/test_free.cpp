#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "corner.hpp"
#include "lines.hpp"
#include "model/model.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduce/reduce.hpp"
#include "presolve/reduction.hpp"
#include "registered.hpp"
#include "sides.hpp"

#include <gtest/gtest.h>

#include <array>
#include <memory>
#include <span>
#include <vector>

namespace
{

using biyos::identical;
using biyos::Index;
using biyos::kInfinity;
using biyos::kLargest;
using biyos::Model;
using biyos::Offset;
using biyos::Real;
using biyos::basis::Status;
using biyos::presolve::Bounds;
using biyos::presolve::Column;
using biyos::presolve::Multipliers;
using biyos::presolve::Presolver;
using biyos::presolve::Queue;
using biyos::presolve::Reduction;
using biyos::test::column;
using biyos::test::Corner;
using biyos::test::Line;
using biyos::test::model_of;
using biyos::test::reduction_of;
using biyos::test::row;
using biyos::test::sides_of;
using biyos::test::slack_corner;
using biyos::test::term;

Line pair_line(Real lower, Real upper)
{
    return {.constant = 1.0,
            .terms = {{.variable = 0, .coefficient = 2.0}, {.variable = 1, .coefficient = -3.0}},
            .lower = lower,
            .upper = upper};
}

Model pair_rows(std::span<const Line> lines)
{
    const std::array columns{column(0.0, 1.0), column(-1.0, 1.0)};
    return model_of(columns, lines);
}

Model free_pair()
{
    return pair_rows(std::array{pair_line(0.0, 1.0), pair_line(-kInfinity, kInfinity)});
}

Model crossed()
{
    const std::array columns{
        column(1.0, 5.0),
        column(-5.0, -1.0),
        column(-kInfinity, kInfinity),
        column(1.0, 5.0),
    };
    const std::array lines{
        row({term(0, 1.0), term(3, 1.0)}, 0.0, 9.0),
        row({term(0, 1.0), term(1, 2.0), term(2, -1.0)}, -kInfinity, kInfinity),
    };
    return model_of(columns, lines);
}

const Queue kRows{.rows = {0, 1}, .columns = {}};

class FreeTest : public biyos::test::Registered
{
  protected:
    Reduction reduced(const Model &model) const
    {
        Reduction reduction = reduction_of(model);
        Queue changes;
        made("free")->reduce(kRows, reduction, changes);
        EXPECT_TRUE(changes.rows.empty());
        EXPECT_TRUE(changes.columns.empty());
        return reduction;
    }
};

}

TEST_F(FreeTest, Dropped)
{
    const Reduction reduction = reduced(free_pair());
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_FALSE(reduction.matrix.row(1).kept);
    ASSERT_EQ(reduction.steps.size(), 1U);
    EXPECT_EQ(reduction.steps[0].row, 1);
    EXPECT_FALSE(reduction.conflict.has_value());
}

TEST_F(FreeTest, Nonlinear)
{
    Model model = free_pair();
    model.add_quadratic_terms(std::array<Index, 1>{1},
                              std::array<Offset, 2>{0, 1},
                              {{.row = 0, .column = 1, .coefficient = 1.0}});
    const Reduction reduction = reduced(model);
    EXPECT_FALSE(reduction.matrix.row(1).affine);
    EXPECT_FALSE(reduction.matrix.row(1).kept);
}

TEST_F(FreeTest, LargeBoundKept)
{
    const std::array lines{pair_line(-kInfinity, kLargest), pair_line(-kLargest, kInfinity)};
    const Reduction reduction = reduced(pair_rows(lines));
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(reduction.matrix.row(1).kept);
    EXPECT_TRUE(reduction.steps.empty());
}

TEST_F(FreeTest, RemovedOnce)
{
    Reduction reduction = reduction_of(free_pair());
    Queue changes;
    const std::unique_ptr<Presolver> brick = made("free");
    brick->reduce(kRows, reduction, changes);
    brick->reduce(kRows, reduction, changes);
    EXPECT_EQ(reduction.steps.size(), 1U);
}

TEST_F(FreeTest, Undo)
{
    const Reduction reduction = reduced(free_pair());
    std::array<Real, 2> lambda{5.0, 0.0};
    std::array<Real, 2> z{-0.0, -0.0};
    made("free")->undo(reduction.matrix,
                       reduction.steps[0],
                       sides_of(reduction.matrix).box(),
                       Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], 5.0));
    EXPECT_TRUE(identical(lambda[1], 0.0));
    EXPECT_TRUE(identical(z[0], -0.0));
    EXPECT_TRUE(identical(z[1], -0.0));
}

TEST_F(FreeTest, Forward)
{
    const Reduction reduction = reduced(free_pair());
    std::array<Real, 2> lambda{5.0, 2.0};
    std::array<Real, 2> z{0.5, -0.5};
    made("free")->forward(reduction.matrix,
                          reduction.steps[0],
                          Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], 5.0));
    EXPECT_TRUE(identical(lambda[1], 0.0));
    EXPECT_TRUE(identical(z[0], 4.5));
    EXPECT_TRUE(identical(z[1], -6.5));
}

TEST_F(FreeTest, BasisUndo)
{
    const Reduction reduction = reduced(free_pair());
    Corner corner = slack_corner(reduction.matrix);
    corner.lambda = {5.0, 0.0};
    corner.z = {-0.0, -0.0};
    corner.rows = {Status::Upper, Status::Lower};
    corner.columns = {Status::Lower, Status::Basic};
    made("free")->undo(reduction.matrix,
                       reduction.steps[0],
                       sides_of(reduction.matrix).box(),
                       corner.vertex());
    EXPECT_EQ(corner.rows, (std::vector{Status::Upper, Status::Basic}));
    EXPECT_EQ(corner.columns, (std::vector{Status::Lower, Status::Basic}));
    EXPECT_TRUE(identical(corner.lambda[0], 5.0));
    EXPECT_TRUE(identical(corner.lambda[1], 0.0));
    EXPECT_TRUE(identical(corner.z[0], -0.0));
    EXPECT_TRUE(identical(corner.z[1], -0.0));
}

TEST_F(FreeTest, ForwardNonbasic)
{
    const Reduction reduction = reduced(crossed());
    Corner corner = slack_corner(reduction.matrix);
    corner.rows = {Status::Lower, Status::Zero};
    corner.columns = {Status::Basic, Status::Basic, Status::Zero, Status::Basic};
    made("free")->forward(reduction.matrix, reduction.steps[0], corner.statuses());
    EXPECT_EQ(corner.rows, (std::vector{Status::Lower, Status::Basic}));
    EXPECT_EQ(corner.columns,
              (std::vector{Status::Lower, Status::Upper, Status::Zero, Status::Basic}));
}

TEST_F(FreeTest, ForwardBasic)
{
    const Reduction reduction = reduced(crossed());
    Corner corner = slack_corner(reduction.matrix);
    corner.rows = {Status::Lower, Status::Basic};
    corner.columns = {Status::Basic, Status::Lower, Status::Basic, Status::Upper};
    const std::vector<Status> columns = corner.columns;
    made("free")->forward(reduction.matrix, reduction.steps[0], corner.statuses());
    EXPECT_EQ(corner.rows, (std::vector{Status::Lower, Status::Basic}));
    EXPECT_EQ(corner.columns, columns);
}

TEST_F(FreeTest, ForwardFree)
{
    const Reduction reduction = reduced(crossed());
    Corner corner = slack_corner(reduction.matrix);
    corner.rows = {Status::Basic, Status::Upper};
    corner.columns = {Status::Upper, Status::Lower, Status::Basic, Status::Lower};
    made("free")->forward(reduction.matrix, reduction.steps[0], corner.statuses());
    EXPECT_EQ(corner.rows, (std::vector{Status::Basic, Status::Basic}));
    EXPECT_EQ(corner.columns,
              (std::vector{Status::Upper, Status::Lower, Status::Zero, Status::Lower}));
}

TEST_F(FreeTest, ForwardTightened)
{
    Reduction reduction = reduced(crossed());
    const Column given = reduction.matrix.column(2);
    const Bounds inner{.lower = -4.0, .upper = -2.0, .band = given.bounds.band};
    reduction.matrix.tighten_column(2, inner, given.origins, given.edges);
    Corner corner = slack_corner(reduction.matrix);
    corner.rows = {Status::Basic, Status::Zero};
    corner.columns[2] = Status::Basic;
    made("free")->forward(reduction.matrix, reduction.steps[0], corner.statuses());
    EXPECT_EQ(corner.columns[2], Status::Upper);
}
