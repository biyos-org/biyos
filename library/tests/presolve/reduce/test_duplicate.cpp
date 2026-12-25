#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/options.hpp"
#include "corner.hpp"
#include "lines.hpp"
#include "model/model.hpp"
#include "presolve/duals.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduce/reduce.hpp"
#include "presolve/reduction.hpp"
#include "registered.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Family;
using biyos::identical;
using biyos::Index;
using biyos::kEpsilon;
using biyos::kInfinity;
using biyos::Model;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::basis::Status;
using biyos::presolve::Box;
using biyos::presolve::Cause;
using biyos::presolve::kNone;
using biyos::presolve::Matrix;
using biyos::presolve::Multipliers;
using biyos::presolve::Queue;
using biyos::presolve::Reduction;
using biyos::presolve::Row;
using biyos::test::column;
using biyos::test::Corner;
using biyos::test::Line;
using biyos::test::model_of;
using biyos::test::reduction_of;
using biyos::test::slack_corner;

constexpr Real kFeastol = 1e-6;
constexpr Real kSlack = 1e-14;
constexpr Box kUnused{.lower = {}, .upper = {}};

Line pair(Real first, Real second, Real lower, Real upper)
{
    return {
        .constant = 0.0,
        .terms = {{.variable = 0, .coefficient = first}, {.variable = 1, .coefficient = second}},
        .lower = lower,
        .upper = upper};
}

Model two_columns(std::span<const Line> lines)
{
    return model_of(std::array{column(0.0, 10.0), column(0.0, 10.0)}, lines);
}

Model wide_columns(Real lower, Real upper, std::span<const Line> lines)
{
    return model_of(std::array{column(lower, upper), column(lower, upper)}, lines);
}

void set_tolerance(Model &model, Index row, Real tolerance)
{
    const std::array rows{row};
    const std::array tolerances{tolerance};
    model.set_tolerances(Family::Constraint, rows, tolerances, tolerances);
}

Model booked_partners()
{
    const std::array columns{column(0.0, 10.0),
                             column(0.0, 10.0),
                             column(2.0, 2.0),
                             column(-1.0, -1.0)};
    const std::array lines{
        Line{.constant = 1.0,
             .terms = {{.variable = 0, .coefficient = 1.0},
                       {.variable = 1, .coefficient = 2.0},
                       {.variable = 2, .coefficient = 3.0}},
             .lower = -kInfinity,
             .upper = 20.0},
        Line{.constant = -1.0,
             .terms = {{.variable = 0, .coefficient = -2.0},
                       {.variable = 1, .coefficient = -4.0},
                       {.variable = 2, .coefficient = 1.0},
                       {.variable = 3, .coefficient = 5.0}},
             .lower = -31.0,
             .upper = kInfinity},
    };
    return model_of(columns, lines);
}

Model booked_first()
{
    const std::array columns{column(1.0, 1.0), column(0.0, 10.0), column(0.0, 10.0)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 1, .coefficient = 1.0}, {.variable = 2, .coefficient = 1.0}},
             .lower = -kInfinity,
             .upper = 8.0},
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 3.0},
                       {.variable = 1, .coefficient = 2.0},
                       {.variable = 2, .coefficient = 2.0}},
             .lower = 7.0,
             .upper = kInfinity},
    };
    return model_of(columns, lines);
}

Model noisy_constant(Real upper)
{
    const std::array columns{column(0.0, 10.0), column(0.0, 10.0), column(1e6, 1e6)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0},
                       {.variable = 1, .coefficient = 1.0},
                       {.variable = 2, .coefficient = 1.0}},
             .lower = -kInfinity,
             .upper = 1e6 + 1.0},
        pair(4.0, 4.0, -kInfinity, upper),
    };
    return model_of(columns, lines);
}

Model noisy_shift(Real upper)
{
    const std::array columns{column(0.0, 10.0), column(0.0, 10.0), column(2.5e5, 2.5e5)};
    const std::array lines{
        pair(1.0, 1.0, -kInfinity, 1.0),
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 4.0},
                       {.variable = 1, .coefficient = 4.0},
                       {.variable = 2, .coefficient = 4.0}},
             .lower = -kInfinity,
             .upper = upper},
    };
    return model_of(columns, lines);
}

Model chained_pair(Real crossing)
{
    const std::array columns{column(0.0, 10.0),
                             column(0.0, 10.0),
                             column(1.0, 1.0),
                             column(1.0, 1.0)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0},
                       {.variable = 1, .coefficient = 1.0},
                       {.variable = 2, .coefficient = 1.0}},
             .lower = 3.0,
             .upper = kInfinity},
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 2.0},
                       {.variable = 1, .coefficient = 2.0},
                       {.variable = 3, .coefficient = 2.0}},
             .lower = -kInfinity,
             .upper = 6.0 - 2.0 * crossing},
    };
    return model_of(columns, lines);
}

Model squeezed()
{
    const std::array lines{pair(1.0, 1.0, 0.0, 10.0),
                           pair(2.0, 2.0, 8.0, 30.0),
                           pair(-1.0, -1.0, -4.0, 0.0)};
    return two_columns(lines);
}

Queue rows_of(Index count)
{
    Queue queue;
    for (Index i = 0; i < count; ++i)
    {
        queue.rows.push_back(i);
    }
    return queue;
}

std::vector<Real> stationarity(const Matrix &matrix,
                               std::span<const Real> lambda,
                               std::span<const Real> z)
{
    std::vector<Real> sums(z.begin(), z.end());
    for (Index i = 0; i < matrix.n_rows(); ++i)
    {
        for (const biyos::presolve::Entry &entry : matrix.row_entries(i))
        {
            sums[biyos::to_size(entry.index)] += entry.coefficient * lambda[biyos::to_size(i)];
        }
    }
    return sums;
}

