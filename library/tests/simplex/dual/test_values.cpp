#include "bases.hpp"
#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "programs.hpp"
#include "ready.hpp"
#include "simplex/basis/factor.hpp"
#include "simplex/dual/solves.hpp"
#include "simplex/dual/stage.hpp"
#include "simplex/dual/values.hpp"
#include "simplex/ratio/ratio.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::basis::Status;
using biyos::simplex::Next;
using biyos::simplex::Step;
using biyos::simplex::dual::Leaving;
using biyos::simplex::dual::Seating;
using biyos::simplex::dual::Solves;
using biyos::simplex::dual::Stage;
using biyos::simplex::dual::stage_of;
using biyos::simplex::dual::Values;
using biyos::test::at_least;
using biyos::test::basis_with;
using biyos::test::kPositive;
using biyos::test::kUnbounded;
using biyos::test::Program;
using biyos::test::Ready;
using biyos::test::Residual;
using biyos::test::residual_of;
using biyos::test::statuses_of;

using Reals = std::vector<Real>;

const Program kFlipped{
    .variables = {{.cost = 1.0, .range = {.lower = 0.0, .upper = 2.0}, .column = {{0, 1.0}}},
                  {.cost = 1.0, .range = {.lower = 0.0, .upper = 3.0}, .column = {{0, 2.0}}},
                  {.cost = 2.0, .range = kPositive, .column = {{0, 1.0}, {1, 1.0}}},
                  {.cost = 1.0, .range = kPositive, .column = {{1, 1.0}}}},
    .rows = {{.range = at_least(10.0)}, {.range = at_least(-5.0)}},
};

const Program kWrong{
    .variables = {{.cost = -0.5e-6, .range = kPositive, .column = {{0, 1.0}}},
                  {.cost = -3e-6, .range = kPositive, .column = {{0, 1.0}}},
                  {.cost = -1.0, .range = {.lower = 0.0, .upper = 4.0}, .column = {{0, 1.0}}},
                  {.cost = 0.25e-6, .range = kUnbounded, .column = {{0, 1.0}}}},
    .rows = {{.range = kUnbounded}},
};

const Program kClose{
    .variables = {{.cost = 1.0, .range = kPositive, .column = {{0, 1.0}}},
                  {.cost = 1.0, .range = kPositive, .column = {{0, 1.0}, {1, 0x1p-20}}},
                  {.cost = 0.0, .range = kPositive, .column = {{1, 1.0}}}},
    .rows = {{.range = at_least(1.0)}, {.range = at_least(0.0)}},
};

constexpr Leaving kFirst{.position = 0,
                         .variable = 4,
                         .sign = -1.0,
                         .side = Status::Lower,
                         .bound = 10.0,
                         .slope = 10.0};

class ValueTest : public testing::Test
{
  protected:
    void take(Real length)
    {
        ASSERT_EQ(values.recompute(stage, Seating::Shift), Next::Continue);
        ASSERT_EQ(solves.row(run.factor, 0), Next::Continue);
        solves.combine(run.basis.header(), kFirst.sign);
        ASSERT_EQ(solves.column(run.factor, 2), Next::Continue);
        EXPECT_TRUE(values.confirmed(2, solves.column()));
        const auto statuses = run.basis.statuses();
        ASSERT_EQ(solves.flips(run.factor, stage.bounds, statuses, flipped), Next::Continue);
        const Step step{.block = 2,
                        .length = length,
                        .minimum = length,
                        .slope = 1.0,
                        .floor = 0.0,
                        .flips = flipped};
        values.move(stage.bounds, kFirst, step, solves);
        ASSERT_TRUE(run.factor.refactor(run.basis, run.timing).rejected.empty());
    }

    const std::vector<Index> flipped{0, 1};
    Ready ready{kFlipped, basis_with(2, 6, {4, 5})};
    biyos::simplex::Run &run = ready.run;
    Stage stage = stage_of(ready.form);
    Values values{run};
    Solves solves{ready.form};
};

}

