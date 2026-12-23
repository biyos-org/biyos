#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/convergence/complements.hpp"
#include "core/stopping/convergence/feasibility.hpp"
#include "core/stopping/stopping.hpp"

#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <span>

namespace
{

using biyos::Band;
using biyos::Env;
using biyos::Lookup;
using biyos::Options;
using biyos::Real;
using biyos::Tolerances;
using biyos::stopping::Case;
using biyos::stopping::Check;
using biyos::stopping::Couple;
using biyos::stopping::Entry;
using biyos::stopping::Feasibility;
using biyos::stopping::Record;
using biyos::stopping::Sides;
using biyos::stopping::Verdict;

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kPast = 4e-6;
constexpr Real kNarrow = 1e-7;

Couple couple(Real a, Real b, Real lower, Real upper)
{
    return {.a = a, .b = b, .lower = lower, .upper = upper, .own = {}};
}

void expect_entry(const Entry &entry, Real lower, Real upper)
{
    EXPECT_EQ(entry.lower, lower);
    EXPECT_EQ(entry.upper, upper);
}

class ComplementsTest : public testing::Test
{
  protected:
    Check checked(const Couple &record) const
    {
        const Sides sides = biyos::stopping::sides_of(record, case_at(record));
        const std::array entries{sides.a, sides.b};
        Record measured;
        measured.bounds = std::span<const Entry>{};
        measured.rows = std::span<const Entry>{};
        measured.complements = entries;
        return Feasibility(Lookup(options_)).check(measured);
    }

    Verdict judged(const Couple &record) const { return checked(record).verdict; }

    Case case_at(const Couple &record) const
    {
        return biyos::stopping::case_of(record, Tolerances(Lookup(options_)));
    }

    Env env_;
    Options options_{env_};
};

}

TEST_F(ComplementsTest, Holds)
{
    EXPECT_EQ(judged(couple(0.0, 3.0, 0.0, 2.0)), Verdict::Passed);
    EXPECT_EQ(judged(couple(1.0, 0.0, 0.0, 2.0)), Verdict::Passed);
    EXPECT_EQ(judged(couple(2.0, -3.0, 0.0, 2.0)), Verdict::Passed);
}

TEST_F(ComplementsTest, Miss)
{
    EXPECT_EQ(checked(couple(-1.0, 3.0, 0.0, 2.0)).value, 1.0);
    EXPECT_EQ(checked(couple(-1.0, -0.5, 0.0, 2.0)).value, 1.0);
    EXPECT_EQ(checked(couple(1.0, 0.25, 0.0, 2.0)).value, 0.25);
    EXPECT_EQ(checked(couple(1.5, 3.0, 0.0, 2.0)).value, 1.5);
    EXPECT_EQ(checked(couple(3.0, 0.5, 0.0, 2.0)).value, 1.0);
    EXPECT_EQ(checked(couple(3.0, -3.0, 0.0, 2.0)).value, 1.0);
    EXPECT_EQ(checked(couple(1.5, -3.0, 0.0, 2.0)).value, 0.5);
}

TEST_F(ComplementsTest, Magnitude)
{
    const Check first = checked(couple(500.0, -3.0, 0.0, 400.0));
    EXPECT_EQ(first.value, 100.0);
    EXPECT_EQ(first.scale, 400.0);
    const Check second = checked(couple(1e8, 50.0, 0.0, kInfinity));
    EXPECT_EQ(second.value, 50.0);
    EXPECT_EQ(second.scale, 1.0);
}

TEST_F(ComplementsTest, Violated)
{
    EXPECT_EQ(judged(couple(-1.0, 3.0, 0.0, 2.0)), Verdict::Failed);
    EXPECT_EQ(judged(couple(1.0, kPast, 0.0, 2.0)), Verdict::Failed);
    EXPECT_EQ(judged(couple(1.0, -kPast, 0.0, 2.0)), Verdict::Failed);
    EXPECT_EQ(judged(couple(0.0, -1.0, 0.0, 2.0)), Verdict::Failed);
    EXPECT_EQ(judged(couple(2.0, 1.0, 0.0, 2.0)), Verdict::Failed);
    EXPECT_EQ(judged(couple(3.0, -3.0, 0.0, 2.0)), Verdict::Failed);
}

TEST_F(ComplementsTest, Remote)
{
    EXPECT_EQ(judged(couple(1e8, 50.0, 0.0, kInfinity)), Verdict::Failed);
    EXPECT_EQ(judged(couple(1e4, 5e-3, 0.0, kInfinity)), Verdict::Failed);
    EXPECT_EQ(judged(couple(1e10, 5000.0, 0.0, 1e10)), Verdict::Failed);
    EXPECT_EQ(judged(couple(-1e10, -5000.0, -1e10, 0.0)), Verdict::Failed);
}

