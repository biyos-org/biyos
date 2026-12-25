#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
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
#include <cstddef>
#include <memory>
#include <span>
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
using biyos::Tolerances;
using biyos::Variable;
using biyos::basis::Status;
using biyos::presolve::Box;
using biyos::presolve::Cause;
using biyos::presolve::Column;
using biyos::presolve::kNone;
using biyos::presolve::Multipliers;
using biyos::presolve::Queue;
using biyos::presolve::Reduction;
using biyos::test::column;
using biyos::test::Corner;
using biyos::test::Line;
using biyos::test::model_of;
using biyos::test::reduction_of;
using biyos::test::Sides;
using biyos::test::sides_of;
using biyos::test::slack_corner;
using biyos::test::tolerances_at;

constexpr Real kFeastol = 1e-6;
constexpr Real kCoarse = 1e-3;
constexpr std::array<Index, 1> kFirst{0};
constexpr Real kSlop = 4.0;
const Real kAbove = std::nextafter(1.0, 2.0);

void expect_slack(Real band, Real allowance, Real size, Real scale)
{
    EXPECT_LE(band, allowance / scale);
    EXPECT_GE(band, (allowance - kSlop * kEpsilon * size) / scale);
}

Line single(Real coefficient, Real constant, Real lower, Real upper)
{
    return {.constant = constant,
            .terms = {{.variable = 0, .coefficient = coefficient}},
            .lower = lower,
            .upper = upper};
}

Model one_column(Variable variable, std::span<const Line> lines)
{
    return model_of(std::array{variable}, lines);
}

Model one_row(Variable variable, const Line &line)
{
    return one_column(variable, std::array{line});
}

Model pinned_partner()
{
    const std::array columns{column(0.0, 10.0), column(1.0, 1.0)};
    const std::array lines{
        single(2.0, 0.0, 6.0, 6.0),
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}},
             .lower = -kInfinity,
             .upper = 10.0},
    };
    return model_of(columns, lines);
}

Model chained_partner()
{
    const std::array columns{column(0.0, 5.0), column(1.0, 1.0)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}},
             .lower = 2.0,
             .upper = kInfinity},
        single(1.0, 0.0, -kInfinity, 1.0 - 3.5e-6),
    };
    return model_of(columns, lines);
}

Line shifted(Real coefficient, Real lower, Real upper)
{
    return {
        .constant = 0.0,
        .terms = {{.variable = 0, .coefficient = coefficient}, {.variable = 1, .coefficient = 1.0}},
        .lower = lower,
        .upper = upper};
}

Model offset_row(Variable variable, Real offset, const Line &line)
{
    return model_of(std::array{variable, column(offset, offset)}, std::array{line});
}

Model thin()
{
    Model model = offset_row(column(0.0, kInfinity),
                             99.9862874527135,
                             shifted(-1e-300, 99.98628745271348, kInfinity));
    const std::array<Index, 1> row{0};
    model.set_tolerances(Family::Constraint, row, std::array{0.0}, std::array{1e-16});
    return model;
}

Model pinned_chain()
{
    const std::array columns{column(0.0, 2.0), column(0.0, 2.0), column(0.0, 5.0)};
    const std::array lines{
        single(1.0, 0.0, 1.0000005, 1.0000005),
        Line{.constant = 0.0,
             .terms = {{.variable = 1, .coefficient = 1.0}},
             .lower = 0.9999995,
             .upper = 0.9999995},
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1000.0},
                       {.variable = 1, .coefficient = -1000.0},
                       {.variable = 2, .coefficient = 1.0}},
             .lower = -kInfinity,
             .upper = 3.0},
    };
    return model_of(columns, lines);
}

Model quadratic_beside()
{
    Model model =
        one_column(column(0.0, 10.0),
                   std::array{single(1.0, 0.0, 1.0, kInfinity), single(1.0, 0.0, -kInfinity, 4.0)});
    model.add_quadratic_terms(std::array<Index, 1>{1},
                              std::array<Offset, 2>{0, 1},
                              {{.row = 0, .column = 0, .coefficient = 1.0}});
    return model;
}

Model squeezed()
{
    return one_column(
        column(0.0, 10.0),
        std::array{single(1.0, 0.0, -kInfinity, 2.0), single(-2.0, 0.0, -kInfinity, -4.0)});
}

const Queue kRow{.rows = {0}, .columns = {}};
const Queue kRows{.rows = {0, 1}, .columns = {}};
const Queue kThreeRows{.rows = {0, 1, 2}, .columns = {}};

struct Undone
{
    Real row;
    Real column;
};

class SingletonTest : public biyos::test::Registered
{
  protected:
    SingletonTest()
    {
        env_.options().set_double(Option::FeasAbs, kFeastol);
        env_.options().set_double(Option::FeasRel, kFeastol);
    }

    Reduction reduced(const Model &model, const Queue &queue)
    {
        Reduction reduction = reduction_of(model);
        made("singleton")->reduce(queue, reduction, changes);
        return reduction;
    }

    Reduction reduced_beside(const Model &model, const Queue &queue)
    {
        Reduction reduction = reduction_of(model);
        reduction.matrix.book(1);
        made("singleton")->reduce(queue, reduction, changes);
        return reduction;
    }

    void undo(const Reduction &reduction, const Multipliers &multipliers) const
    {
        undo(reduction, sides_of(reduction.matrix).box(), multipliers);
    }

    void undo(const Reduction &reduction, const Box &box, const Multipliers &multipliers) const
    {
        const std::unique_ptr<biyos::presolve::Presolver> brick = made("singleton");
        for (auto step = reduction.steps.rbegin(); step != reduction.steps.rend(); ++step)
        {
            brick->undo(reduction.matrix, *step, box, multipliers);
        }
    }

