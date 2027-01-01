#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/convergence/gap.hpp"
#include "core/stopping/stopping.hpp"

#include <gtest/gtest.h>

#include <limits>

namespace
{

using biyos::Env;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::stopping::Check;
using biyos::stopping::Gap;
using biyos::stopping::Kind;
using biyos::stopping::Record;
using biyos::stopping::Verdict;

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

Record gapped(Real gap, Real objective)
{
    Record record;
    record.gap = gap;
    record.scales.objective = objective;
    return record;
}

class GapTest : public testing::Test
{
  protected:
    Check check(const Record &record) const { return Gap(Lookup(options_)).check(record); }

    Env env_;
    Options options_{env_};
};

}

TEST_F(GapTest, Unit)
{
    const Check held = check(gapped(5e-9, 0.5));
    EXPECT_EQ(held.kind, Kind::Convergence);
    EXPECT_EQ(held.verdict, Verdict::Passed);
    EXPECT_EQ(held.value, 5e-9);
    EXPECT_EQ(held.scale, 1.0);
    EXPECT_EQ(held.absolute, kInfinity);
    EXPECT_EQ(held.relative, 1e-8);
    EXPECT_EQ(held.threshold, 1e-8);
    EXPECT_EQ(check(gapped(2e-8, 0.5)).verdict, Verdict::Failed);
}

TEST_F(GapTest, Objective)
{
    const Check held = check(gapped(5e-5, -1e4));
    EXPECT_EQ(held.scale, 1e4);
    EXPECT_EQ(held.threshold, 1e-4);
    EXPECT_EQ(held.verdict, Verdict::Passed);
    EXPECT_EQ(check(gapped(2e-4, -1e4)).verdict, Verdict::Failed);
    EXPECT_EQ(check(gapped(2e-4, 1e4)).verdict, Verdict::Failed);
}

TEST_F(GapTest, Options)
{
    options_.set_double(Option::GapAbs, 1e-6);
    options_.set_double(Option::GapRel, 1e-4);
    const Check capped = check(gapped(5e-6, 1e3));
    EXPECT_EQ(capped.absolute, 1e-6);
    EXPECT_EQ(capped.relative, 1e-4);
    EXPECT_EQ(capped.threshold, 1e-6);
    EXPECT_EQ(capped.verdict, Verdict::Failed);
    EXPECT_EQ(check(gapped(5e-7, 1e3)).verdict, Verdict::Passed);
    options_.set_double(Option::ComplAbs, 0.0);
    EXPECT_EQ(check(gapped(5e-7, 1e3)).verdict, Verdict::Passed);
}

TEST_F(GapTest, Missed)
{
    Record record = gapped(6e-9, 0.5);
    record.missed = {.largest = 1e-9, .total = 3e-9};
    EXPECT_EQ(check(record).value, 6e-9 + 3e-9);
    EXPECT_EQ(check(record).verdict, Verdict::Passed);
    record.missed.total = 6e-9;
    EXPECT_EQ(check(record).verdict, Verdict::Failed);
    record.missed.total = kInfinity;
    EXPECT_EQ(check(record).verdict, Verdict::Failed);
}

TEST_F(GapTest, Unfilled)
{
    Record record = gapped(0.0, 1.0);
    record.gap.reset();
    EXPECT_EQ(check(record).verdict, Verdict::Skipped);
    record = gapped(0.0, 1.0);
    record.scales.objective.reset();
    EXPECT_EQ(check(record).verdict, Verdict::Skipped);
}

TEST_F(GapTest, Nonfinite)
{
    EXPECT_EQ(check(gapped(kNan, 1.0)).verdict, Verdict::Failed);
    EXPECT_EQ(check(gapped(kInfinity, 1.0)).verdict, Verdict::Failed);
    EXPECT_EQ(check(gapped(0.0, kInfinity)).verdict, Verdict::Failed);
    EXPECT_EQ(check(gapped(0.0, -kInfinity)).verdict, Verdict::Failed);
    EXPECT_EQ(check(gapped(0.0, kNan)).verdict, Verdict::Failed);
    EXPECT_EQ(check(gapped(-1e-20, 1.0)).verdict, Verdict::Failed);
}

TEST_F(GapTest, Unbounded)
{
    options_.set_double(Option::GapRel, kInfinity);
    EXPECT_EQ(check(gapped(1e300, 1.0)).verdict, Verdict::Passed);
    EXPECT_EQ(check(gapped(kInfinity, 1.0)).verdict, Verdict::Failed);
    EXPECT_EQ(check(gapped(kNan, 1.0)).verdict, Verdict::Failed);
}