TEST_F(ComplementsTest, Allowance)
{
    EXPECT_EQ(judged(couple(100.0 + 5e-5, 4e-5, 100.0, kInfinity)), Verdict::Passed);
    EXPECT_EQ(judged(couple(100.0 - 5e-5, -4e-5, -kInfinity, 100.0)), Verdict::Passed);
    EXPECT_EQ(judged(couple(100.0 + 5e-5, 4e-5, 100.0, 100.0)), Verdict::Passed);
    EXPECT_EQ(judged(couple(100.0 - 5e-5, -4e-5, 100.0, 100.0)), Verdict::Passed);
    EXPECT_EQ(judged(couple(100.0 + 2e-4, 1e-4, 100.0, kInfinity)), Verdict::Failed);
}

TEST_F(ComplementsTest, Own)
{
    Couple record = couple(1.0, 1e-3, 0.0, 2.0);
    EXPECT_EQ(judged(record), Verdict::Failed);
    record.own = Band{.absolute = 1e-2, .relative = 0.0};
    EXPECT_EQ(judged(record), Verdict::Passed);
    record.own = Band{.absolute = 0.0, .relative = 0.0};
    record.b = 1e-12;
    EXPECT_EQ(judged(record), Verdict::Failed);
    Couple remote = couple(100.5, 0.1, 100.0, kInfinity);
    EXPECT_EQ(judged(remote), Verdict::Failed);
    remote.own = Band{.absolute = 1e-2, .relative = 1e-2};
    EXPECT_EQ(judged(remote), Verdict::Passed);
}

TEST_F(ComplementsTest, Infinite)
{
    EXPECT_EQ(judged(couple(5.0, 0.0, 0.0, kInfinity)), Verdict::Passed);
    EXPECT_EQ(judged(couple(5.0, 1.0, 0.0, kInfinity)), Verdict::Failed);
    EXPECT_EQ(judged(couple(-5.0, 0.0, -kInfinity, 0.0)), Verdict::Passed);
    EXPECT_EQ(judged(couple(-5.0, -1.0, -kInfinity, 0.0)), Verdict::Failed);
    EXPECT_EQ(case_at(couple(kInfinity, 0.0, 0.0, kInfinity)), Case::Middle);
    EXPECT_EQ(case_at(couple(-kInfinity, 0.0, -kInfinity, 0.0)), Case::Middle);
}

TEST_F(ComplementsTest, Nan)
{
    EXPECT_EQ(judged(couple(1.0, kNan, 0.0, 2.0)), Verdict::Failed);
    EXPECT_EQ(judged(couple(kNan, 0.0, 0.0, 2.0)), Verdict::Failed);
}

TEST_F(ComplementsTest, Cases)
{
    EXPECT_EQ(case_at(couple(0.0, 3.0, 0.0, 2.0)), Case::Left);
    EXPECT_EQ(case_at(couple(1.0, 0.0, 0.0, 2.0)), Case::Middle);
    EXPECT_EQ(case_at(couple(2.0, -3.0, 0.0, 2.0)), Case::Right);
    EXPECT_EQ(case_at(couple(0.0, kPast, 0.0, 2.0)), Case::Left);
    EXPECT_EQ(case_at(couple(2.0, -kPast, 0.0, 2.0)), Case::Right);
    EXPECT_EQ(case_at(couple(kPast, 0.0, 0.0, 2.0)), Case::Middle);
    EXPECT_EQ(case_at(couple(1.0, 1.0, 0.0, 2.0)), Case::Middle);
    EXPECT_EQ(case_at(couple(3.0, 1.0, 0.0, 2.0)), Case::Middle);
}

TEST_F(ComplementsTest, Near)
{
    EXPECT_EQ(case_at(couple(100.0 + 5e-5, 4e-5, 100.0, kInfinity)), Case::Left);
    EXPECT_EQ(case_at(couple(1e6 + 0.5, 0.4, 1e6, kInfinity)), Case::Left);
    EXPECT_EQ(case_at(couple(100.0 - 5e-5, -4e-5, -kInfinity, 100.0)), Case::Right);
    EXPECT_EQ(case_at(couple(100.0 + 5e-5, 4e-5, 100.0, 100.0)), Case::Left);
    EXPECT_EQ(case_at(couple(100.0 - 5e-5, -4e-5, 100.0, 100.0)), Case::Right);
    EXPECT_EQ(case_at(couple(0.0, -1.0, 0.0, 2.0)), Case::Middle);
    EXPECT_EQ(case_at(couple(2.0, 1.0, 0.0, 2.0)), Case::Middle);
}