class DuplicateTest : public biyos::test::Registered
{
  protected:
    DuplicateTest()
    {
        env_.options().set_double(Option::FeasAbs, kFeastol);
        env_.options().set_double(Option::FeasRel, kFeastol);
    }

    Reduction reduced(const Model &model)
    {
        Reduction reduction = reduction_of(model);
        made("duplicate")->reduce(rows_of(model.n_constraints()), reduction, changes);
        return reduction;
    }

    Reduction booked(const Model &model, std::span<const Index> columns)
    {
        Reduction reduction = reduction_of(model);
        for (const Index j : columns)
        {
            reduction.matrix.book(j);
        }
        made("duplicate")->reduce(rows_of(model.n_constraints()), reduction, changes);
        return reduction;
    }

    void undo(const Reduction &reduction, const Multipliers &multipliers) const
    {
        const std::unique_ptr<biyos::presolve::Presolver> brick = made("duplicate");
        for (auto step = reduction.steps.rbegin(); step != reduction.steps.rend(); ++step)
        {
            brick->undo(reduction.matrix, *step, kUnused, multipliers);
        }
    }

    Corner cornered(const Reduction &reduction, Index kept, Status status, Real lambda) const
    {
        const std::unique_ptr<biyos::presolve::Presolver> brick = made("duplicate");
        Corner corner = slack_corner(reduction.matrix);
        corner.rows[biyos::to_size(kept)] = status;
        corner.lambda[biyos::to_size(kept)] = lambda;
        for (auto step = reduction.steps.rbegin(); step != reduction.steps.rend(); ++step)
        {
            brick->undo(reduction.matrix, *step, kUnused, corner.vertex());
        }
        return corner;
    }

    std::vector<Status> folded(const Reduction &reduction, std::vector<Status> rows) const
    {
        const std::unique_ptr<biyos::presolve::Presolver> brick = made("duplicate");
        Corner corner = slack_corner(reduction.matrix);
        corner.rows = std::move(rows);
        for (const biyos::presolve::Step &step : reduction.steps)
        {
            brick->forward(reduction.matrix, step, corner.statuses());
        }
        return corner.rows;
    }

    Queue changes;
};

}

TEST_F(DuplicateTest, Scaled)
{
    const std::array lines{pair(2.0, 4.0, 2.0, 16.0), pair(1.0, 2.0, 2.0, 3.0)};
    const Reduction reduction = reduced(two_columns(lines));
    const Row &merged = reduction.matrix.row(0);
    EXPECT_TRUE(identical(merged.bounds.lower, 4.0));
    EXPECT_TRUE(identical(merged.bounds.upper, 6.0));
    EXPECT_EQ(merged.origins.lower.row, 1);
    EXPECT_EQ(merged.origins.upper.row, 1);
    EXPECT_NEAR(merged.bounds.band.absolute, kFeastol * 4.0, kSlack);
    EXPECT_TRUE(identical(merged.bounds.band.relative, 0.0));
    EXPECT_TRUE(merged.kept);
    EXPECT_FALSE(reduction.matrix.row(1).kept);
    ASSERT_EQ(reduction.steps.size(), 1U);
    EXPECT_EQ(reduction.steps[0].row, 1);
    EXPECT_EQ(reduction.steps[0].into, 0);
    EXPECT_EQ(changes.rows, (std::vector<Index>{0}));
    EXPECT_EQ(reduction.matrix.n_tightened(), 1);
    EXPECT_EQ(reduction.matrix.n_removed(), 1);
    EXPECT_FALSE(reduction.conflict.has_value());
}

TEST_F(DuplicateTest, Largest)
{
    const std::array lines{pair(1.0, 1.0, -kInfinity, 0.0), pair(1000.0, 1000.0, -kInfinity, 0.0)};
    const Reduction reduction = reduced(two_columns(lines));
    ASSERT_EQ(reduction.steps.size(), 1U);
    EXPECT_EQ(reduction.steps[0].row, 0);
    EXPECT_EQ(reduction.steps[0].into, 1);
    const Row &stayer = reduction.matrix.row(1);
    EXPECT_TRUE(identical(stayer.bounds.band.absolute, stayer.own.absolute));
    EXPECT_TRUE(identical(stayer.bounds.band.relative, stayer.own.relative));
}

TEST_F(DuplicateTest, OwnTolerance)
{
    const std::array lines{pair(1.0, 1.0, -kInfinity, 1.0), pair(1.0, 1.0, -kInfinity, 1.0)};
    Model model = two_columns(lines);
    set_tolerance(model, 0, 1e-2);
    set_tolerance(model, 1, 1e-8);
    const Reduction reduction = reduced(model);
    const Row &merged = reduction.matrix.row(0);
    EXPECT_FALSE(reduction.matrix.row(1).kept);
    EXPECT_TRUE(identical(merged.bounds.upper, 1.0));
    EXPECT_EQ(merged.origins.upper.row, kNone);
    EXPECT_NEAR(merged.bounds.band.absolute, 1e-8, kSlack);
    EXPECT_TRUE(identical(merged.bounds.band.relative, 0.0));
    EXPECT_TRUE(changes.rows.empty());
    EXPECT_EQ(reduction.matrix.n_tightened(), 0);
}

