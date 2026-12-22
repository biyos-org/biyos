#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/convergence/complementarity.hpp"
#include "core/stopping/convergence/stationarity.hpp"
#include "core/stopping/stopping.hpp"

#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <vector>

namespace
{

using biyos::Env;
using biyos::kEpsilon;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::stopping::Check;
using biyos::stopping::Complementarity;
using biyos::stopping::Kind;
using biyos::stopping::Multipliers;
using biyos::stopping::Record;
using biyos::stopping::RestorationStationarity;
using biyos::stopping::Stationarity;
using biyos::stopping::Verdict;

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kGradient = 1e3;

class MeasureTest : public testing::Test
{
  protected:
    Record stationary(Real value, Real gradient, Real multiplier)
    {
        multipliers_.assign(1, multiplier);
        Record record;
        record.stationarity = value;
        record.scales.gradient = gradient;
        record.scales.multipliers = Multipliers{.rows = multipliers_, .bounds = {}};
        return record;
    }

    Record complementary(Real value, Real multiplier)
    {
        multipliers_.assign(1, multiplier);
        Record record;
        record.complementarity = value;
        record.scales.multipliers = Multipliers{.rows = {}, .bounds = multipliers_};
        return record;
    }

    static Record restoring(Real value, Real scale, Real gradient = 1.0)
    {
        Record record;
        record.stationarity = value;
        record.scales.restoration = scale;
        record.scales.gradient = gradient;
        return record;
    }

    Check restoration(const Record &record) const
    {
        return RestorationStationarity(Lookup(options_)).check(record);
    }

    Check stationarity(const Record &record) const
    {
        return Stationarity(Lookup(options_)).check(record);
    }

    Check complementarity(const Record &record) const
    {
        return Complementarity(Lookup(options_)).check(record);
    }

    Env env_;
    Options options_{env_};
    std::vector<Real> multipliers_;
};

}

TEST_F(MeasureTest, Stationary)
{
    const Check check = stationarity(stationary(5e-7, 0.5, 10.0));
    EXPECT_EQ(check.kind, Kind::Convergence);
    EXPECT_EQ(check.verdict, Verdict::Passed);
    EXPECT_EQ(check.value, 5e-7);
    EXPECT_EQ(check.scale, 1.0);
    EXPECT_EQ(check.absolute, 1e-3);
    EXPECT_EQ(check.relative, 1e-6);
    EXPECT_EQ(check.threshold, 1e-6);
    EXPECT_EQ(stationarity(stationary(2e-6, 0.5, 10.0)).verdict, Verdict::Failed);
}

TEST_F(MeasureTest, Gradient)
{
    const Check check = stationarity(stationary(5e-5, 100.0, 10.0));
    EXPECT_EQ(check.scale, 100.0);
    EXPECT_EQ(check.verdict, Verdict::Passed);
    EXPECT_EQ(stationarity(stationary(2e-4, 100.0, 10.0)).verdict, Verdict::Failed);
    EXPECT_EQ(stationarity(stationary(0.0, 500.0, 1e4)).scale, 500.0);
}

TEST_F(MeasureTest, Multipliers)
{
    const Check check = stationarity(stationary(5e-5, 2.0, 1e4));
    EXPECT_EQ(check.scale, 100.0);
    EXPECT_EQ(check.verdict, Verdict::Passed);
    EXPECT_EQ(stationarity(stationary(0.0, 2.0, 50.0)).scale, 2.0);
}

TEST_F(MeasureTest, Absolute)
{
    const Check check = stationarity(stationary(2e-3, 1e6, 0.0));
    EXPECT_EQ(check.threshold, 1e-3);
    EXPECT_EQ(check.verdict, Verdict::Failed);
    EXPECT_EQ(stationarity(stationary(5e-4, 1e6, 0.0)).verdict, Verdict::Passed);
}

TEST_F(MeasureTest, UnfilledStationarity)
{
    Record record = stationary(0.0, 1.0, 1.0);
    record.stationarity.reset();
    EXPECT_EQ(stationarity(record).verdict, Verdict::Skipped);
    record = stationary(0.0, 1.0, 1.0);
    record.scales.gradient.reset();
    EXPECT_EQ(stationarity(record).verdict, Verdict::Skipped);
    record = stationary(0.0, 1.0, 1.0);
    record.scales.multipliers.reset();
    EXPECT_EQ(stationarity(record).verdict, Verdict::Skipped);
    EXPECT_EQ(stationarity(record).kind, Kind::Convergence);
    EXPECT_EQ(stationarity(stationary(kNan, 1.0, 1.0)).verdict, Verdict::Failed);
}

TEST_F(MeasureTest, NanScale)
{
    EXPECT_EQ(stationarity(stationary(0.0, kNan, 0.0)).scale, 1.0);
    EXPECT_EQ(stationarity(stationary(0.0, kNan, 0.0)).verdict, Verdict::Passed);
}

TEST_F(MeasureTest, Nonfinite)
{
    for (const Real multiplier : {kNan, kInfinity, -kInfinity})
    {
        EXPECT_EQ(stationarity(stationary(0.0, 0.5, multiplier)).verdict, Verdict::Failed);
        EXPECT_EQ(complementarity(complementary(0.0, multiplier)).verdict, Verdict::Failed);
    }
    options_.set_double(Option::StatRel, 0.0);
    options_.set_double(Option::ComplRel, 0.0);
    EXPECT_EQ(stationarity(stationary(0.0, 0.5, kNan)).verdict, Verdict::Failed);
    EXPECT_EQ(complementarity(complementary(0.0, kInfinity)).verdict, Verdict::Failed);
}