    Undone undone(const Reduction &reduction, const Sides &node, Real z) const
    {
        std::array<Real, 1> lambda{0.0};
        std::array<Real, 1> bounds{z};
        undo(reduction, node.box(), Multipliers{.rows = lambda, .bounds = bounds});
        return {.row = lambda[0], .column = bounds[0]};
    }

    Corner cornered(const Reduction &reduction, const Sides &node, Status status, Real z) const
    {
        const std::unique_ptr<biyos::presolve::Presolver> brick = made("singleton");
        const Box box = node.box();
        Corner corner = slack_corner(reduction.matrix);
        corner.columns[0] = status;
        corner.z[0] = z;
        for (auto step = reduction.steps.rbegin(); step != reduction.steps.rend(); ++step)
        {
            brick->undo(reduction.matrix, *step, box, corner.vertex());
        }
        return corner;
    }

    Corner cornered(const Reduction &reduction, Status status, Real z) const
    {
        return cornered(reduction, sides_of(reduction.matrix), status, z);
    }

    Corner folded(const Reduction &reduction, Status row, Status status) const
    {
        Corner corner = slack_corner(reduction.matrix);
        corner.rows[0] = row;
        corner.columns[0] = status;
        made("singleton")->forward(reduction.matrix, reduction.steps[0], corner.statuses());
        return corner;
    }

    Reduction banded()
    {
        return reduced(one_row(column(0.0, 10.0), single(2.0, 1.0, 3.0, 5.0)), kRow);
    }

    Queue changes;
};

}

TEST_F(SingletonTest, Lower)
{
    const Reduction reduction =
        reduced(one_row(column(0.0, 10.0), single(2.0, 1.0, 3.0, kInfinity)), kRow);
    const Column &bounded = reduction.matrix.column(0);
    EXPECT_TRUE(identical(bounded.bounds.lower, 1.0));
    EXPECT_TRUE(identical(bounded.bounds.upper, 10.0));
    EXPECT_EQ(bounded.origins.lower.row, 0);
    EXPECT_EQ(bounded.origins.upper.row, kNone);
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    ASSERT_EQ(reduction.steps.size(), 1U);
    EXPECT_EQ(reduction.steps[0].row, 0);
    EXPECT_EQ(reduction.steps[0].column, 0);
    EXPECT_EQ(changes.columns, (std::vector<Index>{0}));
    EXPECT_EQ(reduction.matrix.n_tightened(), 1);
    EXPECT_FALSE(reduction.conflict.has_value());
}

TEST_F(SingletonTest, BothSides)
{
    const Reduction reduction =
        reduced(one_row(column(0.0, 10.0), single(2.0, 1.0, 3.0, 5.0)), kRow);
    const Column &bounded = reduction.matrix.column(0);
    EXPECT_TRUE(identical(bounded.bounds.lower, 1.0));
    EXPECT_TRUE(identical(bounded.bounds.upper, 2.0));
    EXPECT_EQ(bounded.origins.lower.row, 0);
    EXPECT_EQ(bounded.origins.upper.row, 0);
    EXPECT_TRUE(identical(bounded.bounds.band.relative, 0.0));
    expect_slack(bounded.bounds.band.absolute, 3.0 * kFeastol, 2.0 + 3.0 * kFeastol, 2.0);
}

TEST_F(SingletonTest, ScaledBand)
{
    const Reduction reduction =
        reduced(one_row(column(0.0, 10.0), single(4.0, 0.0, 2.0, kInfinity)), kRow);
    const Column &bounded = reduction.matrix.column(0);
    EXPECT_TRUE(identical(bounded.bounds.lower, 0.5));
    expect_slack(bounded.bounds.band.absolute, 2.0 * kFeastol, 2.0 + 2.0 * kFeastol, 4.0);
}

TEST_F(SingletonTest, Negative)
{
    const Reduction reduction =
        reduced(one_row(column(-10.0, 10.0), single(-2.0, 0.0, -4.0, 2.0)), kRow);
    const Column &bounded = reduction.matrix.column(0);
    EXPECT_TRUE(identical(bounded.bounds.lower, -1.0));
    EXPECT_TRUE(identical(bounded.bounds.upper, 2.0));
    EXPECT_EQ(bounded.origins.lower.row, 0);
}

TEST_F(SingletonTest, Loose)
{
    const Reduction reduction =
        reduced(one_row(column(-10.0, 10.0), single(1.0, 0.0, -20.0, 20.0)), kRow);
    const Column &bounded = reduction.matrix.column(0);
    EXPECT_TRUE(identical(bounded.bounds.lower, -10.0));
    EXPECT_TRUE(identical(bounded.bounds.upper, 10.0));
    EXPECT_EQ(bounded.origins.lower.row, kNone);
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(changes.columns.empty());
    EXPECT_EQ(reduction.matrix.n_tightened(), 0);
}

TEST_F(SingletonTest, NearCap)
{
    const Reduction reduction =
        reduced(one_row(column(-1.0, 0.0), single(1000.0, 0.0, -kInfinity, 0.0)), kRow);
    const Column &bounded = reduction.matrix.column(0);
    EXPECT_TRUE(identical(bounded.bounds.upper, 0.0));
    expect_slack(bounded.bounds.band.absolute, kFeastol, kFeastol, 1000.0);
    EXPECT_TRUE(identical(bounded.bounds.band.relative, 0.0));
    EXPECT_EQ(bounded.origins.upper.row, kNone);
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(changes.columns.empty());
    EXPECT_EQ(reduction.matrix.n_tightened(), 0);
}