TEST_F(DuplicateTest, SmallScaleGap)
{
    const std::array lines{pair(1.0, 1.0, 0.0, 1.5), pair(1e-3, 1e-3, 1e-3, kInfinity)};
    Model model = two_columns(lines);
    set_tolerance(model, 1, 1e-3);
    const Reduction reduction = reduced(model);
    const Row &merged = reduction.matrix.row(0);
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_FALSE(reduction.matrix.row(1).kept);
    EXPECT_TRUE(identical(merged.bounds.lower, 1.0));
    EXPECT_TRUE(identical(merged.bounds.upper, 1.5));
    EXPECT_EQ(reduction.matrix.n_pinned(), 0);
}

TEST_F(DuplicateTest, Negative)
{
    const std::array lines{pair(-2.0, -4.0, -10.0, -4.0), pair(1.0, 2.0, 3.0, 4.0)};
    const Reduction reduction = reduced(two_columns(lines));
    const Row &merged = reduction.matrix.row(0);
    EXPECT_TRUE(identical(merged.bounds.lower, -8.0));
    EXPECT_TRUE(identical(merged.bounds.upper, -6.0));
    EXPECT_EQ(merged.origins.lower.row, 1);
    EXPECT_EQ(merged.origins.upper.row, 1);
    EXPECT_FALSE(reduction.matrix.row(1).kept);
}

TEST_F(DuplicateTest, Same)
{
    const std::array lines{pair(1.0, 2.0, 1.0, 8.0), pair(1.0, 2.0, 0.0, 9.0)};
    const Reduction reduction = reduced(two_columns(lines));
    const Row &merged = reduction.matrix.row(0);
    EXPECT_TRUE(identical(merged.bounds.lower, 1.0));
    EXPECT_TRUE(identical(merged.bounds.upper, 8.0));
    EXPECT_EQ(merged.origins.lower.row, kNone);
    EXPECT_TRUE(identical(merged.bounds.band.relative, merged.own.relative));
    EXPECT_FALSE(reduction.matrix.row(1).kept);
    EXPECT_EQ(reduction.steps.size(), 1U);
    EXPECT_TRUE(changes.rows.empty());
    EXPECT_EQ(reduction.matrix.n_tightened(), 0);
}

TEST_F(DuplicateTest, Three)
{
    const std::array lines{pair(1.0, 1.0, 0.0, 10.0),
                           pair(2.0, 2.0, 2.0, 30.0),
                           pair(-1.0, -1.0, -4.0, 0.0)};
    const Reduction reduction = reduced(two_columns(lines));
    const Row &merged = reduction.matrix.row(1);
    EXPECT_TRUE(identical(merged.bounds.lower, 2.0));
    EXPECT_TRUE(identical(merged.bounds.upper, 8.0));
    EXPECT_EQ(merged.origins.lower.row, kNone);
    EXPECT_EQ(merged.origins.upper.row, 2);
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    EXPECT_FALSE(reduction.matrix.row(2).kept);
    ASSERT_EQ(reduction.steps.size(), 2U);
    EXPECT_EQ(reduction.steps[0].row, 0);
    EXPECT_EQ(reduction.steps[0].into, 1);
    EXPECT_EQ(reduction.steps[1].row, 2);
    EXPECT_EQ(reduction.steps[1].into, 1);
}

TEST_F(DuplicateTest, Rounded)
{
    const std::array lines{pair(1.0, 2.0, 1.0, 8.0),
                           pair(2.0, 4.0 + 8.0 * kEpsilon, 4.0, kInfinity)};
    const Reduction reduction = reduced(two_columns(lines));
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(identical(reduction.matrix.row(1).bounds.upper, 16.0));
}

TEST_F(DuplicateTest, OpenRounded)
{
    const std::array lines{pair(1.0, 2.0, 1.0, 8.0),
                           pair(2.0, 4.0 + 8.0 * kEpsilon, 4.0, kInfinity)};
    const Reduction reduction = reduced(wide_columns(0.0, kInfinity, lines));
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(reduction.matrix.row(1).kept);
}

TEST_F(DuplicateTest, OpenExact)
{
    const std::array lines{pair(1.0, -7.0, 1.0, 8.0), pair(3.0, -21.0, 4.0, kInfinity)};
    const Reduction reduction = reduced(wide_columns(-kInfinity, kInfinity, lines));
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(identical(reduction.matrix.row(1).bounds.upper, 24.0));
}

TEST_F(DuplicateTest, FarColumns)
{
    const std::array lines{pair(1.0, -1.0, -kInfinity, 0.0),
                           pair(1.0, -1.0 - 2.0 * kEpsilon, -1.0, kInfinity)};
    const Reduction reduction = reduced(wide_columns(1e12, 2e12, lines));
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(reduction.matrix.row(1).kept);
}

TEST_F(DuplicateTest, MismatchBand)
{
    const Real far = std::ldexp(1.0, 30);
    const std::array lines{pair(2.0, 4.0, -kInfinity, 1.0),
                           pair(1.0, 2.0 + 2.0 * kEpsilon, -kInfinity, 0.0)};
    const Reduction reduction = reduced(wide_columns(-far, 0.0, lines));
    const Row &merged = reduction.matrix.row(0);
    const Real mismatch = 2.0 * kEpsilon * (far + kFeastol * far);
    EXPECT_FALSE(reduction.matrix.row(1).kept);
    EXPECT_TRUE(identical(merged.bounds.upper, 0.0));
    EXPECT_NEAR(merged.bounds.band.absolute, 2.0 * (kFeastol - mismatch), kSlack);
    EXPECT_NEAR(merged.origins.upper.reach, 2.0 * (kFeastol + mismatch), kSlack);
}

TEST_F(DuplicateTest, NotParallel)
{
    const std::array lines{pair(1.0, 2.0, 1.0, 8.0),
                           pair(2.0, 4.0 + 16.0 * kEpsilon, 4.0, kInfinity)};
    const Reduction reduction = reduced(two_columns(lines));
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(reduction.matrix.row(1).kept);
    EXPECT_TRUE(reduction.steps.empty());
}