TEST_F(ComplementsTest, Corners)
{
    EXPECT_EQ(case_at(couple(0.0, 0.0, 0.0, 2.0)), Case::Lower);
    EXPECT_EQ(case_at(couple(1e-7, -1e-7, 0.0, 2.0)), Case::Lower);
    EXPECT_EQ(case_at(couple(2.0, 0.0, 0.0, 2.0)), Case::Upper);
    EXPECT_EQ(case_at(couple(2.0, 1e-7, 0.0, 2.0)), Case::Upper);
    EXPECT_EQ(case_at(couple(0.0, 0.0, 0.0, kInfinity)), Case::Lower);
    EXPECT_EQ(case_at(couple(0.0, 0.0, -kInfinity, 0.0)), Case::Upper);
    Couple loose = couple(0.0, 1e-4, 0.0, 2.0);
    EXPECT_EQ(case_at(loose), Case::Left);
    loose.own = Band{.absolute = 1e-3, .relative = 0.0};
    EXPECT_EQ(case_at(loose), Case::Lower);
}

TEST_F(ComplementsTest, Narrow)
{
    EXPECT_EQ(case_at(couple(0.0, 0.0, 0.0, kNarrow)), Case::Both);
    EXPECT_EQ(case_at(couple(kNarrow, 0.0, 0.0, kNarrow)), Case::Both);
    EXPECT_EQ(case_at(couple(0.0, 3.0, 0.0, kNarrow)), Case::Left);
    EXPECT_EQ(case_at(couple(kNarrow, -3.0, 0.0, kNarrow)), Case::Right);
}

TEST_F(ComplementsTest, Pinned)
{
    EXPECT_EQ(judged(couple(2.0, 5.0, 2.0, 2.0)), Verdict::Passed);
    EXPECT_EQ(judged(couple(2.0, -5.0, 2.0, 2.0)), Verdict::Passed);
    EXPECT_EQ(judged(couple(1.0, 0.0, 2.0, 2.0)), Verdict::Failed);
    EXPECT_EQ(case_at(couple(2.0, 0.0, 2.0, 2.0)), Case::Both);
    EXPECT_EQ(case_at(couple(2.0, 5.0, 2.0, 2.0)), Case::Left);
    EXPECT_EQ(case_at(couple(2.0, -5.0, 2.0, 2.0)), Case::Right);
}

TEST_F(ComplementsTest, Free)
{
    EXPECT_EQ(judged(couple(7.0, 0.0, -kInfinity, kInfinity)), Verdict::Passed);
    EXPECT_EQ(judged(couple(7.0, 1.0, -kInfinity, kInfinity)), Verdict::Failed);
    EXPECT_EQ(case_at(couple(7.0, 0.0, -kInfinity, kInfinity)), Case::Middle);
}

TEST_F(ComplementsTest, Sides)
{
    const Couple record = couple(1.0, 0.0, 0.0, 2.0);
    const Sides left = biyos::stopping::sides_of(record, Case::Left);
    expect_entry(left.a, 0.0, 0.0);
    expect_entry(left.b, 0.0, kInfinity);
    const Sides middle = biyos::stopping::sides_of(record, Case::Middle);
    expect_entry(middle.a, 0.0, 2.0);
    expect_entry(middle.b, 0.0, 0.0);
    const Sides right = biyos::stopping::sides_of(record, Case::Right);
    expect_entry(right.a, 2.0, 2.0);
    expect_entry(right.b, -kInfinity, 0.0);
    EXPECT_EQ(right.a.value, 1.0);
    EXPECT_EQ(right.b.value, 0.0);
}

TEST_F(ComplementsTest, CornerSides)
{
    const Couple record = couple(1.0, 0.0, 0.5, 2.0);
    const Sides lower = biyos::stopping::sides_of(record, Case::Lower);
    expect_entry(lower.a, 0.5, 0.5);
    expect_entry(lower.b, 0.0, 0.0);
    const Sides upper = biyos::stopping::sides_of(record, Case::Upper);
    expect_entry(upper.a, 2.0, 2.0);
    expect_entry(upper.b, 0.0, 0.0);
    const Sides both = biyos::stopping::sides_of(record, Case::Both);
    expect_entry(both.a, 0.5, 0.5);
    expect_entry(both.b, 0.0, 0.0);
}

TEST_F(ComplementsTest, Shared)
{
    Couple record = couple(0.0, 3.0, 0.0, 2.0);
    record.own = Band{.absolute = 1e-2, .relative = 0.0};
    const Sides sides = biyos::stopping::sides_of(record, Case::Left);
    EXPECT_EQ(sides.a.own.absolute, 1e-2);
    EXPECT_EQ(sides.b.own.absolute, 1e-2);
}