TEST_F(SingletonTest, EqualTighter)
{
    Model model = one_row(column(0.0, 1.0), single(1.0, 0.0, -kInfinity, 1.0));
    model.set_tolerances(Family::Constraint, kFirst, std::array{1e-9}, std::array{0.0});
    const Reduction reduction = reduced(model, kRow);
    const Column &bounded = reduction.matrix.column(0);
    expect_slack(bounded.bounds.band.absolute, 1e-9, 1.0 + 1e-9, 1.0);
    EXPECT_EQ(bounded.origins.upper.row, kNone);
}

TEST_F(SingletonTest, EqualLooser)
{
    Model model = one_row(column(0.0, 1.0), single(1.0, 0.0, -kInfinity, 1.0));
    model.set_tolerances(Family::Constraint, kFirst, std::array{1e-3}, std::array{0.0});
    const Reduction reduction = reduced(model, kRow);
    const Column &bounded = reduction.matrix.column(0);
    EXPECT_TRUE(identical(bounded.bounds.band.absolute, bounded.own.absolute));
    EXPECT_TRUE(identical(bounded.bounds.band.relative, bounded.own.relative));
}

TEST_F(SingletonTest, EqualShifted)
{
    constexpr Real kShift = 1000.0;
    const Tolerances tolerances = tolerances_at(kFeastol);
    const Reduction reduction =
        reduced(one_row(column(0.0, kShift), single(1.0, -kShift, -kInfinity, 0.0)), kRow);
    const Column &bounded = reduction.matrix.column(0);
    EXPECT_TRUE(identical(bounded.bounds.upper, kShift));
    EXPECT_LE(tolerances.allowance(kShift, bounded.bounds.band), kFeastol);
}

TEST_F(SingletonTest, SmallScaleGap)
{
    env_.options().set_double(Option::FeasAbs, kCoarse);
    env_.options().set_double(Option::FeasRel, kCoarse);
    const Reduction reduction =
        reduced(one_row(column(0.0, 1.5), single(kCoarse, 0.0, kCoarse, kInfinity)), kRow);
    const Column &bounded = reduction.matrix.column(0);
    EXPECT_TRUE(identical(bounded.bounds.lower, 1.0));
    EXPECT_TRUE(identical(bounded.bounds.upper, 1.5));
    EXPECT_EQ(reduction.matrix.n_pinned(), 0);
}

TEST_F(SingletonTest, PinMeetsRow)
{
    const Tolerances tolerances = tolerances_at(kFeastol);
    for (const Real k : {1.5, 1.9})
    {
        const std::array lines{single(1.0, 0.0, -kInfinity, 1.0),
                               single(2.0, 0.0, 2.0 + 2.0 * k * kFeastol, kInfinity)};
        const Reduction reduction = reduced(one_column(column(0.0, 10.0), lines), kRows);
        ASSERT_FALSE(reduction.conflict.has_value()) << k;
        const Column &pinned = reduction.matrix.column(0);
        ASSERT_TRUE(identical(pinned.bounds.lower, pinned.bounds.upper)) << k;
        const Real x = pinned.bounds.lower;
        for (const Index i : {0, 1})
        {
            const biyos::presolve::Row &row = reduction.matrix.row(i);
            const Real activity = lines[static_cast<std::size_t>(i)].terms[0].coefficient * x;
            EXPECT_TRUE(tolerances.satisfies_lower(activity, row.bounds.lower, row.bounds.band))
                << k;
            EXPECT_TRUE(tolerances.satisfies_upper(activity, row.bounds.upper, row.bounds.band))
                << k;
        }
    }
}

TEST_F(SingletonTest, WithinRounding)
{
    const Real right = std::nextafter(std::nextafter(3.0, 4.0), 4.0);
    const Reduction reduction =
        reduced(one_row(column(1.0, 10.0), single(3.0, 0.0, right, kInfinity)), kRow);
    EXPECT_TRUE(identical(reduction.matrix.column(0).bounds.lower, 1.0));
    EXPECT_EQ(reduction.matrix.n_tightened(), 0);
    EXPECT_FALSE(reduction.matrix.row(0).kept);
}

TEST_F(SingletonTest, NoisyConstant)
{
    const Real offset = 1e6;
    const Real right = std::nextafter(offset + 3.0, kInfinity);
    const Reduction reduction =
        reduced_beside(offset_row(column(1.0, 10.0), offset, shifted(3.0, right, kInfinity)), kRow);
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(identical(reduction.matrix.column(0).bounds.lower, 1.0));
    EXPECT_EQ(reduction.matrix.n_tightened(), 0);
}

TEST_F(SingletonTest, ExactConstant)
{
    const Real constant = 1e6;
    const Real right = std::nextafter(constant + 3.0, kInfinity);
    const Reduction reduction =
        reduced(one_row(column(1.0, 10.0), single(3.0, constant, right, kInfinity)), kRow);
    EXPECT_GT(reduction.matrix.column(0).bounds.lower, 1.0);
    EXPECT_EQ(reduction.matrix.n_tightened(), 1);
}

TEST_F(SingletonTest, ZeroTolerance)
{
    env_.options().set_double(Option::FeasAbs, 0.0);
    env_.options().set_double(Option::FeasRel, 0.0);
    const Reduction reduction =
        reduced(one_row(column(0.0, 10.0), single(2.0, 0.0, 3.0, kInfinity)), kRow);
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(reduction.steps.empty());
    EXPECT_TRUE(identical(reduction.matrix.column(0).bounds.lower, 0.0));
}