TEST_F(DuplicateTest, Separated)
{
    const std::array lines{pair(1.0, 2.0 - 3.0 * kEpsilon, -kInfinity, 8.0),
                           pair(1.0, 2.0, -kInfinity, 8.0),
                           pair(1.0, 2.0 + 4.0 * kEpsilon, -kInfinity, 8.0)};
    const Reduction reduction = reduced(two_columns(lines));
    ASSERT_EQ(reduction.steps.size(), 1U);
    EXPECT_EQ(reduction.steps[0].row, 1);
    EXPECT_EQ(reduction.steps[0].into, 0);
    EXPECT_TRUE(reduction.matrix.row(2).kept);
}

TEST_F(DuplicateTest, NotTransitive)
{
    const std::array columns{column(0.0, 10.0), column(0.0, 10.0), column(0.0, 10.0)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0},
                       {.variable = 1, .coefficient = 2.0},
                       {.variable = 2, .coefficient = 5.0}},
             .lower = -kInfinity,
             .upper = 8.0},
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 2.0},
                       {.variable = 1, .coefficient = 4.0 + 4.0 * kEpsilon},
                       {.variable = 2, .coefficient = 10.0 + 24.0 * kEpsilon}},
             .lower = -kInfinity,
             .upper = 16.0},
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0},
                       {.variable = 1, .coefficient = 2.0 + 4.0 * kEpsilon},
                       {.variable = 2, .coefficient = 5.0 - 12.0 * kEpsilon}},
             .lower = -kInfinity,
             .upper = 8.0},
    };
    const Reduction reduction = reduced(model_of(columns, lines));
    ASSERT_EQ(reduction.steps.size(), 1U);
    EXPECT_EQ(reduction.steps[0].row, 0);
    EXPECT_EQ(reduction.steps[0].into, 1);
    EXPECT_TRUE(reduction.matrix.row(2).kept);
}

TEST_F(DuplicateTest, ColumnOrder)
{
    const std::array columns{column(0.0, 10.0), column(0.0, 10.0), column(0.0, 10.0)};
    const std::array lines{
        pair(1.0, 2.0, -kInfinity, 8.0),
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0}, {.variable = 2, .coefficient = 2.0}},
             .lower = -kInfinity,
             .upper = 8.0},
        pair(2.0, 4.0, -kInfinity, 16.0),
    };
    const Reduction reduction = reduced(model_of(columns, lines));
    ASSERT_EQ(reduction.steps.size(), 1U);
    EXPECT_EQ(reduction.steps[0].row, 0);
    EXPECT_EQ(reduction.steps[0].into, 2);
    EXPECT_TRUE(reduction.matrix.row(1).kept);
}

TEST_F(DuplicateTest, Order)
{
    const std::array lines{pair(1.0, 3.0, -kInfinity, 8.0),
                           pair(1.0, 2.0, -kInfinity, 8.0),
                           pair(2.0, 6.0, -kInfinity, 8.0),
                           pair(3.0, 6.0, -kInfinity, 8.0)};
    const Reduction reduction = reduced(two_columns(lines));
    ASSERT_EQ(reduction.steps.size(), 2U);
    EXPECT_EQ(reduction.steps[0].row, 1);
    EXPECT_EQ(reduction.steps[0].into, 3);
    EXPECT_EQ(reduction.steps[1].row, 0);
    EXPECT_EQ(reduction.steps[1].into, 2);
}

TEST_F(DuplicateTest, SignsDiffer)
{
    const std::array lines{pair(1.0, 2.0, 1.0, 8.0), pair(1.0, -2.0, 4.0, kInfinity)};
    const Reduction reduction = reduced(two_columns(lines));
    EXPECT_TRUE(reduction.matrix.row(1).kept);
    EXPECT_TRUE(reduction.steps.empty());
}

TEST_F(DuplicateTest, OtherColumns)
{
    const std::array columns{column(0.0, 10.0), column(0.0, 10.0), column(0.0, 10.0)};
    const std::array lines{
        pair(1.0, 1.0, 1.0, 8.0),
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0}, {.variable = 2, .coefficient = 1.0}},
             .lower = 2.0,
             .upper = 4.0},
    };
    const Reduction reduction = reduced(model_of(columns, lines));
    EXPECT_TRUE(reduction.matrix.row(1).kept);
    EXPECT_TRUE(reduction.steps.empty());
}

TEST_F(DuplicateTest, Subset)
{
    const std::array columns{column(0.0, 10.0), column(0.0, 10.0), column(0.0, 10.0)};
    const std::array lines{
        pair(1.0, 1.0, 1.0, 8.0),
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0},
                       {.variable = 1, .coefficient = 1.0},
                       {.variable = 2, .coefficient = 1.0}},
             .lower = 2.0,
             .upper = 4.0},
    };
    const Reduction reduction = reduced(model_of(columns, lines));
    EXPECT_TRUE(reduction.matrix.row(1).kept);
    EXPECT_TRUE(reduction.steps.empty());
}

