#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/convergence/feasibility.hpp"
#include "core/stopping/stopping.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <span>
#include <vector>

namespace
{

using biyos::Band;
using biyos::Env;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::stopping::Check;
using biyos::stopping::Entry;
using biyos::stopping::Feasibility;
using biyos::stopping::Kind;
using biyos::stopping::Record;
using biyos::stopping::Verdict;

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

Entry entry(Real value, Real lower, Real upper)
{
    return {.value = value, .lower = lower, .upper = upper, .own = {}};
}

Entry owned(Real value, Real lower, Band own)
{
    return {.value = value, .lower = lower, .upper = kInfinity, .own = own};
}

class FeasibilityTest : public testing::Test
{
  protected:
    Check checked(std::span<const Entry> bounds, std::span<const Entry> rows) const
    {
        Record record;
        record.bounds = bounds;
        record.rows = rows;
        return Feasibility(Lookup(options_)).check(record);
    }

    Check row(const Entry &single) const { return checked({}, {&single, 1}); }

    Env env_;
    Options options_{env_};
};

}

TEST_F(FeasibilityTest, Held)
{
    const Real excess = std::ldexp(1.0, -21);
    const std::vector<Entry> bounds{entry(0.5, 0.0, 1.0), entry(-3.0, -kInfinity, kInfinity)};
    const std::vector<Entry> rows{entry(2.0, 2.0, 2.0), entry(1.0 + excess, 0.0, 1.0)};
    const Check check = checked(bounds, rows);
    EXPECT_EQ(check.kind, Kind::Convergence);
    EXPECT_EQ(check.verdict, Verdict::Passed);
    EXPECT_EQ(check.value, excess);
    EXPECT_EQ(check.scale, 1.0);
    EXPECT_EQ(check.absolute, 1e-6);
    EXPECT_EQ(check.relative, 1e-6);
    EXPECT_EQ(check.threshold, 1e-6);
}

TEST_F(FeasibilityTest, Failed)
{
    const std::vector<Entry> bounds{entry(-1e-3, 0.0, 1.0)};
    const Check check = checked(bounds, {});
    EXPECT_EQ(check.verdict, Verdict::Failed);
    EXPECT_EQ(check.value, 1e-3);
    EXPECT_EQ(check.scale, 1.0);
    EXPECT_EQ(row(entry(1.0 + 2e-6, 0.0, 1.0)).verdict, Verdict::Failed);
    EXPECT_EQ(row(entry(-2e-6, 0.0, 1.0)).verdict, Verdict::Failed);
}

TEST_F(FeasibilityTest, Empty)
{
    const Check check = checked({}, {});
    EXPECT_EQ(check.verdict, Verdict::Passed);
    EXPECT_EQ(check.value, 0.0);
    EXPECT_EQ(check.scale, 1.0);
    EXPECT_EQ(check.absolute, 1e-6);
    EXPECT_EQ(check.relative, 1e-6);
}

TEST_F(FeasibilityTest, Unfilled)
{
    const std::vector<Entry> entries{entry(0.0, 0.0, 0.0)};
    Record record;
    const Feasibility feasibility{Lookup(options_)};
    EXPECT_EQ(feasibility.check(record).verdict, Verdict::Skipped);
    record.bounds = entries;
    EXPECT_EQ(feasibility.check(record).verdict, Verdict::Skipped);
    record.bounds.reset();
    record.rows = entries;
    EXPECT_EQ(feasibility.check(record).verdict, Verdict::Skipped);
    record.bounds = entries;
    EXPECT_EQ(feasibility.check(record).verdict, Verdict::Passed);
    EXPECT_EQ(feasibility.check(record).kind, Kind::Convergence);
}

TEST_F(FeasibilityTest, Relative)
{
    const Check check = row(entry(1e9 - 500.0, 1e9, kInfinity));
    EXPECT_EQ(check.verdict, Verdict::Passed);
    EXPECT_EQ(check.value, 500.0);
    EXPECT_EQ(check.scale, 1e9);
    EXPECT_EQ(check.threshold, 1e3);
    EXPECT_EQ(row(entry(1e9 - 2000.0, 1e9, kInfinity)).verdict, Verdict::Failed);
    const Check upper = row(entry(-1e9 + 500.0, -kInfinity, -1e9));
    EXPECT_EQ(upper.verdict, Verdict::Passed);
    EXPECT_EQ(upper.scale, 1e9);
}

TEST_F(FeasibilityTest, Overrides)
{
    EXPECT_EQ(row(owned(-1e-3, 0.0, {})).verdict, Verdict::Failed);
    const Check loose = row(owned(-1e-3, 0.0, {.absolute = 1e-2}));
    EXPECT_EQ(loose.verdict, Verdict::Passed);
    EXPECT_EQ(loose.absolute, 1e-2);
    EXPECT_EQ(loose.relative, 1e-6);
    EXPECT_EQ(loose.threshold, 1e-2);
    EXPECT_EQ(row(owned(-5e-7, 0.0, {})).verdict, Verdict::Passed);
    const Check tight = row(owned(-5e-7, 0.0, {.absolute = 0.0, .relative = 0.0}));
    EXPECT_EQ(tight.verdict, Verdict::Failed);
    EXPECT_EQ(tight.absolute, 0.0);
    EXPECT_EQ(tight.relative, 0.0);
    const Check relative = row(owned(9.95, 10.0, {.relative = 1e-2}));
    EXPECT_EQ(relative.verdict, Verdict::Passed);
    EXPECT_EQ(relative.absolute, 1e-6);
    EXPECT_EQ(relative.relative, 1e-2);
    EXPECT_EQ(relative.scale, 10.0);
    EXPECT_EQ(row(owned(9.85, 10.0, {.relative = 1e-2})).verdict, Verdict::Failed);
}

