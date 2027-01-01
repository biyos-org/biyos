#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/clock.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/interrupt.hpp"
#include "core/timing/timer.hpp"
#include "solver/bricks.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace
{

using biyos::Band;
using biyos::Claim;
using biyos::Deadline;
using biyos::Env;
using biyos::FakeClock;
using biyos::Interrupt;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::Stopping;
using biyos::TerminationStatus;
using biyos::Timing;
using biyos::TimingTree;
using biyos::Tolerances;
using biyos::stopping::Check;
using biyos::stopping::check_of;
using biyos::stopping::Corners;
using biyos::stopping::Duals;
using biyos::stopping::Entry;
using biyos::stopping::fills_of;
using biyos::stopping::final_slots_of;
using biyos::stopping::kComplementarity;
using biyos::stopping::kFeasibility;
using biyos::stopping::kGap;
using biyos::stopping::kStationarity;
using biyos::stopping::kStrong;
using biyos::stopping::Measures;
using biyos::stopping::measures;
using biyos::stopping::Multipliers;
using biyos::stopping::Policy;
using biyos::stopping::Record;
using biyos::stopping::Report;
using biyos::stopping::restoration_slots_of;
using biyos::stopping::Slot;
using biyos::stopping::Verdict;

constexpr std::array<std::string_view, 7> kNames{"feasibility",
                                                 "stationarity",
                                                 "complementarity",
                                                 "gap",
                                                 "certificate",
                                                 "iterations",
                                                 "deadline"};
constexpr std::array<Real, 2> kLarge{-1e4, 3e4};

void expect_band(Band band, Real absolute, Real relative)
{
    EXPECT_EQ(band.absolute, absolute);
    EXPECT_EQ(band.relative, relative);
}

std::vector<std::string_view> bricks_of(std::span<const Slot> slots)
{
    std::vector<std::string_view> bricks;
    for (const Slot &slot : slots)
    {
        bricks.push_back(slot.brick);
    }
    return bricks;
}

Corners cornered(Real a, Real b)
{
    return {.lower = Duals{.a = a, .b = b}, .upper = std::nullopt};
}

class PresetTest : public testing::Test
{
  protected:
    PresetTest()
    {
        biyos::solver::add_bricks(env_.registry(), env_.pool());
        record_.bounds = std::span<const Entry>(bounds_);
        record_.rows = std::span<const Entry>{};
        record_.stationarity = 1e-7;
        record_.complementarity = 5e-9;
        record_.gap = 5e-9;
        record_.scales = {.gradient = 50.0,
                          .multipliers = Multipliers{},
                          .objective = -1e4,
                          .restoration = std::nullopt};
        record_.iteration = 0;
        record_.deadline = &deadline_;
    }

    Lookup lookup(Stopping preset) const { return Lookup(options_).filled(fills_of(preset)); }

    Report decided(Stopping preset)
    {
        const Lookup filled = lookup(preset);
        Policy policy(env_.registry(), filled, preset);
        TimingTree tree;
        return policy.decide(record_, Timing{env_.stream(), tree});
    }

    Report restored(Stopping preset)
    {
        const Lookup filled = lookup(preset);
        Policy policy(env_.registry(), filled, restoration_slots_of(preset));
        TimingTree tree;
        return policy.decide(record_, Timing{env_.stream(), tree});
    }

    Report concluded(Stopping preset)
    {
        const Lookup filled = lookup(preset);
        Policy policy(env_.registry(), filled, final_slots_of(preset));
        TimingTree tree;
        return policy.decide(record_, Timing{env_.stream(), tree});
    }

    Env env_;
    Options options_{env_};
    FakeClock clock_;
    Interrupt interrupt_;
    Deadline deadline_{Lookup(options_), clock_, interrupt_};
    std::array<Entry, 1> bounds_{
        Entry{.value = 100.0 + 5e-7, .lower = 0.0, .upper = 100.0, .own = {}}};
    Record record_;
};

}