TEST_F(DuplicateTest, AfterFixing)
{
    const std::array columns{column(0.0, 10.0), column(0.0, 10.0), column(2.0, 2.0)};
    const std::array lines{
        Line{.constant = 1.0,
             .terms = {{.variable = 0, .coefficient = 1.0},
                       {.variable = 1, .coefficient = 1.0},
                       {.variable = 2, .coefficient = 3.0}},
             .lower = 0.0,
             .upper = 20.0},
        Line{.constant = -1.0,
             .terms = {{.variable = 0, .coefficient = 2.0},
                       {.variable = 1, .coefficient = 2.0},
                       {.variable = 2, .coefficient = -1.0}},
             .lower = 4.0,
             .upper = 40.0},
    };
    const Model model = model_of(columns, lines);
    const Reduction unbooked = reduced(model);
    EXPECT_TRUE(unbooked.matrix.row(0).kept);
    const Reduction reduction = booked(model, std::array<Index, 1>{2});
    const Row &merged = reduction.matrix.row(1);
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(identical(merged.bounds.lower, 4.0));
    EXPECT_TRUE(identical(merged.bounds.upper, 23.0));
    EXPECT_EQ(merged.origins.upper.row, 0);
}

TEST_F(DuplicateTest, EqualitiesMeet)
{
    const std::array lines{pair(1.0, 1.0, 1.0, 1.0), pair(3.0, 3.0, 3.0 + 3e-7, 3.0 + 3e-7)};
    const Reduction reduction = reduced(two_columns(lines));
    const Row &merged = reduction.matrix.row(1);
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(identical(merged.bounds.lower, 3.0 + 3e-7));
    EXPECT_TRUE(identical(merged.bounds.upper, 3.0 + 3e-7));
    EXPECT_EQ(merged.origins.upper.row, 0);
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    EXPECT_EQ(reduction.matrix.n_pinned(), 1);
}

TEST_F(DuplicateTest, EqualitiesBelow)
{
    const std::array lines{pair(1.0, 1.0, 1.0, 1.0), pair(3.0, 3.0, 3.0 - 3e-7, 3.0 - 3e-7)};
    const Reduction reduction = reduced(two_columns(lines));
    const Row &merged = reduction.matrix.row(1);
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(identical(merged.bounds.lower, 3.0 - 3e-7));
    EXPECT_TRUE(identical(merged.bounds.upper, 3.0 - 3e-7));
    EXPECT_EQ(merged.origins.lower.row, 0);
}

TEST_F(DuplicateTest, OutsideOwn)
{
    const Real merged_value = 3.0 * (1.0 + 1.5e-6);
    const std::array lines{pair(1.0, 1.0, 1.0, 1.0), pair(3.0, 3.0, merged_value, merged_value)};
    const Reduction reduction = reduced(two_columns(lines));
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(reduction.matrix.row(1).kept);
    EXPECT_TRUE(identical(reduction.matrix.row(1).bounds.lower, merged_value));
    EXPECT_TRUE(identical(reduction.matrix.row(1).bounds.upper, merged_value));
    EXPECT_EQ(reduction.matrix.row(1).origins.lower.row, kNone);
    EXPECT_TRUE(reduction.steps.empty());
}

TEST_F(DuplicateTest, OutsideBox)
{
    const std::array lines{pair(1.0, 1.0, 0.0, 1.0), pair(2.0, 2.0, 2.000003, kInfinity)};
    const Reduction reduction = reduced(two_columns(lines));
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(reduction.matrix.row(1).kept);
}

TEST_F(DuplicateTest, RefusedOnce)
{
    const Real refused = 3.0 * (1.0 + 1.5e-6);
    const std::array lines{pair(1.0, 1.0, 1.0, 1.0),
                           pair(2.0, 2.0, -kInfinity, 10.0),
                           pair(3.0, 3.0, refused, refused)};
    const Reduction reduction = reduced(two_columns(lines));
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_FALSE(reduction.matrix.row(1).kept);
    ASSERT_EQ(reduction.steps.size(), 1U);
    EXPECT_EQ(reduction.steps[0].into, 2);
}

TEST_F(DuplicateTest, Conflict)
{
    const Real merged_value = 3.0 * (1.0 + 3e-6);
    const std::array lines{pair(1.0, 1.0, 1.0, 1.0), pair(3.0, 3.0, merged_value, merged_value)};
    const Reduction reduction = reduced(two_columns(lines));
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->family, Family::Constraint);
    EXPECT_EQ(reduction.conflict->index, 0);
    EXPECT_EQ(reduction.conflict->other, 1);
    EXPECT_EQ(reduction.conflict->cause, Cause::Doubt);
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(identical(reduction.matrix.row(1).bounds.lower, merged_value));
    EXPECT_TRUE(reduction.steps.empty());
}

TEST_F(DuplicateTest, CrossingWithin)
{
    const Real lower = 2.0 * (1.0 + 7.5e-7);
    const std::array lines{pair(1.0, 1.0, -kInfinity, 1.0), pair(2.0, 2.0, lower, kInfinity)};
    const Reduction reduction = reduced(two_columns(lines));
    const Row &merged = reduction.matrix.row(1);
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(identical(merged.bounds.lower, lower));
    EXPECT_TRUE(identical(merged.bounds.upper, lower));
}

TEST_F(DuplicateTest, CrossingBeyond)
{
    const std::array lines{pair(1.0, 1.0, -kInfinity, 1.0),
                           pair(2.0, 2.0, 2.0 * (1.0 + 2.5e-6), kInfinity)};
    const Reduction reduction = reduced(two_columns(lines));
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->index, 0);
    EXPECT_EQ(reduction.conflict->other, 1);
}

TEST_F(DuplicateTest, Quadratic)
{
    Model model = two_columns(std::array{pair(1.0, 2.0, 1.0, 8.0), pair(3.0, 6.0, 6.0, 30.0)});
    model.add_quadratic_terms(std::array<Index, 1>{1},
                              std::array<Offset, 2>{0, 1},
                              {{.row = 0, .column = 0, .coefficient = 1.0}});
    const Reduction reduction = reduced(model);
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(reduction.steps.empty());
}