TEST_F(SingletonTest, TwoRows)
{
    const std::array lines{single(1.0, 0.0, 1.0, kInfinity),
                           single(1.0, 0.0, 2.0, kInfinity),
                           single(1.0, 0.0, 0.5, kInfinity)};
    const Reduction reduction = reduced(one_column(column(0.0, 10.0), lines), kThreeRows);
    const Column &bounded = reduction.matrix.column(0);
    EXPECT_TRUE(identical(bounded.bounds.lower, 2.0));
    EXPECT_EQ(bounded.origins.lower.row, 1);
    EXPECT_EQ(reduction.matrix.n_removed(), 3);
    EXPECT_EQ(reduction.matrix.n_tightened(), 2);
}

TEST_F(SingletonTest, Equality)
{
    const Reduction reduction =
        reduced(one_row(column(0.0, 10.0), single(2.0, 0.0, 6.0, 6.0)), kRow);
    const Column &bounded = reduction.matrix.column(0);
    EXPECT_TRUE(identical(bounded.bounds.lower, 3.0));
    EXPECT_TRUE(identical(bounded.bounds.upper, 3.0));
    EXPECT_EQ(bounded.origins.lower.row, 0);
    EXPECT_EQ(bounded.origins.upper.row, 0);
    EXPECT_EQ(reduction.matrix.n_pinned(), 1);
    EXPECT_EQ(reduction.matrix.n_tightened(), 0);
}

TEST_F(SingletonTest, EqualityEmpties)
{
    Reduction reduction = reduction_of(pinned_partner());
    reduction.matrix.book(1);
    made("singleton")->reduce(kRows, reduction, changes);
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(reduction.matrix.row(1).kept);
    const Queue columns{.rows = {}, .columns = changes.columns};
    made("fixed")->reduce(columns, reduction, changes);
    EXPECT_TRUE(reduction.matrix.column(0).booked);
    const Queue rows{.rows = changes.rows, .columns = {}};
    made("empty")->reduce(rows, reduction, changes);
    EXPECT_FALSE(reduction.matrix.row(1).kept);
    EXPECT_FALSE(reduction.conflict.has_value());
}

TEST_F(SingletonTest, Extent)
{
    const Reduction reduction = banded();
    const Column &column = reduction.matrix.column(0);
    const Real lower = 1.0 - 3e-6 / 2.0;
    const Real upper = 2.0 + 5e-6 / 2.0;
    EXPECT_LE(column.extent.lower, lower);
    EXPECT_GE(column.extent.lower, lower - 1e-12);
    EXPECT_GE(column.extent.upper, upper);
    EXPECT_LE(column.extent.upper, upper + 1e-12);
    EXPECT_LT(column.extent.lower, column.edges.lower);
    EXPECT_GT(column.extent.upper, column.edges.upper);
}

TEST_F(SingletonTest, ExtentChain)
{
    Reduction reduction = reduction_of(pinned_chain());
    made("singleton")->reduce(kRows, reduction, changes);
    const Queue columns{.rows = {}, .columns = changes.columns};
    made("fixed")->reduce(columns, reduction, changes);
    ASSERT_TRUE(reduction.matrix.column(0).booked && reduction.matrix.column(1).booked);
    const Queue rows{.rows = changes.rows, .columns = {}};
    made("singleton")->reduce(rows, reduction, changes);
    ASSERT_FALSE(reduction.conflict.has_value());
    ASSERT_FALSE(reduction.matrix.row(2).kept);
    const Column &column = reduction.matrix.column(2);
    EXPECT_LT(column.bounds.upper, 3.0);
    EXPECT_GE(column.extent.upper, 3.0);
    EXPECT_LT(column.extent.upper, 3.01);
}

TEST_F(SingletonTest, ExtentNarrowed)
{
    const Real right = std::nextafter(std::nextafter(3.0, 4.0), 4.0);
    const Reduction reduction =
        reduced(one_row(column(1.0, 10.0), single(3.0, 0.0, right, kInfinity)), kRow);
    const Column &column = reduction.matrix.column(0);
    ASSERT_EQ(reduction.matrix.n_tightened(), 0);
    EXPECT_LT(column.extent.lower, 1.0);
    EXPECT_LT(column.extent.lower, column.edges.lower);
}

TEST_F(SingletonTest, UlpPast)
{
    const Reduction reduction =
        reduced(one_row(column(0.0, 1.0), single(1.0, 0.0, kAbove, kAbove)), kRow);
    const Column &bounded = reduction.matrix.column(0);
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(identical(bounded.bounds.lower, 1.0));
    EXPECT_TRUE(identical(bounded.bounds.upper, 1.0));
    EXPECT_EQ(reduction.matrix.n_pinned(), 1);
}

TEST_F(SingletonTest, UlpBox)
{
    const Reduction reduction =
        reduced(one_row(column(0.0, 10.0), single(1.0, 0.0, 1.0, kAbove)), kRow);
    const Column &bounded = reduction.matrix.column(0);
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(identical(bounded.bounds.lower, 1.0));
    EXPECT_TRUE(identical(bounded.bounds.upper, 1.0));
    EXPECT_EQ(bounded.origins.lower.row, 0);
    EXPECT_EQ(bounded.origins.upper.row, 0);
}

TEST_F(SingletonTest, PastBox)
{
    const Reduction reduction =
        reduced(one_row(column(0.0, 1.0), single(1.0, 0.0, 1.0 + 1.5e-6, kInfinity)), kRow);
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->index, 0);
    EXPECT_TRUE(identical(reduction.matrix.column(0).bounds.upper, 1.0));
}

TEST_F(SingletonTest, ThinKept)
{
    const Reduction reduction = reduced_beside(thin(), kRow);
    const Column &bounded = reduction.matrix.column(0);
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(reduction.steps.empty());
    EXPECT_TRUE(identical(bounded.bounds.lower, 0.0));
    EXPECT_TRUE(identical(bounded.bounds.upper, kInfinity));
}