TEST_F(MeasureTest, Negative)
{
    EXPECT_EQ(stationarity(stationary(-5.0, 1.0, 1.0)).verdict, Verdict::Failed);
    EXPECT_EQ(complementarity(complementary(-5.0, 1.0)).verdict, Verdict::Failed);
    EXPECT_EQ(complementarity(complementary(-0.0, 1.0)).verdict, Verdict::Passed);
}

TEST_F(MeasureTest, StationarityOptions)
{
    options_.set_double(Option::StatAbs, 1e-8);
    options_.set_double(Option::StatRel, 1e-2);
    const Check check = stationarity(stationary(5e-9, 1.0, 1.0));
    EXPECT_EQ(check.absolute, 1e-8);
    EXPECT_EQ(check.relative, 1e-2);
    EXPECT_EQ(check.threshold, 1e-8);
    EXPECT_EQ(check.verdict, Verdict::Passed);
    options_.set_double(Option::ComplAbs, 0.0);
    EXPECT_EQ(stationarity(stationary(5e-9, 1.0, 1.0)).verdict, Verdict::Passed);
}

TEST_F(MeasureTest, Restoration)
{
    const Check check = restoration(restoring(4e-11, 4.5e-5));
    EXPECT_EQ(check.kind, Kind::Convergence);
    EXPECT_EQ(check.verdict, Verdict::Passed);
    EXPECT_EQ(check.scale, 4.5e-5);
    EXPECT_EQ(check.threshold, 1e-6 * 4.5e-5);
    EXPECT_EQ(restoration(restoring(5e-11, 4.5e-5)).verdict, Verdict::Failed);
    EXPECT_EQ(restoration(restoring(2e-3, 1e6)).threshold, 1e-3);
    EXPECT_EQ(restoration(restoring(5e-4, 1e6)).verdict, Verdict::Passed);
    EXPECT_EQ(restoration(restoring(0.0, kNan)).verdict, Verdict::Failed);
}

TEST_F(MeasureTest, RestorationFloor)
{
    const Real floor = kEpsilon * kGradient;
    const Check check = restoration(restoring(floor, 0.0, kGradient));
    EXPECT_EQ(check.verdict, Verdict::Passed);
    EXPECT_EQ(check.scale, 0.0);
    EXPECT_EQ(check.threshold, floor);
    EXPECT_EQ(restoration(restoring(2.0 * floor, 0.0, kGradient)).verdict, Verdict::Failed);
    EXPECT_EQ(restoration(restoring(0.0, 0.0, kInfinity)).threshold, 0.0);
}

TEST_F(MeasureTest, UnfilledRestoration)
{
    Record record = restoring(0.0, 1.0);
    record.stationarity.reset();
    EXPECT_EQ(restoration(record).verdict, Verdict::Skipped);
    record = restoring(0.0, 1.0);
    record.scales.restoration.reset();
    EXPECT_EQ(restoration(record).verdict, Verdict::Skipped);
    record = restoring(0.0, 1.0);
    record.scales.gradient.reset();
    EXPECT_EQ(restoration(record).verdict, Verdict::Skipped);
    EXPECT_EQ(restoration(record).kind, Kind::Convergence);
}

TEST_F(MeasureTest, Complementary)
{
    const Check check = complementarity(complementary(5e-7, 10.0));
    EXPECT_EQ(check.kind, Kind::Convergence);
    EXPECT_EQ(check.verdict, Verdict::Passed);
    EXPECT_EQ(check.value, 5e-7);
    EXPECT_EQ(check.scale, 1.0);
    EXPECT_EQ(check.absolute, 1e-3);
    EXPECT_EQ(check.relative, 1e-6);
    EXPECT_EQ(complementarity(complementary(2e-6, 10.0)).verdict, Verdict::Failed);
    const Check scaled = complementarity(complementary(5e-5, 1e4));
    EXPECT_EQ(scaled.scale, 100.0);
    EXPECT_EQ(scaled.verdict, Verdict::Passed);
    EXPECT_EQ(complementarity(complementary(2e-3, 1e10)).verdict, Verdict::Failed);
}

TEST_F(MeasureTest, NoGradient)
{
    const std::array<Real, 2> rows{1e6, 1e6};
    Record record = complementary(5e-5, 10.0);
    record.scales.gradient = 1e6;
    record.scales.multipliers->rows = rows;
    EXPECT_EQ(complementarity(record).scale, 1.0);
    EXPECT_EQ(complementarity(record).verdict, Verdict::Failed);
}

TEST_F(MeasureTest, UnfilledComplementarity)
{
    Record record = complementary(0.0, 1.0);
    record.complementarity.reset();
    EXPECT_EQ(complementarity(record).verdict, Verdict::Skipped);
    record = complementary(0.0, 1.0);
    record.scales.multipliers.reset();
    EXPECT_EQ(complementarity(record).verdict, Verdict::Skipped);
    EXPECT_EQ(complementarity(complementary(kNan, 1.0)).verdict, Verdict::Failed);
}

TEST_F(MeasureTest, ComplementarityOptions)
{
    options_.set_double(Option::ComplAbs, 1e-8);
    options_.set_double(Option::ComplRel, 1e-2);
    const Check check = complementarity(complementary(5e-9, 1.0));
    EXPECT_EQ(check.absolute, 1e-8);
    EXPECT_EQ(check.relative, 1e-2);
    EXPECT_EQ(check.verdict, Verdict::Passed);
    options_.set_double(Option::StatAbs, 0.0);
    EXPECT_EQ(complementarity(complementary(5e-9, 1.0)).verdict, Verdict::Passed);
}