TEST_F(FeasibilityTest, OwnRecord)
{
    const std::vector<Entry> bounds{owned(-1e-3, 0.0, {.absolute = 1e-2}), owned(-1e-4, 0.0, {})};
    const Check check = checked(bounds, {});
    EXPECT_EQ(check.verdict, Verdict::Failed);
    EXPECT_EQ(check.value, 1e-4);
    EXPECT_EQ(check.absolute, 1e-6);
}

TEST_F(FeasibilityTest, Worst)
{
    const std::vector<Entry> bounds{entry(-1e-3, 0.0, 1.0), entry(-2e-3, 0.0, 1.0)};
    const std::vector<Entry> rows{entry(1.0 + 5e-4, 0.0, 1.0)};
    EXPECT_EQ(checked(bounds, rows).value, 2e-3);
    EXPECT_EQ(checked(rows, bounds).value, 2e-3);
    const std::vector<Entry> mixed{entry(1e9 - 500.0, 1e9, kInfinity), entry(-1e-3, 0.0, 1.0)};
    const Check failing = checked({}, mixed);
    EXPECT_EQ(failing.verdict, Verdict::Failed);
    EXPECT_EQ(failing.value, 1e-3);
    const std::vector<Entry> passing{entry(-5e-7, 0.0, 1.0), entry(1e9 - 500.0, 1e9, kInfinity)};
    const Check largest = checked(passing, {});
    EXPECT_EQ(largest.verdict, Verdict::Passed);
    EXPECT_EQ(largest.value, 500.0);
    EXPECT_EQ(largest.scale, 1e9);
    const std::vector<Entry> reversed{entry(-1e-3, 0.0, 1.0), entry(1e9 - 500.0, 1e9, kInfinity)};
    EXPECT_EQ(checked(reversed, {}).verdict, Verdict::Failed);
    EXPECT_EQ(checked(reversed, {}).value, 1e-3);
    const std::vector<Entry> tied{entry(2.5, 0.0, 2.0), entry(10.5, 0.0, 10.0)};
    EXPECT_EQ(checked(tied, {}).value, 0.5);
    EXPECT_EQ(checked(tied, {}).scale, 2.0);
}

TEST_F(FeasibilityTest, Sides)
{
    const Check upper = row(entry(1e6 + 2.0, -10.0, 1e6));
    EXPECT_EQ(upper.verdict, Verdict::Failed);
    EXPECT_EQ(upper.value, 2.0);
    EXPECT_EQ(upper.scale, 1e6);
    EXPECT_EQ(upper.threshold, 1.0);
    const Check lower = row(entry(-12.0, -10.0, 1e6));
    EXPECT_EQ(lower.value, 2.0);
    EXPECT_EQ(lower.scale, 10.0);
}

TEST_F(FeasibilityTest, Undefined)
{
    for (const Real value : {kInfinity, -kInfinity, kNan})
    {
        SCOPED_TRACE(value);
        for (const Entry &bounded : {entry(value, 0.0, kInfinity),
                                     entry(value, -kInfinity, 0.0),
                                     entry(value, 0.0, 1.0),
                                     entry(value, 0.0, 0.0)})
        {
            const Check check = row(bounded);
            EXPECT_EQ(check.verdict, Verdict::Failed);
            EXPECT_TRUE(std::isnan(check.value));
            EXPECT_EQ(check.scale, 1.0);
            EXPECT_EQ(check.threshold, 1e-6);
        }
    }
}

TEST_F(FeasibilityTest, Free)
{
    for (const Real value : {-3.0, kInfinity, -kInfinity, kNan})
    {
        SCOPED_TRACE(value);
        const Check check = row(entry(value, -kInfinity, kInfinity));
        EXPECT_EQ(check.verdict, Verdict::Passed);
        EXPECT_EQ(check.value, 0.0);
        EXPECT_EQ(check.scale, 1.0);
        EXPECT_EQ(check.threshold, 1e-6);
    }
}

TEST_F(FeasibilityTest, UndefinedFirst)
{
    const Entry violated = entry(-1e300, 0.0, 1.0);
    for (const Real value : {kInfinity, kNan})
    {
        SCOPED_TRACE(value);
        const Entry missing = entry(value, 0.0, kInfinity);
        for (const auto &bounds : {std::vector{violated, missing}, std::vector{missing, violated}})
        {
            const Check check = checked(bounds, {});
            EXPECT_EQ(check.verdict, Verdict::Failed);
            EXPECT_TRUE(std::isnan(check.value));
        }
        const std::vector free{entry(value, -kInfinity, kInfinity), violated};
        EXPECT_EQ(checked(free, {}).value, 1e300);
    }
}

TEST_F(FeasibilityTest, ReadsOptions)
{
    options_.set_double(Option::FeasAbs, 1e-2);
    const Check check = row(entry(-1e-3, 0.0, 1.0));
    EXPECT_EQ(check.verdict, Verdict::Passed);
    EXPECT_EQ(check.absolute, 1e-2);
    options_.set_double(Option::FeasAbs, 0.0);
    options_.set_double(Option::FeasRel, 1e-2);
    EXPECT_EQ(row(entry(9.95, 10.0, 20.0)).verdict, Verdict::Passed);
    EXPECT_EQ(row(entry(0.995, 1.0, 2.0)).relative, 1e-2);
}