TEST_F(PresetTest, Names)
{
    const Report report = decided(Stopping::Gap);
    ASSERT_EQ(report.checks.size(), kNames.size());
    for (std::size_t i = 0; i < kNames.size(); ++i)
    {
        EXPECT_EQ(report.checks[i].name, kNames[i]);
    }
}

TEST_F(PresetTest, Holds)
{
    const Lookup filled = lookup(Stopping::Gap);
    const Policy policy(env_.registry(), filled, Stopping::Gap);
    EXPECT_TRUE(policy.holds(record_));
    record_.gap = 1.0;
    EXPECT_FALSE(policy.holds(record_));
}

TEST_F(PresetTest, Thresholds)
{
    const Report report = decided(Stopping::Gap);
    EXPECT_EQ(report.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(report.claim, Claim::Local);
    const Check &feasibility = check_of(report, kFeasibility);
    EXPECT_EQ(feasibility.scale, 100.0);
    EXPECT_EQ(feasibility.absolute, 0.0);
    EXPECT_EQ(feasibility.relative, 1e-8);
    EXPECT_EQ(feasibility.threshold, 100.0 * 1e-8);
    const Check &stationarity = check_of(report, kStationarity);
    EXPECT_EQ(stationarity.scale, 50.0);
    EXPECT_EQ(stationarity.absolute, kInfinity);
    EXPECT_EQ(stationarity.threshold, 50.0 * 1e-8);
    const Check &complementarity = check_of(report, kComplementarity);
    EXPECT_EQ(complementarity.scale, 1.0);
    EXPECT_EQ(complementarity.absolute, kInfinity);
    EXPECT_EQ(complementarity.threshold, 1e-8);
    const Check &gap = check_of(report, kGap);
    EXPECT_EQ(gap.scale, 1e4);
    EXPECT_EQ(gap.threshold, 1e4 * 1e-8);
}

TEST_F(PresetTest, Gap)
{
    record_.gap = 1e-3;
    record_.scales.objective = 1.0;
    EXPECT_EQ(decided(Stopping::Kkt).status, TerminationStatus::LocallySolved);
    const Report report = decided(Stopping::Gap);
    EXPECT_EQ(report.status, TerminationStatus::NotSolved);
    EXPECT_EQ(report.claim, Claim::None);
    EXPECT_EQ(check_of(report, kGap).verdict, Verdict::Failed);
    EXPECT_EQ(check_of(report, kComplementarity).verdict, Verdict::Passed);
}

TEST_F(PresetTest, Feasibility)
{
    bounds_[0].value = 100.0 + 2e-6;
    EXPECT_EQ(decided(Stopping::Kkt).status, TerminationStatus::LocallySolved);
    const Report report = decided(Stopping::Gap);
    EXPECT_EQ(report.status, TerminationStatus::NotSolved);
    EXPECT_EQ(check_of(report, kFeasibility).verdict, Verdict::Failed);
}

TEST_F(PresetTest, Multipliers)
{
    record_.scales.multipliers = Multipliers{.rows = kLarge, .bounds = kLarge};
    record_.stationarity = 1e-6;
    record_.complementarity = 1e-7;
    EXPECT_EQ(decided(Stopping::Kkt).status, TerminationStatus::LocallySolved);
    const Report report = decided(Stopping::Gap);
    EXPECT_EQ(check_of(report, kStationarity).scale, 50.0);
    EXPECT_EQ(check_of(report, kStationarity).verdict, Verdict::Failed);
    EXPECT_EQ(check_of(report, kComplementarity).scale, 1.0);
    EXPECT_EQ(check_of(report, kComplementarity).verdict, Verdict::Failed);
}

TEST_F(PresetTest, Final)
{
    const std::vector<std::string_view> kkt{"feasibility",
                                            "stationarity",
                                            "complementarity",
                                            "strong",
                                            "certificate",
                                            "iterations",
                                            "deadline"};
    const std::vector<std::string_view> gap{"feasibility",
                                            "gap_stationarity",
                                            "gap_complementarity",
                                            "gap_strong",
                                            "gap",
                                            "certificate",
                                            "iterations",
                                            "deadline"};
    EXPECT_EQ(bricks_of(final_slots_of(Stopping::Auto)), kkt);
    EXPECT_EQ(bricks_of(final_slots_of(Stopping::Kkt)), kkt);
    EXPECT_EQ(bricks_of(final_slots_of(Stopping::Gap)), gap);
}

TEST_F(PresetTest, Refused)
{
    const std::array corners{cornered(-1.0, 1.0)};
    record_.corners = corners;
    for (const Stopping preset : {Stopping::Kkt, Stopping::Gap})
    {
        EXPECT_EQ(decided(preset).claim, Claim::Local);
        const Report report = concluded(preset);
        EXPECT_EQ(report.status, TerminationStatus::NotSolved);
        EXPECT_EQ(report.claim, Claim::None);
        EXPECT_EQ(check_of(report, kStrong).verdict, Verdict::Failed);
    }
}

TEST_F(PresetTest, Strong)
{
    constexpr std::array<Real, 4> kRows{-0.5, 0.0, 1e12, 0.0};
    const std::array corners{cornered(kRows[0], kRows[1]), cornered(kRows[2], kRows[3])};
    record_.corners = corners;
    record_.scales.multipliers = Multipliers{.rows = kRows, .bounds = {}};
    const Report report = concluded(Stopping::Gap);
    const Check &strong = check_of(report, kStrong);
    EXPECT_EQ(strong.verdict, Verdict::Failed);
    EXPECT_EQ(strong.value, 0.5);
    EXPECT_EQ(strong.scale, 50.0);
    EXPECT_EQ(strong.threshold, 50.0 * 1e-8);
    EXPECT_EQ(report.claim, Claim::None);
}

TEST_F(PresetTest, Scale)
{
    record_.corners = std::span<const Corners>{};
    record_.scales.multipliers = Multipliers{.rows = kLarge, .bounds = kLarge};
    for (const Stopping preset : {Stopping::Kkt, Stopping::Gap})
    {
        const Report report = concluded(preset);
        const Check &strong = check_of(report, kStrong);
        const Check &stationarity = check_of(report, kStationarity);
        EXPECT_EQ(strong.scale, stationarity.scale);
        EXPECT_EQ(strong.threshold, stationarity.threshold);
    }
}

TEST_F(PresetTest, Unfilled)
{
    record_.scales.multipliers.reset();
    Report report = decided(Stopping::Gap);
    EXPECT_EQ(report.status, TerminationStatus::LocallySolved);
    record_.stationarity.reset();
    report = decided(Stopping::Gap);
    EXPECT_EQ(check_of(report, kStationarity).verdict, Verdict::Skipped);
    record_.stationarity = 1e-7;
    record_.scales.gradient.reset();
    record_.complementarity.reset();
    report = decided(Stopping::Gap);
    EXPECT_EQ(report.status, TerminationStatus::NotSolved);
    EXPECT_EQ(check_of(report, kStationarity).verdict, Verdict::Skipped);
    EXPECT_EQ(check_of(report, kComplementarity).verdict, Verdict::Skipped);
}

TEST_F(PresetTest, Bands)
{
    options_.set_double(Option::StatRel, 1e-4);
    options_.set_double(Option::ComplRel, 1e-6);
    record_.scales.gradient = 0.5;
    const Report report = decided(Stopping::Gap);
    const Check &stationarity = check_of(report, kStationarity);
    EXPECT_EQ(stationarity.scale, 1.0);
    EXPECT_EQ(stationarity.threshold, 1e-4);
    EXPECT_EQ(check_of(report, kComplementarity).threshold, 1e-6);
}

TEST_F(PresetTest, Fills)
{
    const Tolerances gap(lookup(Stopping::Gap));
    expect_band(gap.feasibility({}), 0.0, 1e-8);
    expect_band(gap.stationarity(), kInfinity, 1e-8);
    expect_band(gap.complementarity(), kInfinity, 1e-8);
    expect_band(gap.gap(), kInfinity, 1e-8);
    for (const Stopping preset : {Stopping::Auto, Stopping::Kkt})
    {
        EXPECT_TRUE(fills_of(preset).empty());
    }
}

TEST_F(PresetTest, UserSet)
{
    options_.set_double(Option::StatRel, 1e-4);
    options_.set_double(Option::FeasAbs, 1e-6);
    const Tolerances gap(lookup(Stopping::Gap));
    expect_band(gap.stationarity(), kInfinity, 1e-4);
    expect_band(gap.feasibility({}), 1e-6, 1e-8);
    expect_band(gap.complementarity(), kInfinity, 1e-8);
}

TEST_F(PresetTest, Barrier)
{
    const Tolerances gap(lookup(Stopping::Gap));
    record_.pairs = 100000;
    const Measures measured = measures(record_, gap, Stopping::Gap);
    EXPECT_EQ(measured.complementarity.threshold, 1e-8);
    EXPECT_EQ(measured.barrier, 1e4 * 1e-8 / 1e5);
    EXPECT_EQ(measures(record_, gap, Stopping::Kkt).barrier, 1e-8);
    EXPECT_EQ(measures(record_, gap, Stopping::Auto).barrier, 1e-8);
    record_.pairs = 10;
    EXPECT_EQ(measures(record_, gap, Stopping::Gap).barrier, 1e-8);
    record_.pairs = 100000;
    record_.gap.reset();
    EXPECT_EQ(measures(record_, gap, Stopping::Gap).barrier, 1e-8);
}

TEST_F(PresetTest, BarrierScale)
{
    const Tolerances gap(lookup(Stopping::Gap));
    record_.scales.multipliers = Multipliers{.rows = {}, .bounds = kLarge};
    record_.pairs = 10;
    EXPECT_EQ(measures(record_, gap, Stopping::Gap).barrier, 1e-8);
    EXPECT_EQ(measures(record_, gap, Stopping::Kkt).barrier, 200 * 1e-8);
}

TEST_F(PresetTest, Unpaired)
{
    options_.set_double(Option::ComplRel, 1e-6);
    record_.scales.objective = 0.5;
    const Measures measured = measures(record_, Tolerances(lookup(Stopping::Gap)), Stopping::Gap);
    EXPECT_EQ(measured.complementarity.threshold, 1e-6);
    EXPECT_EQ(measured.barrier, 1e-8);
}

TEST_F(PresetTest, Restoration)
{
    record_.scales.restoration = 1e-2;
    const Report report = restored(Stopping::Kkt);
    ASSERT_EQ(report.checks.size(), decided(Stopping::Kkt).checks.size());
    const Check &stationarity = check_of(report, kStationarity);
    EXPECT_EQ(stationarity.scale, 1e-2);
    EXPECT_EQ(stationarity.threshold, 1e-2 * 1e-6);
    EXPECT_EQ(stationarity.verdict, Verdict::Failed);
    EXPECT_EQ(check_of(decided(Stopping::Kkt), kStationarity).verdict, Verdict::Passed);
    EXPECT_EQ(check_of(restored(Stopping::Auto), kStationarity).scale, 1e-2);
}

TEST_F(PresetTest, GapRestoration)
{
    record_.scales.restoration = 1e-2;
    const Report report = restored(Stopping::Gap);
    ASSERT_EQ(report.checks.size(), kNames.size());
    EXPECT_EQ(check_of(report, kStationarity).scale, 50.0);
    EXPECT_EQ(check_of(report, kGap).verdict, Verdict::Passed);
}