TEST_F(DuplicateTest, RemovedSkipped)
{
    const std::array lines{pair(1.0, 2.0, 1.0, 8.0), pair(3.0, 6.0, 6.0, 30.0)};
    Reduction reduction = reduction_of(two_columns(lines));
    reduction.matrix.remove(1);
    made("duplicate")->reduce(rows_of(2), reduction, changes);
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(reduction.steps.empty());
}

TEST_F(DuplicateTest, Interleaved)
{
    const std::array lines{pair(1.0, 1.0, 1.0, 8.0),
                           Line{.constant = 0.0,
                                .terms = {{.variable = 0, .coefficient = 1.0}},
                                .lower = 0.0,
                                .upper = 5.0},
                           pair(2.0, 2.0, 4.0, kInfinity)};
    const Reduction reduction = reduced(two_columns(lines));
    EXPECT_TRUE(reduction.matrix.row(1).kept);
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(identical(reduction.matrix.row(2).bounds.upper, 16.0));
}

TEST_F(DuplicateTest, BookedFirst)
{
    const Reduction reduction = booked(booked_first(), std::array<Index, 1>{0});
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(identical(reduction.matrix.row(1).bounds.upper, 19.0));
}

TEST_F(DuplicateTest, WithinRounding)
{
    const Real below = 1e6 - 3.0 * std::ldexp(1.0, -33);
    const std::array lines{pair(4.0, 4.0, -kInfinity, 4e6), pair(1.0, 1.0, -kInfinity, below)};
    const Reduction reduction = reduced(two_columns(lines));
    EXPECT_FALSE(reduction.matrix.row(1).kept);
    EXPECT_TRUE(identical(reduction.matrix.row(0).bounds.upper, 4e6));
    EXPECT_EQ(reduction.matrix.n_tightened(), 0);
}

TEST_F(DuplicateTest, NoisyConstant)
{
    const Real upper = 4.0 + std::ldexp(1.0, -31);
    const Reduction reduction = booked(noisy_constant(upper), std::array<Index, 1>{2});
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(identical(reduction.matrix.row(1).bounds.upper, upper));
    EXPECT_EQ(reduction.matrix.n_tightened(), 0);
}

TEST_F(DuplicateTest, NoisyShift)
{
    const Real upper = 1e6 + 4.0 + std::ldexp(1.0, -32);
    const Reduction reduction = booked(noisy_shift(upper), std::array<Index, 1>{2});
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(identical(reduction.matrix.row(1).bounds.upper, upper));
    EXPECT_EQ(reduction.matrix.n_tightened(), 0);
}

TEST_F(DuplicateTest, ChainedMeet)
{
    const Reduction reduction = booked(chained_pair(2.5e-6), std::array<Index, 2>{2, 3});
    const Row &merged = reduction.matrix.row(1);
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(identical(merged.bounds.lower, 6.0 - 5e-6));
    EXPECT_TRUE(identical(merged.bounds.upper, 6.0 - 5e-6));
    EXPECT_NEAR(merged.origins.lower.reach, 1e-5, kSlack);
}

TEST_F(DuplicateTest, ChainedCrossed)
{
    const Reduction reduction = booked(chained_pair(8.5e-6), std::array<Index, 2>{2, 3});
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->index, 0);
    EXPECT_EQ(reduction.conflict->other, 1);
}

TEST_F(DuplicateTest, HugeKept)
{
    const std::array lines{pair(1.0, 1.0, -kInfinity, 1.0), pair(1e-300, 1e-300, 1e-300, 1e10)};
    const Reduction reduction = reduced(two_columns(lines));
    EXPECT_TRUE(reduction.matrix.row(1).kept);
    EXPECT_TRUE(reduction.steps.empty());
}

TEST_F(DuplicateTest, HugeSkipped)
{
    const std::array lines{pair(1.0, 1.0, -kInfinity, 1.0),
                           pair(1e-300, 1e-300, -kInfinity, 1e10),
                           pair(1e-300, 1e-300, -kInfinity, 5e-301)};
    const Reduction reduction = reduced(two_columns(lines));
    EXPECT_TRUE(reduction.matrix.row(1).kept);
    EXPECT_FALSE(reduction.matrix.row(2).kept);
    ASSERT_EQ(reduction.steps.size(), 1U);
    EXPECT_EQ(reduction.steps[0].into, 0);
}

TEST_F(DuplicateTest, ConflictStops)
{
    const Real merged_value = 3.0 * (1.0 + 3e-6);
    const std::array lines{pair(1.0, 1.0, 1.0, 1.0),
                           pair(3.0, 3.0, merged_value, merged_value),
                           pair(2.0, 2.0, -kInfinity, 10.0)};
    const Reduction reduction = reduced(two_columns(lines));
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->index, 0);
    EXPECT_TRUE(reduction.matrix.row(2).kept);
    EXPECT_TRUE(reduction.steps.empty());
}

TEST_F(DuplicateTest, UndoMerged)
{
    const Reduction reduction = booked(booked_partners(), std::array<Index, 2>{2, 3});
    const Row &merged = reduction.matrix.row(1);
    ASSERT_FALSE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(identical(merged.bounds.lower, -30.0));
    EXPECT_EQ(merged.origins.lower.row, 0);
    std::array<Real, 2> lambda{0.0, 3.0};
    std::array<Real, 4> z{0.5, -1.0, 2.0, 0.25};
    const std::vector<Real> before = stationarity(reduction.matrix, lambda, z);
    undo(reduction, Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], -6.0));
    EXPECT_TRUE(identical(lambda[1], 0.0));
    EXPECT_TRUE(identical(z[0], 0.5));
    EXPECT_TRUE(identical(z[1], -1.0));
    const std::vector<Real> after = stationarity(reduction.matrix, lambda, z);
    for (std::size_t j = 0; j < before.size(); ++j)
    {
        SCOPED_TRACE(j);
        EXPECT_TRUE(identical(before[j], after[j]));
    }
}