TEST_F(ValueTest, Moved)
{
    take(2.0);
    EXPECT_EQ(values.state().point().x, Reals({2.0, 3.0, 2.0, 0.0, 10.0, 2.0}));
    EXPECT_EQ(values.state().point().d, Reals({-1.0, -3.0, 0.0, 1.0, 2.0, 0.0}));
    EXPECT_EQ(run.record.flips, 2);
    const std::vector<Status> statuses = statuses_of(run.basis);
    EXPECT_EQ(statuses,
              std::vector<Status>({Status::Upper,
                                   Status::Upper,
                                   Status::Basic,
                                   Status::Lower,
                                   Status::Lower,
                                   Status::Basic}));
    ASSERT_EQ(solves.column(run.factor, 3), Next::Continue);
    EXPECT_TRUE(values.confirmed(3, solves.column()));
    ASSERT_EQ(values.recompute(stage, Seating::Keep), Next::Continue);
    EXPECT_EQ(values.dual().count, 0);
    const Residual residual = residual_of(kFlipped, values.state().point());
    EXPECT_EQ(residual.values, 0.0);
    EXPECT_EQ(residual.primal, 0.0);
    EXPECT_EQ(residual.gap, 0.0);
}

TEST_F(ValueTest, Doubted)
{
    take(2.0);
    ASSERT_EQ(solves.column(run.factor, 0), Next::Continue);
    Reals column(solves.column().begin(), solves.column().end());
    EXPECT_TRUE(values.confirmed(0, column));
    column[0] += 1e-12;
    EXPECT_FALSE(values.confirmed(0, column));
}

TEST(DoubtTest, Rounded)
{
    Ready close(kClose, basis_with(2, 5, {0, 1}));
    Values values(close.run);
    ASSERT_EQ(values.recompute(stage_of(close.form), Seating::Keep), Next::Continue);
    EXPECT_TRUE(values.confirmed(2, Reals{-0x1p20, 0x1p20 + 0x1p-32}));
    EXPECT_FALSE(values.confirmed(2, Reals{-0x1p20, 0x1p20 + 0x1p-24}));
}

TEST_F(ValueTest, Absorbed)
{
    take(2.0 + 0.5e-6);
    const Reals before = values.state().point().d;
    values.absorb();
    EXPECT_NEAR(values.shifts()[2], 0.5e-6, 1e-15);
    EXPECT_EQ(values.shifts()[5], 0.0);
    ASSERT_EQ(values.recompute(stage, Seating::Keep), Next::Continue);
    for (const std::size_t j : {0U, 1U, 3U, 4U})
    {
        EXPECT_NEAR(values.state().point().d[j], before[j], 1e-15) << j;
    }
    EXPECT_EQ(values.state().d(2), 0.0);
}

TEST(SeatTest, Signed)
{
    Ready wrong(kWrong, basis_with(1, 5, {4}));
    const Stage whole = stage_of(wrong.form);
    Values seats(wrong.run);
    ASSERT_EQ(seats.recompute(whole, Seating::Keep), Next::Continue);
    EXPECT_EQ(seats.dual().count, 2);
    EXPECT_NEAR(seats.dual().sum, 1.0 + 3.75e-6, 1e-15);
    ASSERT_EQ(seats.recompute(whole, Seating::Sign), Next::Continue);
    EXPECT_EQ(seats.dual().count, 1);
    EXPECT_NEAR(seats.dual().sum, 3.75e-6, 1e-15);
    EXPECT_EQ(seats.state().x(2), 4.0);
    EXPECT_EQ(seats.state().x(4), 4.0);
    EXPECT_EQ(wrong.run.record.shifts, 0);
}

TEST(SeatTest, Shifted)
{
    Ready wrong(kWrong, basis_with(1, 5, {4}));
    const Stage whole = stage_of(wrong.form);
    Values seats(wrong.run);
    ASSERT_EQ(seats.recompute(whole, Seating::Shift), Next::Continue);
    EXPECT_EQ(seats.dual().count, 1);
    EXPECT_NEAR(seats.dual().sum, 2e-6, 1e-15);
    EXPECT_EQ(wrong.run.record.shifts, 3);
    EXPECT_EQ(seats.state().d(0), 0.0);
    EXPECT_NEAR(seats.state().d(1), -2e-6, 1e-15);
    EXPECT_NEAR(seats.limits().allowances[0], 0.5e-6, 1e-15);
    EXPECT_NEAR(seats.limits().allowances[1], 0.0, 1e-15);
    seats.restore();
    EXPECT_EQ(Reals(seats.shifts().begin(), seats.shifts().end()), Reals(5, 0.0));
}