TEST_F(SingletonTest, FixedBeside)
{
    const Reduction reduction =
        reduced(one_row(column(1.0, 1.0), single(1.0, 0.0, 1.0 + 1e-7, kInfinity)), kRow);
    const Column &bounded = reduction.matrix.column(0);
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(identical(bounded.bounds.lower, 1.0));
    EXPECT_TRUE(identical(bounded.bounds.upper, 1.0));
}

TEST_F(SingletonTest, Conflict)
{
    const Reduction reduction =
        reduced(one_row(column(0.0, 1.0), single(1.0, 0.0, 1.0 + 2.5e-6, kInfinity)), kRow);
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->family, Family::Constraint);
    EXPECT_EQ(reduction.conflict->index, 0);
    EXPECT_EQ(reduction.conflict->cause, Cause::Bound);
    EXPECT_EQ(reduction.conflict->column, 0);
    EXPECT_EQ(reduction.conflict->other, kNone);
    EXPECT_EQ(reduction.conflict->origins.lower.row, 0);
    EXPECT_EQ(reduction.conflict->origins.upper.row, kNone);
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(identical(reduction.matrix.column(0).bounds.lower, 0.0));
    EXPECT_EQ(reduction.matrix.column(0).origins.lower.row, kNone);
}

TEST_F(SingletonTest, CrossedSides)
{
    const Reduction reduction =
        reduced(one_row(column(-kInfinity, kInfinity), single(1.0, 0.0, 2.0, 1.0)), kRow);
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->cause, Cause::Bound);
    EXPECT_EQ(reduction.conflict->other, kNone);
    EXPECT_EQ(reduction.conflict->origins.lower.row, 0);
    EXPECT_EQ(reduction.conflict->origins.upper.row, 0);
    EXPECT_EQ(reduction.matrix.column(0).origins.lower.row, kNone);
}

TEST_F(SingletonTest, RefusedPin)
{
    const Reduction reduction =
        reduced(one_row(column(0.0, 1.0), single(1.0, 0.0, 1.0 + 1.5e-6, kInfinity)), kRow);
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->index, 0);
    EXPECT_EQ(reduction.conflict->cause, Cause::Doubt);
}

TEST_F(SingletonTest, ConflictRival)
{
    const std::array falling{single(1.0, 0.0, -kInfinity, 1.0), single(1.0, 0.0, 2.0, kInfinity)};
    const std::array rising{single(1.0, 0.0, 2.0, kInfinity), single(1.0, 0.0, -kInfinity, 1.0)};
    for (const auto &lines : {falling, rising})
    {
        const Reduction reduction = reduced(one_column(column(0.0, 10.0), lines), kRows);
        ASSERT_TRUE(reduction.conflict.has_value());
        EXPECT_EQ(reduction.conflict->index, 1);
        EXPECT_EQ(reduction.conflict->other, 0);
    }
}

TEST_F(SingletonTest, ConflictStops)
{
    const std::array lines{single(1.0, 0.0, 1.0 + 2.5e-6, kInfinity),
                           single(1.0, 0.0, -kInfinity, -0.5)};
    const Reduction reduction = reduced(one_column(column(0.0, 1.0), lines), kRows);
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->index, 0);
    EXPECT_TRUE(reduction.steps.empty());
    EXPECT_TRUE(reduction.matrix.row(1).kept);
}

TEST_F(SingletonTest, ChainedCrossed)
{
    Reduction reduction = reduction_of(chained_partner());
    reduction.matrix.book(1);
    made("singleton")->reduce(kRows, reduction, changes);
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->index, 1);
}

TEST_F(SingletonTest, ConflictNegative)
{
    const Reduction reduction =
        reduced(one_row(column(0.0, 1.0), single(-2.0, 0.0, 1e-5, kInfinity)), kRow);
    ASSERT_TRUE(reduction.conflict.has_value());
}

TEST_F(SingletonTest, ExpressionReads)
{
    const Reduction reduction = reduced(quadratic_beside(), kRows);
    EXPECT_TRUE(identical(reduction.matrix.column(0).bounds.lower, 1.0));
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(reduction.matrix.row(1).kept);
    EXPECT_TRUE(identical(reduction.matrix.column(0).bounds.upper, 10.0));
}

TEST_F(SingletonTest, CallbackKept)
{
    Model model = one_row(column(0.0, 10.0), single(1.0, 0.0, -kInfinity, 4.0));
    model.add_callback(std::array<Index, 1>{0}, nullptr);
    const Reduction reduction = reduced(model, kRow);
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(reduction.steps.empty());
    EXPECT_TRUE(identical(reduction.matrix.column(0).bounds.upper, 10.0));
}

TEST_F(SingletonTest, NanConstantKept)
{
    const std::array columns{column(1e300, 1e300), column(0.0, 10.0)};
    const std::array lines{
        Line{.constant = -1e300,
             .terms = {{.variable = 0, .coefficient = 1e10}, {.variable = 1, .coefficient = 1.0}},
             .lower = -kInfinity,
             .upper = 1.0},
    };
    Reduction reduction = reduction_of(model_of(columns, lines));
    reduction.matrix.book(0);
    made("singleton")->reduce(kRow, reduction, changes);
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(identical(reduction.matrix.column(1).bounds.upper, 10.0));
}

TEST_F(SingletonTest, HugeCandidateKept)
{
    const Reduction reduction =
        reduced(one_row(column(-kInfinity, kInfinity), single(1e-300, 0.0, -1e10, 1e10)), kRow);
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(reduction.steps.empty());
}

