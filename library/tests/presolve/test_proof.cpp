#include "conflicts.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "lines.hpp"
#include "model/model.hpp"
#include "presolve/engine.hpp"
#include "presolve/matrix.hpp"
#include "presolve/proof.hpp"
#include "presolve/reduction.hpp"
#include "registered.hpp"

#include <gtest/gtest.h>

#include <array>

namespace
{

using biyos::Band;
using biyos::Family;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::presolve::Cause;
using biyos::presolve::Conflict;
using biyos::presolve::Engine;
using biyos::presolve::kGiven;
using biyos::presolve::Matrix;
using biyos::presolve::Origin;
using biyos::presolve::Origins;
using biyos::presolve::proves;
using biyos::presolve::Range;
using biyos::presolve::Reduction;
using biyos::test::column;
using biyos::test::crossed_sides;
using biyos::test::fixed_sum;
using biyos::test::lower_pin;
using biyos::test::model_of;
using biyos::test::parallel;
using biyos::test::past_bound;
using biyos::test::pinned_empty;
using biyos::test::pinned_opposite;
using biyos::test::pinned_singleton;
using biyos::test::row;
using biyos::test::term;
using biyos::test::tolerances_at;
using biyos::test::two_singletons;
using biyos::test::upper_pin;

constexpr Real kFeastol = 1e-6;
constexpr Band kNarrow{.absolute = 1e-9, .relative = 0.0};
constexpr Range kOpen{.lower = -kInfinity, .upper = kInfinity};
constexpr Conflict kConstant{.family = Family::Constraint, .index = 0, .cause = Cause::Constant};

bool proved(const Matrix &matrix, const Conflict &conflict)
{
    return proves(matrix, conflict, tolerances_at(kFeastol));
}

Matrix summed(Real lower, Real upper)
{
    const std::array columns{column(1.0, 1.0), column(2.0, 2.0)};
    const std::array lines{row({term(0, 1.0), term(1, 1.0)}, lower, upper)};
    Matrix matrix(model_of(columns, lines));
    matrix.book(0);
    matrix.book(1);
    return matrix;
}

class ProofTest : public biyos::test::Registered
{
  protected:
    Reduction reduced(const Model &model)
    {
        const Lookup lookup(env_.options());
        Engine engine(env_.registry(), lookup);
        TimingTree tree;
        return engine.reduce(model, Timing{env_.stream(), tree});
    }

    bool refutes(const Model &model)
    {
        const Reduction reduction = reduced(model);
        EXPECT_TRUE(reduction.conflict.has_value());
        return reduction.conflict && proved(reduction.matrix, *reduction.conflict);
    }
};

}

TEST_F(ProofTest, Empty)
{
    const Reduction reduction = reduced(fixed_sum());
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->cause, Cause::Constant);
    EXPECT_TRUE(proved(reduction.matrix, *reduction.conflict));
}

TEST_F(ProofTest, UserBound)
{
    const Reduction reduction = reduced(past_bound());
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->cause, Cause::Bound);
    EXPECT_EQ(reduction.conflict->column, 0);
    EXPECT_TRUE(proved(reduction.matrix, *reduction.conflict));
}

TEST_F(ProofTest, TwoSingletons)
{
    EXPECT_TRUE(refutes(two_singletons()));
}

TEST_F(ProofTest, CrossedSides)
{
    EXPECT_TRUE(refutes(crossed_sides()));
}

TEST_F(ProofTest, PinnedEmpty)
{
    EXPECT_FALSE(refutes(pinned_empty()));
}

TEST_F(ProofTest, PinnedSingleton)
{
    EXPECT_FALSE(refutes(pinned_singleton()));
}

TEST_F(ProofTest, PinnedOpposite)
{
    EXPECT_FALSE(refutes(pinned_opposite()));
}

TEST_F(ProofTest, LowerPin)
{
    EXPECT_FALSE(refutes(lower_pin()));
}

TEST_F(ProofTest, UpperPin)
{
    EXPECT_FALSE(refutes(upper_pin()));
}

TEST_F(ProofTest, RefusedPin)
{
    const std::array columns{column(0.0, 1.0)};
    const std::array lines{row({term(0, 1.0)}, 1.0 + 1.5e-6, kInfinity)};
    EXPECT_FALSE(refutes(model_of(columns, lines)));
}

TEST_F(ProofTest, Merged)
{
    EXPECT_FALSE(refutes(parallel()));
}

TEST_F(ProofTest, Within)
{
    EXPECT_FALSE(proved(summed(3.0 + 4.5e-6, kInfinity), kConstant));
    EXPECT_FALSE(proved(summed(-kInfinity, 3.0 - 4.5e-6), kConstant));
}

TEST_F(ProofTest, Beyond)
{
    EXPECT_TRUE(proved(summed(3.0 + 7e-6, kInfinity), kConstant));
    EXPECT_TRUE(proved(summed(-kInfinity, 3.0 - 7e-6), kConstant));
}

TEST_F(ProofTest, Doubt)
{
    const Conflict conflict{.family = Family::Constraint, .index = 0};
    EXPECT_FALSE(proved(summed(4.0, 4.0), conflict));
}

TEST_F(ProofTest, NarrowedRow)
{
    Matrix matrix = summed(4.0, 4.0);
    matrix.narrow_row(0, kNarrow, kOpen);
    EXPECT_FALSE(proved(matrix, kConstant));
}

TEST_F(ProofTest, NarrowedColumn)
{
    Matrix matrix = summed(4.0, 4.0);
    matrix.narrow_column(1, kNarrow, kOpen);
    EXPECT_FALSE(proved(matrix, kConstant));
}

TEST_F(ProofTest, MergedRow)
{
    const Origin merged{.row = 1, .reach = 0.0};
    for (const Origins &origins : {Origins{.lower = merged, .upper = kGiven.upper},
                                   Origins{.lower = kGiven.lower, .upper = merged}})
    {
        Matrix matrix = summed(4.0, 4.0);
        matrix.tighten_row(0, matrix.row(0).bounds, origins, kOpen);
        EXPECT_FALSE(proved(matrix, kConstant));
    }
}

TEST_F(ProofTest, MergedOpposite)
{
    const Origin crossed{.row = 0, .reach = 0.0};
    const Origin merged{.row = 1, .reach = 0.0};
    for (const Origins &origins :
         {Origins{.lower = crossed, .upper = merged}, Origins{.lower = merged, .upper = crossed}})
    {
        Matrix matrix(two_singletons());
        matrix.tighten_row(1, matrix.row(1).bounds, origins, kOpen);
        const Conflict conflict{.family = Family::Constraint,
                                .index = 0,
                                .cause = Cause::Bound,
                                .column = 0,
                                .origins = origins};
        EXPECT_FALSE(proved(matrix, conflict));
    }
}
