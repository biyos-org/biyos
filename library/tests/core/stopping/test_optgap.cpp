#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/convergence/optgap.hpp"
#include "core/stopping/stopping.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <optional>

namespace
{

using biyos::Claim;
using biyos::Env;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::TerminationStatus;
using biyos::stopping::Check;
using biyos::stopping::Incumbent;
using biyos::stopping::Kind;
using biyos::stopping::OptimalityGap;
using biyos::stopping::Record;
using biyos::stopping::Tree;
using biyos::stopping::Verdict;

Record searched(std::optional<Real> incumbent, Real bound)
{
    Record record;
    record.tree = Tree{.incumbent = std::nullopt,
                       .bound = bound,
                       .proven = bound,
                       .nodes = 1,
                       .open = 1,
                       .undecided = false};
    if (incumbent)
    {
        record.tree->incumbent = Incumbent{.objective = *incumbent, .claim = Claim::Local};
    }
    return record;
}

class OptimalityGapTest : public testing::Test
{
  protected:
    OptimalityGap gap() const { return OptimalityGap(Lookup(options_)); }
    Check check(const Record &record) const { return gap().check(record); }

    Env env_;
    Options options_{env_};
};

}

TEST_F(OptimalityGapTest, Relative)
{
    const Check held = check(searched(-1e3, -1e3 - 0.05));
    EXPECT_EQ(held.kind, Kind::Convergence);
    EXPECT_EQ(held.verdict, Verdict::Passed);
    EXPECT_EQ(held.scale, 1e3);
    EXPECT_EQ(held.absolute, 1e-6);
    EXPECT_EQ(held.relative, 1e-4);
    EXPECT_EQ(held.threshold, 1e-1);
    EXPECT_EQ(check(searched(-1e3, -1e3 - 0.2)).verdict, Verdict::Failed);
    EXPECT_EQ(check(searched(1e3, 1e3 - 0.2)).verdict, Verdict::Failed);
}

TEST_F(OptimalityGapTest, Absolute)
{
    EXPECT_EQ(check(searched(0.0, -5e-5)).verdict, Verdict::Passed);
    EXPECT_EQ(check(searched(0.0, -2e-4)).verdict, Verdict::Failed);
    EXPECT_EQ(check(searched(0.0, 2e-4)).verdict, Verdict::Passed);
    options_.set_double(Option::TreeGapRel, 0.0);
    const Check floor = check(searched(0.0, -5e-7));
    EXPECT_EQ(floor.threshold, 1e-6);
    EXPECT_EQ(floor.verdict, Verdict::Passed);
    EXPECT_EQ(check(searched(0.0, -5e-6)).verdict, Verdict::Failed);
}

TEST_F(OptimalityGapTest, Larger)
{
    options_.set_double(Option::TreeGapAbs, 0.5);
    EXPECT_EQ(check(searched(1e3, 1e3 - 0.4)).verdict, Verdict::Passed);
    EXPECT_EQ(check(searched(1e3, 1e3 - 0.5)).verdict, Verdict::Passed);
    EXPECT_EQ(gap().allowance(1e3), 0.5);
    EXPECT_EQ(gap().allowance(-1e5), 10.0);
}

TEST_F(OptimalityGapTest, Allowance)
{
    for (const Real incumbent : {-1e5, -1.0, 0.0, 0.5, 1e3})
    {
        EXPECT_EQ(gap().allowance(incumbent), check(searched(incumbent, incumbent)).threshold);
    }
}

TEST_F(OptimalityGapTest, Unfound)
{
    const Check open = check(searched(std::nullopt, -kInfinity));
    EXPECT_EQ(open.verdict, Verdict::Failed);
    EXPECT_EQ(open.value, kInfinity);
    const Check exhausted = check(searched(std::nullopt, kInfinity));
    EXPECT_EQ(exhausted.verdict, Verdict::Failed);
    EXPECT_TRUE(std::isnan(exhausted.value));
    options_.set_double(Option::TreeGapAbs, kInfinity);
    EXPECT_EQ(check(searched(std::nullopt, -kInfinity)).verdict, Verdict::Failed);
    EXPECT_EQ(check(searched(std::nullopt, 3.0)).verdict, Verdict::Failed);
}

TEST_F(OptimalityGapTest, Closes)
{
    options_.set_double(Option::TreeGapAbs, kInfinity);
    EXPECT_FALSE(gap().closes(kInfinity, 9.5));
    options_.set_double(Option::TreeGapAbs, 0.5);
    options_.set_double(Option::TreeGapRel, 0.0);
    EXPECT_TRUE(gap().closes(10.0, 9.5));
    EXPECT_TRUE(gap().closes(10.0, 11.0));
    EXPECT_TRUE(gap().closes(10.0, kInfinity));
    EXPECT_FALSE(gap().closes(10.0, std::nextafter(9.5, 0.0)));
    EXPECT_FALSE(gap().closes(10.0, -kInfinity));
}

TEST_F(OptimalityGapTest, Rounding)
{
    options_.set_double(Option::TreeGapAbs, 1e-6);
    options_.set_double(Option::TreeGapRel, 0.0);
    const Check edge = check(searched(1964.2528297337042, 1964.2528287337041));
    EXPECT_GT(edge.value, edge.threshold);
    EXPECT_EQ(edge.verdict, Verdict::Failed);
}

TEST_F(OptimalityGapTest, Value)
{
    Record record = searched(10.0, 11.0);
    record.tree->proven = 9.0;
    EXPECT_EQ(check(record).value, -1.0);
}

TEST_F(OptimalityGapTest, Unbounded)
{
    for (const Option option : {Option::TreeGapAbs, Option::TreeGapRel})
    {
        options_.set_double(option, kInfinity);
        EXPECT_FALSE(gap().closes(10.0, -kInfinity));
        EXPECT_TRUE(gap().closes(10.0, -1e300));
        EXPECT_EQ(check(searched(10.0, -kInfinity)).verdict, Verdict::Failed);
    }
}

TEST_F(OptimalityGapTest, Proven)
{
    Record record = searched(10.0, 10.0);
    EXPECT_EQ(check(record).status, TerminationStatus::Optimal);
    record.tree->proven = 9.0;
    const Check estimate = check(record);
    EXPECT_EQ(estimate.verdict, Verdict::Passed);
    EXPECT_EQ(estimate.status, TerminationStatus::NotSolved);
    record.tree->bound = 9.0;
    EXPECT_EQ(check(record).status, TerminationStatus::NotSolved);
}

TEST_F(OptimalityGapTest, Unchecked)
{
    const Check skipped = check(Record{});
    EXPECT_EQ(skipped.verdict, Verdict::Skipped);
    EXPECT_TRUE(std::isnan(skipped.value));
}