TEST_F(SingletonTest, RemovedOnce)
{
    Reduction reduction = reduction_of(one_row(column(0.0, 10.0), single(1.0, 0.0, 1.0, 2.0)));
    const std::unique_ptr<biyos::presolve::Presolver> singleton = made("singleton");
    singleton->reduce(kRow, reduction, changes);
    singleton->reduce(kRow, reduction, changes);
    EXPECT_EQ(reduction.steps.size(), 1U);
}

TEST_F(SingletonTest, UndoLower)
{
    const Reduction reduction =
        reduced(one_row(column(0.0, 10.0), single(2.0, 1.0, 3.0, kInfinity)), kRow);
    std::array<Real, 1> lambda{0.0};
    std::array<Real, 1> z{4.0};
    undo(reduction, Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], 2.0));
    EXPECT_TRUE(identical(z[0], 0.0));
}

TEST_F(SingletonTest, UndoOtherSide)
{
    const Reduction reduction =
        reduced(one_row(column(0.0, 10.0), single(2.0, 1.0, 3.0, kInfinity)), kRow);
    std::array<Real, 1> lambda{0.0};
    std::array<Real, 1> z{-1.0};
    undo(reduction, Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], 0.0));
    EXPECT_TRUE(identical(z[0], -1.0));
}

TEST_F(SingletonTest, UndoUserSide)
{
    const Reduction reduction =
        reduced(one_row(column(1.0, 10.0), single(1.0, 0.0, -kInfinity, 4.0)), kRow);
    std::array<Real, 1> lambda{0.0};
    std::array<Real, 1> z{2.0};
    undo(reduction, Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], 0.0));
    EXPECT_TRUE(identical(z[0], 2.0));
}

TEST_F(SingletonTest, UndoNegative)
{
    const Reduction reduction =
        reduced(one_row(column(-10.0, 10.0), single(-2.0, 0.0, -4.0, 2.0)), kRow);
    std::array<Real, 1> lambda{0.0};
    std::array<Real, 1> z{3.0};
    undo(reduction, Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], -1.5));
    EXPECT_TRUE(identical(z[0], 0.0));
}

TEST_F(SingletonTest, UndoLast)
{
    const std::array lines{single(1.0, 0.0, 1.0, kInfinity), single(1.0, 0.0, 2.0, kInfinity)};
    const Reduction reduction = reduced(one_column(column(0.0, 10.0), lines), kRows);
    std::array<Real, 2> lambda{0.0, 0.0};
    std::array<Real, 1> z{5.0};
    undo(reduction, Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], 0.0));
    EXPECT_TRUE(identical(lambda[1], 5.0));
    EXPECT_TRUE(identical(z[0], 0.0));
}

TEST_F(SingletonTest, UndoTighter)
{
    const Reduction reduction =
        reduced(one_row(column(0.0, 10.0), single(2.0, 1.0, 3.0, kInfinity)), kRow);
    Sides node = sides_of(reduction.matrix);
    node.lower[0] = 1.5;
    const Undone result = undone(reduction, node, 4.0);
    EXPECT_TRUE(identical(result.row, 0.0));
    EXPECT_TRUE(identical(result.column, 4.0));
}

TEST_F(SingletonTest, UndoOneSide)
{
    const Reduction reduction = banded();
    Sides node = sides_of(reduction.matrix);
    node.upper[0] = 1.5;
    const Undone lower = undone(reduction, node, 4.0);
    EXPECT_TRUE(identical(lower.row, 2.0));
    EXPECT_TRUE(identical(lower.column, 0.0));
    const Undone upper = undone(reduction, node, -2.0);
    EXPECT_TRUE(identical(upper.row, 0.0));
    EXPECT_TRUE(identical(upper.column, -2.0));
}

TEST_F(SingletonTest, UndoPinLower)
{
    const Reduction reduction = banded();
    Sides node = sides_of(reduction.matrix);
    node.upper[0] = node.lower[0];
    const Undone lower = undone(reduction, node, 4.0);
    EXPECT_TRUE(identical(lower.row, 2.0));
    EXPECT_TRUE(identical(lower.column, 0.0));
    const Undone upper = undone(reduction, node, -2.0);
    EXPECT_TRUE(identical(upper.row, 0.0));
    EXPECT_TRUE(identical(upper.column, -2.0));
}

TEST_F(SingletonTest, UndoPinUpper)
{
    const Reduction reduction = banded();
    Sides node = sides_of(reduction.matrix);
    node.lower[0] = node.upper[0];
    const Undone lower = undone(reduction, node, 4.0);
    EXPECT_TRUE(identical(lower.row, 0.0));
    EXPECT_TRUE(identical(lower.column, 4.0));
    const Undone upper = undone(reduction, node, -2.0);
    EXPECT_TRUE(identical(upper.row, -1.0));
    EXPECT_TRUE(identical(upper.column, 0.0));
}

TEST_F(SingletonTest, UndoReversed)
{
    const Reduction reduction =
        reduced(one_row(column(0.0, 10.0), single(-2.0, 0.0, -6.0, -2.0)), kRow);
    Sides node = sides_of(reduction.matrix);
    node.upper[0] = 1.5;
    const Undone lower = undone(reduction, node, 4.0);
    EXPECT_TRUE(identical(lower.row, -2.0));
    EXPECT_TRUE(identical(lower.column, 0.0));
    const Undone upper = undone(reduction, node, -2.0);
    EXPECT_TRUE(identical(upper.row, 0.0));
    EXPECT_TRUE(identical(upper.column, -2.0));
}