TEST_F(DuplicateTest, UndoOwnSide)
{
    const Reduction reduction = booked(booked_partners(), std::array<Index, 2>{2, 3});
    std::array<Real, 2> lambda{0.0, -2.0};
    std::array<Real, 4> z{0.0, 0.0, 0.0, 0.0};
    undo(reduction, Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], 0.0));
    EXPECT_TRUE(identical(lambda[1], -2.0));
    EXPECT_TRUE(identical(z[2], 0.0));
}

TEST_F(DuplicateTest, UndoOwnUpper)
{
    const std::array lines{pair(2.0, 4.0, 2.0, 16.0), pair(1.0, 2.0, 2.0, 100.0)};
    const Reduction reduction = reduced(two_columns(lines));
    ASSERT_EQ(reduction.matrix.row(0).origins.lower.row, 1);
    std::array<Real, 2> lambda{-3.0, 0.0};
    std::array<Real, 2> z{0.0, 0.0};
    undo(reduction, Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], -3.0));
    EXPECT_TRUE(identical(lambda[1], 0.0));
}

TEST_F(DuplicateTest, UndoThree)
{
    const std::array lines{pair(1.0, 1.0, 0.0, 10.0),
                           pair(2.0, 2.0, 2.0, 30.0),
                           pair(-1.0, -1.0, -4.0, 0.0)};
    const Reduction reduction = reduced(two_columns(lines));
    std::array<Real, 3> lambda{0.0, -2.0, 0.0};
    std::array<Real, 2> z{0.0, 0.0};
    undo(reduction, Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], 0.0));
    EXPECT_TRUE(identical(lambda[1], 0.0));
    EXPECT_TRUE(identical(lambda[2], 4.0));
}

TEST_F(DuplicateTest, Forward)
{
    const Reduction reduction = booked(booked_partners(), std::array<Index, 2>{2, 3});
    ASSERT_EQ(reduction.steps.size(), 1U);
    std::array<Real, 2> lambda{1.5, 0.0};
    std::array<Real, 4> z{0.5, -1.0, 2.0, 0.25};
    const std::vector<Real> before = stationarity(reduction.matrix, lambda, z);
    const Multipliers multipliers{.rows = lambda, .bounds = z};
    made("duplicate")->forward(reduction.matrix, reduction.steps[0], multipliers);
    EXPECT_TRUE(identical(lambda[0], 0.0));
    EXPECT_TRUE(identical(lambda[1], -0.75));
    const std::vector<Real> after = stationarity(reduction.matrix, lambda, z);
    for (std::size_t j = 0; j < before.size(); ++j)
    {
        SCOPED_TRACE(j);
        EXPECT_TRUE(identical(before[j], after[j]));
    }
}

TEST_F(DuplicateTest, BasisSwap)
{
    const std::array lines{pair(2.0, 4.0, 2.0, 16.0), pair(1.0, 2.0, 2.0, 3.0)};
    const Reduction reduction = reduced(two_columns(lines));
    const Corner lower = cornered(reduction, 0, Status::Lower, 3.0);
    EXPECT_EQ(lower.rows, (std::vector{Status::Basic, Status::Lower}));
    EXPECT_EQ(lower.lambda, (std::vector{0.0, 6.0}));
    const Corner upper = cornered(reduction, 0, Status::Upper, -3.0);
    EXPECT_EQ(upper.rows, (std::vector{Status::Basic, Status::Upper}));
    EXPECT_EQ(upper.lambda, (std::vector{0.0, -6.0}));
}

TEST_F(DuplicateTest, BasisNegative)
{
    const std::array lines{pair(-2.0, -4.0, -10.0, -4.0), pair(1.0, 2.0, 3.0, 4.0)};
    const Reduction reduction = reduced(two_columns(lines));
    const Corner lower = cornered(reduction, 0, Status::Lower, 3.0);
    EXPECT_EQ(lower.rows, (std::vector{Status::Basic, Status::Upper}));
    EXPECT_EQ(lower.lambda, (std::vector{0.0, -6.0}));
    const Corner upper = cornered(reduction, 0, Status::Upper, -3.0);
    EXPECT_EQ(upper.rows, (std::vector{Status::Basic, Status::Lower}));
    EXPECT_EQ(upper.lambda, (std::vector{0.0, 6.0}));
}

TEST_F(DuplicateTest, BasisOwnSide)
{
    const std::array lines{pair(2.0, 4.0, 2.0, 16.0), pair(1.0, 2.0, 2.0, 100.0)};
    const Reduction reduction = reduced(two_columns(lines));
    const Corner own = cornered(reduction, 0, Status::Upper, -3.0);
    EXPECT_EQ(own.rows, (std::vector{Status::Upper, Status::Basic}));
    EXPECT_EQ(own.lambda, (std::vector{-3.0, 0.0}));
    const Corner basic = cornered(reduction, 0, Status::Basic, 0.0);
    EXPECT_EQ(basic.rows, (std::vector{Status::Basic, Status::Basic}));
}

TEST_F(DuplicateTest, BasisStatusLeads)
{
    const std::array lines{pair(2.0, 4.0, 2.0, 16.0), pair(1.0, 2.0, 2.0, 3.0)};
    const Reduction reduction = reduced(two_columns(lines));
    for (const Real lambda : {0.0, -1e-9, std::nan("")})
    {
        const Corner corner = cornered(reduction, 0, Status::Lower, lambda);
        EXPECT_EQ(corner.rows, (std::vector{Status::Basic, Status::Lower})) << lambda;
    }
}