TEST_F(SingletonTest, UndoAdjacent)
{
    const Reduction reduction = banded();
    Sides node = sides_of(reduction.matrix);
    node.lower[0] = std::nextafter(node.lower[0], kInfinity);
    node.upper[0] = std::nextafter(node.upper[0], -kInfinity);
    const Undone lower = undone(reduction, node, 4.0);
    EXPECT_TRUE(identical(lower.row, 0.0));
    EXPECT_TRUE(identical(lower.column, 4.0));
    const Undone upper = undone(reduction, node, -2.0);
    EXPECT_TRUE(identical(upper.row, 0.0));
    EXPECT_TRUE(identical(upper.column, -2.0));
}

TEST_F(SingletonTest, UndoLastTighter)
{
    const std::array lines{single(1.0, 0.0, 1.0, kInfinity), single(1.0, 0.0, 2.0, kInfinity)};
    const Reduction reduction = reduced(one_column(column(0.0, 10.0), lines), kRows);
    Sides node = sides_of(reduction.matrix);
    node.lower[0] = 3.0;
    std::array<Real, 2> lambda{0.0, 0.0};
    std::array<Real, 1> z{5.0};
    undo(reduction, node.box(), Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], 0.0));
    EXPECT_TRUE(identical(lambda[1], 0.0));
    EXPECT_TRUE(identical(z[0], 5.0));
}

TEST_F(SingletonTest, Forward)
{
    const Reduction reduction =
        reduced(one_row(column(-10.0, 10.0), single(-2.0, 0.0, -4.0, 2.0)), kRow);
    ASSERT_EQ(reduction.steps.size(), 1U);
    std::array<Real, 1> lambda{-1.5};
    std::array<Real, 1> z{0.0};
    const Multipliers multipliers{.rows = lambda, .bounds = z};
    made("singleton")->forward(reduction.matrix, reduction.steps[0], multipliers);
    EXPECT_TRUE(identical(lambda[0], 0.0));
    EXPECT_TRUE(identical(z[0], 3.0));
}

TEST_F(SingletonTest, BasisSwap)
{
    const Reduction reduction = banded();
    const Corner lower = cornered(reduction, Status::Lower, 4.0);
    EXPECT_EQ(lower.rows[0], Status::Lower);
    EXPECT_EQ(lower.columns[0], Status::Basic);
    EXPECT_TRUE(identical(lower.lambda[0], 2.0));
    EXPECT_TRUE(identical(lower.z[0], 0.0));
    const Corner upper = cornered(reduction, Status::Upper, -4.0);
    EXPECT_EQ(upper.rows[0], Status::Upper);
    EXPECT_EQ(upper.columns[0], Status::Basic);
    EXPECT_TRUE(identical(upper.lambda[0], -2.0));
    EXPECT_TRUE(identical(upper.z[0], 0.0));
}

TEST_F(SingletonTest, BasisNegative)
{
    const Reduction reduction =
        reduced(one_row(column(-10.0, 10.0), single(-2.0, 0.0, -4.0, 2.0)), kRow);
    const Corner lower = cornered(reduction, Status::Lower, 3.0);
    EXPECT_EQ(lower.rows[0], Status::Upper);
    EXPECT_EQ(lower.columns[0], Status::Basic);
    EXPECT_TRUE(identical(lower.lambda[0], -1.5));
    const Corner upper = cornered(reduction, Status::Upper, -3.0);
    EXPECT_EQ(upper.rows[0], Status::Lower);
    EXPECT_EQ(upper.columns[0], Status::Basic);
    EXPECT_TRUE(identical(upper.lambda[0], 1.5));
}

TEST_F(SingletonTest, BasisUserSide)
{
    const Reduction reduction =
        reduced(one_row(column(0.0, 10.0), single(2.0, 1.0, 3.0, kInfinity)), kRow);
    const Corner corner = cornered(reduction, Status::Upper, -1.0);
    EXPECT_EQ(corner.rows[0], Status::Basic);
    EXPECT_EQ(corner.columns[0], Status::Upper);
    EXPECT_TRUE(identical(corner.lambda[0], 0.0));
    EXPECT_TRUE(identical(corner.z[0], -1.0));
}

TEST_F(SingletonTest, BasisStatusLeads)
{
    const Reduction reduction = banded();
    for (const Real z : {0.0, -1e-9, std::nan("")})
    {
        const Corner corner = cornered(reduction, Status::Lower, z);
        EXPECT_EQ(corner.rows[0], Status::Lower) << z;
        EXPECT_EQ(corner.columns[0], Status::Basic) << z;
    }
}

TEST_F(SingletonTest, BasisUnheld)
{
    const Reduction reduction =
        reduced(one_row(column(-kInfinity, kInfinity), single(1.0, 0.0, -kInfinity, kInfinity)),
                kRow);
    ASSERT_EQ(reduction.steps.size(), 1U);
    for (const Status status : {Status::Zero, Status::Basic})
    {
        const Corner corner = cornered(reduction, status, 0.0);
        EXPECT_EQ(corner.rows[0], Status::Basic);
        EXPECT_EQ(corner.columns[0], status);
    }
}

TEST_F(SingletonTest, BasisEquality)
{
    const Reduction reduction =
        reduced(one_row(column(0.0, 10.0), single(2.0, 0.0, 6.0, 6.0)), kRow);
    for (const Real z : {4.0, -4.0, 0.0})
    {
        const Corner corner = cornered(reduction, Status::Upper, z);
        EXPECT_EQ(corner.rows[0], Status::Lower) << z;
        EXPECT_EQ(corner.columns[0], Status::Basic) << z;
        EXPECT_TRUE(identical(corner.lambda[0], z / 2.0)) << z;
    }
}