TEST_F(DuplicateTest, BasisChain)
{
    const Reduction reduction = reduced(squeezed());
    ASSERT_EQ(reduction.steps.size(), 2U);
    ASSERT_EQ(reduction.steps[0].into, 1);
    ASSERT_EQ(reduction.steps[1].into, 1);
    const Row &merged = reduction.matrix.row(1);
    ASSERT_TRUE(identical(merged.bounds.lower, merged.bounds.upper));
    for (const Status status : {Status::Lower, Status::Upper})
    {
        const Corner raised = cornered(reduction, 1, status, 2.0);
        EXPECT_EQ(raised.rows, (std::vector{Status::Basic, Status::Lower, Status::Basic}));
        EXPECT_EQ(raised.lambda, (std::vector{0.0, 2.0, 0.0}));
        const Corner pressed = cornered(reduction, 1, status, -2.0);
        EXPECT_EQ(pressed.rows, (std::vector{Status::Basic, Status::Basic, Status::Lower}));
        EXPECT_EQ(pressed.lambda, (std::vector{0.0, 0.0, 4.0}));
    }
}

TEST_F(DuplicateTest, BasisEquality)
{
    const std::array merged{pair(2.0, 2.0, 0.0, 30.0), pair(-1.0, -1.0, -4.0, -4.0)};
    const Reduction taken = reduced(two_columns(merged));
    ASSERT_EQ(taken.steps.size(), 1U);
    for (const Real lambda : {2.0, -2.0, 0.0})
    {
        const Corner corner = cornered(taken, 0, Status::Upper, lambda);
        EXPECT_EQ(corner.rows, (std::vector{Status::Basic, Status::Lower})) << lambda;
    }
    const std::array given{pair(2.0, 2.0, 8.0, 8.0), pair(-1.0, -1.0, -30.0, 0.0)};
    const Reduction own = reduced(two_columns(given));
    ASSERT_EQ(own.steps.size(), 1U);
    for (const Real lambda : {2.0, -2.0, 0.0})
    {
        const Corner corner = cornered(own, 0, Status::Upper, lambda);
        EXPECT_EQ(corner.rows, (std::vector{Status::Lower, Status::Basic})) << lambda;
        EXPECT_TRUE(identical(corner.lambda[0], lambda));
    }
}

TEST_F(DuplicateTest, BasisBooked)
{
    const Reduction reduction = booked(booked_partners(), std::array<Index, 2>{2, 3});
    const Corner corner = cornered(reduction, 1, Status::Lower, 3.0);
    EXPECT_EQ(corner.rows, (std::vector{Status::Upper, Status::Basic}));
    EXPECT_EQ(corner.lambda, (std::vector{-6.0, 0.0}));
    EXPECT_EQ(corner.z, (std::vector{0.0, 0.0, 21.0, 15.0}));
    EXPECT_EQ(corner.columns, std::vector(4, Status::Lower));
}

TEST_F(DuplicateTest, BasisStale)
{
    const std::array lines{pair(2.0, 4.0, 2.0, 16.0), pair(1.0, 2.0, 2.0, 3.0)};
    const Reduction reduction = reduced(two_columns(lines));
    Corner corner = slack_corner(reduction.matrix);
    corner.rows = {Status::Basic, Status::Upper};
    made("duplicate")->undo(reduction.matrix, reduction.steps[0], kUnused, corner.vertex());
    EXPECT_EQ(corner.rows, (std::vector{Status::Basic, Status::Basic}));
}

TEST_F(DuplicateTest, BasisForward)
{
    const std::array lines{pair(-2.0, -4.0, -10.0, -4.0), pair(1.0, 2.0, 3.0, 4.0)};
    const Reduction reduction = reduced(two_columns(lines));
    EXPECT_EQ(folded(reduction, {Status::Basic, Status::Lower}),
              (std::vector{Status::Upper, Status::Basic}));
    EXPECT_EQ(folded(reduction, {Status::Basic, Status::Upper}),
              (std::vector{Status::Lower, Status::Basic}));
    EXPECT_EQ(folded(reduction, {Status::Basic, Status::Basic}),
              (std::vector{Status::Basic, Status::Basic}));
    EXPECT_EQ(folded(reduction, {Status::Lower, Status::Upper}),
              (std::vector{Status::Lower, Status::Basic}));
}

TEST_F(DuplicateTest, BasisForwardChain)
{
    const Reduction reduction = reduced(squeezed());
    EXPECT_EQ(folded(reduction, {Status::Basic, Status::Basic, Status::Lower}),
              (std::vector{Status::Basic, Status::Upper, Status::Basic}));
    EXPECT_EQ(folded(reduction, {Status::Upper, Status::Basic, Status::Basic}),
              (std::vector{Status::Basic, Status::Upper, Status::Basic}));
}

TEST_F(DuplicateTest, BasisForwardEquality)
{
    const std::array upper{pair(2.0, 2.0, 8.0, 20.0), pair(1.0, 1.0, 4.0, 4.0)};
    EXPECT_EQ(folded(reduced(two_columns(upper)), {Status::Basic, Status::Lower}),
              (std::vector{Status::Upper, Status::Basic}));
    const std::array lower{pair(2.0, 2.0, 0.0, 8.0), pair(-1.0, -1.0, -4.0, -4.0)};
    EXPECT_EQ(folded(reduced(two_columns(lower)), {Status::Basic, Status::Lower}),
              (std::vector{Status::Lower, Status::Basic}));
}