TEST_F(SingletonTest, BasisPinnedPair)
{
    const Reduction reduction = reduced(squeezed(), kRows);
    ASSERT_EQ(reduction.matrix.n_pinned(), 1);
    for (const Status status : {Status::Lower, Status::Upper})
    {
        const Corner raised = cornered(reduction, status, 4.0);
        EXPECT_EQ(raised.rows, (std::vector{Status::Basic, Status::Upper}));
        EXPECT_EQ(raised.columns[0], Status::Basic);
        EXPECT_TRUE(identical(raised.lambda[1], -2.0));
        const Corner pressed = cornered(reduction, status, -4.0);
        EXPECT_EQ(pressed.rows, (std::vector{Status::Upper, Status::Basic}));
        EXPECT_EQ(pressed.columns[0], Status::Basic);
        EXPECT_TRUE(identical(pressed.lambda[0], -4.0));
    }
}

TEST_F(SingletonTest, BasisPinnedStatus)
{
    const Reduction reduction = reduced(squeezed(), kRows);
    for (const Real z : {0.0, std::nan("")})
    {
        const Corner lower = cornered(reduction, Status::Lower, z);
        EXPECT_EQ(lower.rows, (std::vector{Status::Basic, Status::Upper})) << z;
        const Corner upper = cornered(reduction, Status::Upper, z);
        EXPECT_EQ(upper.rows, (std::vector{Status::Upper, Status::Basic})) << z;
    }
}

TEST_F(SingletonTest, BasisLast)
{
    const std::array lines{single(1.0, 0.0, 1.0, kInfinity), single(1.0, 0.0, 2.0, kInfinity)};
    const Reduction reduction = reduced(one_column(column(0.0, 10.0), lines), kRows);
    const Corner corner = cornered(reduction, Status::Lower, 5.0);
    EXPECT_EQ(corner.rows, (std::vector{Status::Basic, Status::Lower}));
    EXPECT_EQ(corner.columns[0], Status::Basic);
}

TEST_F(SingletonTest, BasisTighter)
{
    const Reduction reduction = banded();
    Sides node = sides_of(reduction.matrix);
    node.lower[0] = 1.5;
    const Corner lower = cornered(reduction, node, Status::Lower, 4.0);
    EXPECT_EQ(lower.rows[0], Status::Basic);
    EXPECT_EQ(lower.columns[0], Status::Lower);
    EXPECT_TRUE(identical(lower.z[0], 4.0));
    const Corner upper = cornered(reduction, node, Status::Upper, -4.0);
    EXPECT_EQ(upper.rows[0], Status::Upper);
    EXPECT_EQ(upper.columns[0], Status::Basic);
}

TEST_F(SingletonTest, BasisNodePin)
{
    const Reduction reduction = banded();
    Sides node = sides_of(reduction.matrix);
    node.upper[0] = node.lower[0];
    const Corner lower = cornered(reduction, node, Status::Upper, 4.0);
    EXPECT_EQ(lower.rows[0], Status::Lower);
    EXPECT_EQ(lower.columns[0], Status::Basic);
    const Corner upper = cornered(reduction, node, Status::Lower, -4.0);
    EXPECT_EQ(upper.rows[0], Status::Basic);
    EXPECT_EQ(upper.columns[0], Status::Upper);
    EXPECT_TRUE(identical(upper.z[0], -4.0));
}

TEST_F(SingletonTest, BasisStale)
{
    const Reduction reduction = banded();
    Corner corner = slack_corner(reduction.matrix);
    corner.rows[0] = Status::Upper;
    corner.columns[0] = Status::Basic;
    made("singleton")
        ->undo(reduction.matrix,
               reduction.steps[0],
               sides_of(reduction.matrix).box(),
               corner.vertex());
    EXPECT_EQ(corner.rows[0], Status::Basic);
    EXPECT_EQ(corner.columns[0], Status::Basic);
}

TEST_F(SingletonTest, BasisForward)
{
    const Reduction reduction = banded();
    for (const Status status : {Status::Lower, Status::Upper, Status::Zero, Status::Basic})
    {
        const Corner swapped = folded(reduction, status, Status::Basic);
        EXPECT_EQ(swapped.rows[0], Status::Basic);
        EXPECT_EQ(swapped.columns[0], status);
        const Corner retained = folded(reduction, status, Status::Upper);
        EXPECT_EQ(retained.rows[0], Status::Basic);
        EXPECT_EQ(retained.columns[0], Status::Upper);
    }
}

TEST_F(SingletonTest, BasisForwardNegative)
{
    const Reduction reduction =
        reduced(one_row(column(-10.0, 10.0), single(-2.0, 0.0, -4.0, 2.0)), kRow);
    EXPECT_EQ(folded(reduction, Status::Lower, Status::Basic).columns[0], Status::Upper);
    EXPECT_EQ(folded(reduction, Status::Upper, Status::Basic).columns[0], Status::Lower);
    EXPECT_EQ(folded(reduction, Status::Zero, Status::Basic).columns[0], Status::Zero);
}

TEST_F(SingletonTest, BasisForwardEquality)
{
    const Reduction upper = reduced(one_row(column(1.0, 5.0), single(2.0, 0.0, 2.0, 2.0)), kRow);
    EXPECT_EQ(folded(upper, Status::Lower, Status::Basic).columns[0], Status::Upper);
    const Reduction lower =
        reduced(one_row(column(-5.0, 1.0), single(-2.0, 0.0, -2.0, -2.0)), kRow);
    EXPECT_EQ(folded(lower, Status::Lower, Status::Basic).columns[0], Status::Lower);
    const Reduction both = reduced(one_row(column(-5.0, 5.0), single(2.0, 0.0, 2.0, 2.0)), kRow);
    EXPECT_EQ(folded(both, Status::Lower, Status::Basic).columns[0], Status::Lower);
    EXPECT_EQ(folded(both, Status::Upper, Status::Basic).columns[0], Status::Upper);
}
