#include "contract.hpp"
#include "core/bricks/brick.hpp"
#include "core/bricks/registry.hpp"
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
#include "failure.hpp"
#include "solver/bricks.hpp"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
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
using biyos::selectable;
using biyos::Stopping;
using biyos::TerminationStatus;
using biyos::Timing;
using biyos::TimingTree;
using biyos::Tolerances;
using biyos::stopping::add;
using biyos::stopping::adopt_limits;
using biyos::stopping::binds;
using biyos::stopping::Check;
using biyos::stopping::check_of;
using biyos::stopping::complementarity_of;
using biyos::stopping::Corners;
using biyos::stopping::detection_of;
using biyos::stopping::Entry;
using biyos::stopping::error_of;
using biyos::stopping::Errors;
using biyos::stopping::errors_of;
using biyos::stopping::exact;
using biyos::stopping::failure_of;
using biyos::stopping::gap_threshold;
using biyos::stopping::Gaps;
using biyos::stopping::Incumbent;
using biyos::stopping::kComplementarity;
using biyos::stopping::Kind;
using biyos::stopping::kStationarity;
using biyos::stopping::loose_of;
using biyos::stopping::Measures;
using biyos::stopping::measures;
using biyos::stopping::merged;
using biyos::stopping::missed;
using biyos::stopping::Multipliers;
using biyos::stopping::Policy;
using biyos::stopping::product_of;
using biyos::stopping::prove;
using biyos::stopping::pull_of;
using biyos::stopping::Ray;
using biyos::stopping::Record;
using biyos::stopping::refute;
using biyos::stopping::refutes;
using biyos::stopping::Report;
using biyos::stopping::scaled;
using biyos::stopping::scaled_by;
using biyos::stopping::share_of;
using biyos::stopping::stationarity_of;
using biyos::stopping::stationarity_record;
using biyos::stopping::support_of;
using biyos::stopping::supported;
using biyos::stopping::threshold_of;
using biyos::stopping::Tree;
using biyos::stopping::unchecked;
using biyos::stopping::Verdict;
using biyos::test::brick_name;
using biyos::test::Contract;
using biyos::test::failure;
using biyos::test::registered;
using Role = biyos::stopping::StoppingTest;

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kLargest = (std::numeric_limits<Real>::max)();
constexpr std::array<Real, 2> kSenses{1.0, -1.0};
constexpr std::array<Real, 1> kFifty{50.0};
constexpr std::array<Real, 2> kHundred{100.0, -100.0};
constexpr std::array<Real, 2> kLarge{-1e4, 3e4};

constexpr std::array<std::string_view, 6> kNames{"feasibility",
                                                 "stationarity",
                                                 "complementarity",
                                                 "certificate",
                                                 "iterations",
                                                 "deadline"};
constexpr std::array<std::string_view, 14> kBricks{"optgap",
                                                   "nodes",
                                                   "feasibility",
                                                   "stationarity",
                                                   "complementarity",
                                                   "gap_stationarity",
                                                   "gap_complementarity",
                                                   "gap",
                                                   "restoration_stationarity",
                                                   "strong",
                                                   "gap_strong",
                                                   "certificate",
                                                   "iterations",
                                                   "deadline"};

class Scripted final : public Role
{
  public:
    explicit Scripted(const Check &script) : script_(script) {}

    Check check(const Record &) const override { return script_; }

  private:
    const Check &script_;
};

biyos::Factory<Role> scripted(const Check &script)
{
    return [&script](const Lookup &) { return std::make_unique<Scripted>(script); };
}

Check verdict(Kind kind, Verdict verdict, TerminationStatus status)
{
    Check check = unchecked(kind);
    check.verdict = verdict;
    check.status = status;
    return check;
}

Check converging(Verdict outcome)
{
    return verdict(Kind::Convergence, outcome, TerminationStatus::NotSolved);
}

Check limit(Verdict outcome, TerminationStatus status)
{
    return verdict(Kind::Limit, outcome, status);
}

Check detection(Verdict outcome)
{
    return verdict(Kind::Detection, outcome, TerminationStatus::Infeasible);
}

std::unique_ptr<Env> solver_env()
{
    auto env = std::make_unique<Env>();
    biyos::solver::add_bricks(env->registry(), env->pool());
    return env;
}

Record limited(std::span<const Entry> bounds,
               std::span<const Entry> rows,
               std::span<const Entry> complements)
{
    Record record;
    record.bounds = bounds;
    record.rows = rows;
    record.complements = complements;
    return record;
}

Record filled(const Deadline &deadline)
{
    Record record;
    record.bounds = std::span<const Entry>{};
    record.rows = std::span<const Entry>{};
    record.corners = std::span<const Corners>{};
    record.stationarity = 0.0;
    record.complementarity = 0.0;
    record.gap = 0.0;
    record.ray = Ray{.residual = 1.0, .support = 0.0, .extent = 1.0, .magnitude = 1.0};
    record.scales = {.gradient = 1.0,
                     .multipliers = Multipliers{},
                     .objective = 1.0,
                     .restoration = 1.0};
    record.iteration = 0;
    record.deadline = &deadline;
    record.tree = Tree{.incumbent = Incumbent{.objective = 0.0, .claim = Claim::Local},
                       .bound = 0.0,
                       .proven = 0.0,
                       .nodes = 0,
                       .open = 0,
                       .undecided = false};
    return record;
}

void expect_same(const Check &check, const Check &measured)
{
    EXPECT_EQ(check.verdict, measured.verdict);
    EXPECT_EQ(check.kind, measured.kind);
    EXPECT_EQ(std::bit_cast<std::uint64_t>(check.value),
              std::bit_cast<std::uint64_t>(measured.value));
    EXPECT_EQ(std::bit_cast<std::uint64_t>(check.scale),
              std::bit_cast<std::uint64_t>(measured.scale));
    EXPECT_EQ(std::bit_cast<std::uint64_t>(check.threshold),
              std::bit_cast<std::uint64_t>(measured.threshold));
}

Real scale_of(Real floor, Multipliers multipliers)
{
    return scaled_by(0.0, floor, multipliers, {.absolute = 1e-3, .relative = 1e-6}).scale;
}

class StoppingTest : public Contract<Role, solver_env>
{
  protected:
    FakeClock clock_;
    Interrupt interrupt_;
    Deadline deadline_{Lookup(env_->options()), clock_, interrupt_};
};

class PolicyTest : public testing::Test
{
  protected:
    PolicyTest()
    {
        for (std::size_t i = 0; i < kNames.size(); ++i)
        {
            env_.registry().add<Role>(kNames[i], {}, scripted(script_[i]));
        }
        held();
    }

    void held()
    {
        script_[0] = converging(Verdict::Passed);
        script_[1] = converging(Verdict::Passed);
        script_[2] = converging(Verdict::Passed);
        script_[3] = unchecked(Kind::Detection);
        script_[4] = limit(Verdict::Failed, TerminationStatus::NotSolved);
        script_[5] = limit(Verdict::Failed, TerminationStatus::NotSolved);
    }

    Report decided(Stopping preset = Stopping::Kkt)
    {
        Policy policy(env_.registry(), Lookup(options_), preset);
        TimingTree tree;
        return policy.decide(Record{}, Timing{env_.stream(), tree});
    }

    Claim proved(Real objective, Real bound, Real sense)
    {
        Report report = decided();
        prove(report, objective, bound, sense, Tolerances(Lookup(options_)));
        const bool global = report.claim == Claim::Global;
        const TerminationStatus expected =
            global ? TerminationStatus::Optimal : TerminationStatus::LocallySolved;
        EXPECT_EQ(report.status, expected);
        return report.claim;
    }

    Env env_;
    Options options_{env_};
    std::array<Check, kNames.size()> script_{};
};

}

TEST_F(PolicyTest, AllHeld)
{
    const Report report = decided();
    EXPECT_EQ(report.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(report.claim, Claim::Local);
}

TEST_F(PolicyTest, Proved)
{
    for (const Real sense : kSenses)
    {
        SCOPED_TRACE(sense);
        EXPECT_EQ(proved(100.0, 100.0, sense), Claim::Global);
        EXPECT_EQ(proved(100.0, 100.0 - sense * 0.999e-6, sense), Claim::Global);
        EXPECT_EQ(proved(100.0, 100.0 - sense * 1.001e-6, sense), Claim::Local);
        EXPECT_EQ(proved(100.0, 100.0 - sense * 1e6, sense), Claim::Local);
    }
}

TEST_F(PolicyTest, ProvedBeyond)
{
    for (const Real sense : kSenses)
    {
        for (const Real excess : {0.999e-6, 1.001e-6, 1.0, 1e6})
        {
            SCOPED_TRACE(testing::Message() << sense << " " << excess);
            EXPECT_EQ(proved(100.0, 100.0 + sense * excess, sense), Claim::Global);
        }
    }
}

TEST_F(PolicyTest, ProvedUnbounded)
{
    options_.set_double(Option::GapRel, kInfinity);
    options_.set_double(Option::GapAbs, kInfinity);
    for (const Real sense : kSenses)
    {
        for (const Real bound : {-kInfinity, kInfinity, std::nan("")})
        {
            SCOPED_TRACE(testing::Message() << sense << " " << bound);
            EXPECT_EQ(proved(100.0, bound, sense), Claim::Local);
            EXPECT_EQ(proved(bound, 100.0, sense), Claim::Local);
            EXPECT_EQ(proved(bound, bound, sense), Claim::Local);
        }
    }
}

TEST_F(PolicyTest, ProvedExtreme)
{
    for (const Real sense : kSenses)
    {
        SCOPED_TRACE(sense);
        EXPECT_EQ(proved(-sense * kLargest, sense * kLargest, sense), Claim::Global);
        EXPECT_EQ(proved(sense * kLargest, -sense * kLargest, sense), Claim::Local);
    }
}

TEST_F(PolicyTest, ProvedTolerance)
{
    options_.set_double(Option::GapRel, 1e-4);
    EXPECT_EQ(proved(100.0, 100.0 - 5e-3, 1.0), Claim::Global);
    EXPECT_EQ(proved(100.0, 100.0 + 5e-3, -1.0), Claim::Global);
}

TEST_F(PolicyTest, ProvedUnconverged)
{
    const Tolerances tolerances{Lookup(options_)};
    script_[0] = converging(Verdict::Failed);
    Report report = decided();
    for (const Real bound : {100.0, 101.0})
    {
        prove(report, 100.0, bound, 1.0, tolerances);
        EXPECT_EQ(report.status, TerminationStatus::NotSolved);
        EXPECT_EQ(report.claim, Claim::None);
    }
}

TEST_F(PolicyTest, Refuted)
{
    const Tolerances tolerances{Lookup(options_)};
    script_[0] = converging(Verdict::Failed);
    script_[4] = limit(Verdict::Passed, TerminationStatus::IterationLimit);
    Report report = decided();
    refute(report, 2.0, tolerances);
    EXPECT_EQ(report.status, TerminationStatus::Infeasible);
    EXPECT_EQ(report.claim, Claim::Global);
    const Check &certificate = check_of(report, "certificate");
    EXPECT_EQ(certificate.verdict, Verdict::Passed);
    EXPECT_EQ(certificate.kind, Kind::Detection);
    EXPECT_EQ(certificate.value, 0.0);
    for (const Real support : {0.0, -1.0, kInfinity, std::nan("")})
    {
        SCOPED_TRACE(support);
        Report open = decided();
        refute(open, support, tolerances);
        EXPECT_EQ(open.status, TerminationStatus::IterationLimit);
        EXPECT_EQ(open.claim, Claim::None);
        EXPECT_EQ(check_of(open, "certificate").verdict, Verdict::Skipped);
    }
    Report bare;
    refute(bare, 2.0, tolerances);
    EXPECT_EQ(bare.status, TerminationStatus::NotSolved);
    EXPECT_EQ(bare.claim, Claim::None);
}

TEST_F(PolicyTest, Confirmed)
{
    script_[3] = detection(Verdict::Passed);
    Report solved = decided();
    refute(solved);
    EXPECT_EQ(solved.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(solved.claim, Claim::Local);
    script_[1] = converging(Verdict::Failed);
    Report report = decided();
    refute(report);
    EXPECT_EQ(report.status, TerminationStatus::Infeasible);
    EXPECT_EQ(report.claim, Claim::Global);
    script_[3] = detection(Verdict::Failed);
    Report open = decided();
    refute(open);
    EXPECT_EQ(open.status, TerminationStatus::NotSolved);
    EXPECT_EQ(open.claim, Claim::None);
    Report bare;
    refute(bare);
    EXPECT_EQ(bare.status, TerminationStatus::NotSolved);
    EXPECT_EQ(bare.claim, Claim::None);
}

TEST_F(PolicyTest, OneFailed)
{
    for (std::size_t i = 0; i < 3; ++i)
    {
        held();
        script_[i] = converging(Verdict::Failed);
        const Report report = decided();
        EXPECT_EQ(report.status, TerminationStatus::NotSolved);
        EXPECT_EQ(report.claim, Claim::None);
    }
}

TEST_F(PolicyTest, Unchecked)
{
    for (std::size_t i = 0; i < 3; ++i)
    {
        held();
        script_[i] = unchecked(Kind::Convergence);
        const Report report = decided();
        EXPECT_EQ(report.status, TerminationStatus::NotSolved);
        EXPECT_EQ(report.claim, Claim::None);
        EXPECT_EQ(report.checks[i].verdict, Verdict::Skipped);
    }
}

TEST_F(PolicyTest, LimitHeld)
{
    script_[4] = limit(Verdict::Passed, TerminationStatus::IterationLimit);
    script_[5] = limit(Verdict::Passed, TerminationStatus::TimeLimit);
    const Report report = decided();
    EXPECT_EQ(report.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(report.claim, Claim::Local);
}

TEST_F(PolicyTest, LimitAlone)
{
    script_[1] = converging(Verdict::Failed);
    script_[5] = limit(Verdict::Passed, TerminationStatus::UserStop);
    Report report = decided();
    EXPECT_EQ(report.status, TerminationStatus::UserStop);
    EXPECT_EQ(report.claim, Claim::None);
    script_[4] = limit(Verdict::Passed, TerminationStatus::IterationLimit);
    report = decided();
    EXPECT_EQ(report.status, TerminationStatus::IterationLimit);
    EXPECT_EQ(report.claim, Claim::None);
}

TEST_F(PolicyTest, UncheckedLimit)
{
    script_[1] = converging(Verdict::Failed);
    script_[4] = unchecked(Kind::Limit);
    script_[4].status = TerminationStatus::IterationLimit;
    script_[5] = limit(Verdict::Failed, TerminationStatus::TimeLimit);
    const Report report = decided();
    EXPECT_EQ(report.status, TerminationStatus::NotSolved);
    EXPECT_EQ(report.claim, Claim::None);
}

TEST_F(PolicyTest, NoConvergence)
{
    for (std::size_t i = 0; i < 3; ++i)
    {
        script_[i] = limit(Verdict::Failed, TerminationStatus::NotSolved);
    }
    const Report report = decided();
    EXPECT_EQ(report.status, TerminationStatus::NotSolved);
    EXPECT_EQ(report.claim, Claim::None);
}

TEST_F(PolicyTest, Names)
{
    for (const Stopping preset : {Stopping::Auto, Stopping::Kkt})
    {
        const Report report = decided(preset);
        ASSERT_EQ(report.checks.size(), kNames.size());
        for (std::size_t i = 0; i < kNames.size(); ++i)
        {
            EXPECT_EQ(report.checks[i].name, kNames[i]);
        }
    }
}

TEST_F(PolicyTest, Repeated)
{
    Policy policy(env_.registry(), Lookup(options_), Stopping::Kkt);
    TimingTree tree;
    const Timing timing{env_.stream(), tree};
    const Report *first = &policy.decide(Record{}, timing);
    EXPECT_EQ(first->status, TerminationStatus::LocallySolved);
    script_[0] = converging(Verdict::Failed);
    const Report *second = &policy.decide(Record{}, timing);
    EXPECT_EQ(first, second);
    EXPECT_EQ(second->status, TerminationStatus::NotSolved);
    EXPECT_EQ(second->checks[0].name, kNames[0]);
}

TEST_F(PolicyTest, Lookup)
{
    const Report report = decided();
    EXPECT_EQ(&check_of(report, kStationarity), &report.checks[1]);
    EXPECT_EQ(&check_of(report, kComplementarity), &report.checks[2]);
    EXPECT_EQ(failure([&] { check_of(report, "gap"); }), "internal error: stopping: no gap test");
}

TEST_F(PolicyTest, Failure)
{
    script_[4] = limit(Verdict::Passed, TerminationStatus::IterationLimit);
    EXPECT_EQ(failure_of(decided()), nullptr);
    script_[2] = unchecked(Kind::Convergence);
    Report report = decided();
    EXPECT_EQ(failure_of(report), &report.checks[2]);
    script_[1] = converging(Verdict::Failed);
    report = decided();
    EXPECT_EQ(failure_of(report), &report.checks[1]);
}

TEST_F(PolicyTest, MergedLimit)
{
    script_[1] = converging(Verdict::Failed);
    script_[4] = limit(Verdict::Passed, TerminationStatus::IterationLimit);
    const Report engine = decided();
    script_[4] = unchecked(Kind::Limit);
    script_[5] = unchecked(Kind::Limit);
    const Report report = merged(decided(), engine);
    EXPECT_EQ(report.status, TerminationStatus::IterationLimit);
    EXPECT_EQ(report.claim, Claim::None);
    EXPECT_EQ(report.checks[4].verdict, Verdict::Passed);
    EXPECT_EQ(report.checks[4].name, kNames[4]);
}

TEST_F(PolicyTest, MergedVerdict)
{
    script_[1] = converging(Verdict::Failed);
    script_[5] = limit(Verdict::Passed, TerminationStatus::TimeLimit);
    const Report engine = decided();
    held();
    const Report report = merged(decided(), engine);
    EXPECT_EQ(report.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(report.claim, Claim::Local);
    EXPECT_EQ(report.checks[5].verdict, Verdict::Passed);
}

TEST_F(PolicyTest, MergedRejected)
{
    const Report engine = decided();
    script_[0] = converging(Verdict::Failed);
    const Report report = merged(decided(), engine);
    EXPECT_EQ(engine.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(report.status, TerminationStatus::NotSolved);
    EXPECT_EQ(report.claim, Claim::None);
}

TEST_F(PolicyTest, MergedTrouble)
{
    Report engine = decided();
    engine.status = TerminationStatus::NumericalTrouble;
    engine.claim = Claim::None;
    EXPECT_EQ(merged(decided(), engine).status, TerminationStatus::LocallySolved);
    script_[2] = converging(Verdict::Failed);
    const Report report = merged(decided(), engine);
    EXPECT_EQ(report.status, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(report.claim, Claim::None);
}

TEST_F(PolicyTest, MergedInfeasible)
{
    Report engine = decided();
    engine.status = TerminationStatus::LocallyInfeasible;
    engine.claim = Claim::Local;
    script_[0] = converging(Verdict::Failed);
    const Report report = merged(decided(), engine);
    EXPECT_EQ(report.status, TerminationStatus::LocallyInfeasible);
    EXPECT_EQ(report.claim, Claim::Local);
    script_[0] = converging(Verdict::Passed);
    script_[1] = converging(Verdict::Failed);
    const Report feasible = merged(decided(), engine);
    EXPECT_EQ(feasible.status, TerminationStatus::NotSolved);
    EXPECT_EQ(feasible.claim, Claim::None);
}

TEST_F(PolicyTest, Saddle)
{
    Report engine = decided();
    engine.saddle = true;
    script_[4] = limit(Verdict::Passed, TerminationStatus::IterationLimit);
    const Report last = decided();
    held();
    const Report open = merged(decided(), engine);
    EXPECT_TRUE(open.saddle);
    EXPECT_EQ(open.status, TerminationStatus::NotSolved);
    EXPECT_EQ(open.claim, Claim::None);
    adopt_limits(engine, last);
    EXPECT_EQ(engine.status, TerminationStatus::IterationLimit);
    EXPECT_EQ(engine.claim, Claim::None);
    EXPECT_EQ(merged(decided(), engine).status, TerminationStatus::IterationLimit);
    Report solved = decided();
    adopt_limits(solved, last);
    EXPECT_EQ(solved.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(solved.claim, Claim::Local);
}

TEST_F(PolicyTest, Detected)
{
    script_[1] = converging(Verdict::Failed);
    script_[3] = detection(Verdict::Passed);
    const Report report = decided();
    EXPECT_EQ(report.status, TerminationStatus::Infeasible);
    EXPECT_EQ(report.claim, Claim::Local);
    EXPECT_EQ(detection_of(report), &report.checks[3]);
    script_[3] = detection(Verdict::Failed);
    const Report failed = decided();
    EXPECT_EQ(failed.status, TerminationStatus::NotSolved);
    EXPECT_EQ(detection_of(failed), nullptr);
}

TEST_F(PolicyTest, DetectedLimit)
{
    script_[1] = converging(Verdict::Failed);
    script_[3] = detection(Verdict::Passed);
    script_[4] = limit(Verdict::Passed, TerminationStatus::IterationLimit);
    const Report report = decided();
    EXPECT_EQ(report.status, TerminationStatus::Infeasible);
    EXPECT_EQ(report.claim, Claim::Local);
}

TEST_F(PolicyTest, DetectedSolved)
{
    script_[3] = detection(Verdict::Passed);
    const Report report = decided();
    EXPECT_EQ(report.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(report.claim, Claim::Local);
}

TEST_F(PolicyTest, MergedDetection)
{
    script_[1] = converging(Verdict::Failed);
    script_[3] = detection(Verdict::Passed);
    const Report engine = decided();
    script_[3] = unchecked(Kind::Detection);
    const Report report = merged(decided(), engine);
    EXPECT_EQ(report.status, TerminationStatus::Infeasible);
    EXPECT_EQ(report.claim, Claim::Local);
    EXPECT_EQ(report.checks[3].verdict, Verdict::Passed);
    EXPECT_EQ(report.checks[3].name, kNames[3]);
    Report settled = engine;
    refute(settled);
    EXPECT_EQ(merged(decided(), settled).claim, Claim::Global);
    held();
    const Report solved = merged(decided(), settled);
    EXPECT_EQ(solved.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(solved.claim, Claim::Local);
}

TEST(RoleTest, Unselectable)
{
    EXPECT_FALSE(selectable<Role>);
}

TEST(VerdictTest, Threshold)
{
    const Band band{.absolute = 1e-3, .relative = 1e-6};
    const Check small = scaled(5e-7, 1.0, band);
    EXPECT_EQ(small.verdict, Verdict::Passed);
    EXPECT_EQ(small.kind, Kind::Convergence);
    EXPECT_EQ(small.threshold, 1e-6);
    EXPECT_EQ(small.value, 5e-7);
    EXPECT_EQ(small.scale, 1.0);
    EXPECT_EQ(small.absolute, 1e-3);
    EXPECT_EQ(small.relative, 1e-6);
    EXPECT_EQ(scaled(2e-6, 1.0, band).verdict, Verdict::Failed);
    EXPECT_EQ(scaled(1e-6, 1.0, band).verdict, Verdict::Passed);
    const Check capped = scaled(2e-3, 1e6, band);
    EXPECT_EQ(capped.threshold, 1e-3);
    EXPECT_EQ(capped.verdict, Verdict::Failed);
    EXPECT_EQ(scaled(1e-3, 1e6, band).verdict, Verdict::Passed);
}

TEST(VerdictTest, NanFails)
{
    const Band band{.absolute = 1e-3, .relative = 1e-6};
    const Real nan = std::nan("");
    EXPECT_EQ(scaled(nan, 1.0, band).verdict, Verdict::Failed);
    EXPECT_EQ(scaled(0.0, nan, band).verdict, Verdict::Failed);
}

TEST(VerdictTest, Negative)
{
    const Band band{.absolute = 1e-3, .relative = 1e-6};
    EXPECT_EQ(scaled(-5.0, 1.0, band).verdict, Verdict::Failed);
    EXPECT_EQ(scaled(-kInfinity, 1.0, band).verdict, Verdict::Failed);
    EXPECT_EQ(scaled(-0.0, 1.0, band).verdict, Verdict::Passed);
}

TEST(VerdictTest, NoRelative)
{
    const Band band{.absolute = 1e-3, .relative = 0.0};
    const Check check = scaled(0.0, kInfinity, band);
    EXPECT_EQ(check.threshold, 0.0);
    EXPECT_EQ(check.verdict, Verdict::Passed);
    EXPECT_EQ(scaled(1e-9, 1.0, band).verdict, Verdict::Failed);
}

TEST(VerdictTest, Exact)
{
    EXPECT_FALSE(exact({.absolute = 1e-3, .relative = 1e-6}));
    EXPECT_TRUE(exact({.absolute = 0.0, .relative = 1e-6}));
    EXPECT_TRUE(exact({.absolute = 1e-3, .relative = 0.0}));
    EXPECT_TRUE(exact({.absolute = 0.0, .relative = 0.0}));
}

TEST(VerdictTest, Multipliers)
{
    EXPECT_EQ(scale_of(1.0, {}), 1.0);
    EXPECT_EQ(scale_of(1.0, {.rows = kFifty, .bounds = {}}), 1.0);
    EXPECT_EQ(scale_of(1.0, {.rows = {}, .bounds = kHundred}), 1.0);
    EXPECT_EQ(scale_of(1.0, {.rows = kLarge, .bounds = {}}), 200.0);
    EXPECT_EQ(scale_of(1.0, {.rows = kLarge, .bounds = kHundred}), 100.5);
    EXPECT_EQ(scale_of(1.0, {.rows = kHundred, .bounds = kLarge}), 100.5);
}

TEST(VerdictTest, Stationarity)
{
    Env env;
    const Tolerances tolerances{Lookup(Options(env))};
    const Record record = stationarity_record(2e-3, 4.0, kLarge);
    EXPECT_EQ(record.stationarity, 2e-3);
    EXPECT_EQ(record.scales.gradient, 4.0);
    ASSERT_TRUE(record.scales.multipliers);
    EXPECT_EQ(record.scales.multipliers->rows.data(), kLarge.data());
    EXPECT_TRUE(record.scales.multipliers->bounds.empty());
    EXPECT_EQ(stationarity_of(record, tolerances).scale, 200.0);
    EXPECT_EQ(stationarity_of(stationarity_record(2e-3, 4.0, {}), tolerances).scale, 4.0);
}

TEST(VerdictTest, Undefined)
{
    const std::unique_ptr<Env> env = solver_env();
    const Options options(*env);
    const Tolerances tolerances{Lookup(options)};
    Record record = stationarity_record(0.0, 1.0, {});
    record.scales.objective = -5.0;
    EXPECT_EQ(stationarity_of(record, tolerances).verdict, Verdict::Passed);
    for (const Real objective : {kInfinity, -kInfinity, std::nan("")})
    {
        SCOPED_TRACE(objective);
        record.scales.objective = objective;
        EXPECT_EQ(stationarity_of(record, tolerances).verdict, Verdict::Failed);
    }
}

TEST(VerdictTest, Floor)
{
    EXPECT_EQ(scale_of(7.0, {}), 7.0);
    EXPECT_EQ(scale_of(0.5, {}), 1.0);
    EXPECT_EQ(scale_of(150.0, {.rows = kLarge, .bounds = {}}), 200.0);
    EXPECT_EQ(scale_of(300.0, {.rows = kLarge, .bounds = {}}), 300.0);
}

TEST(VerdictTest, Nonfinite)
{
    const std::array<Real, 2> nan{1.0, std::nan("")};
    const std::array<Real, 1> infinite{-kInfinity};
    const Band band{.absolute = 1e-3, .relative = 0.0};
    for (const Multipliers multipliers : {Multipliers{.rows = nan, .bounds = {}},
                                          Multipliers{.rows = {}, .bounds = nan},
                                          Multipliers{.rows = infinite, .bounds = kHundred},
                                          Multipliers{.rows = kHundred, .bounds = infinite}})
    {
        const Check check = scaled_by(0.0, 1.0, multipliers, band);
        EXPECT_EQ(check.verdict, Verdict::Failed);
        EXPECT_FALSE(std::isfinite(check.scale));
        EXPECT_EQ(check.value, 0.0);
    }
}

TEST(VerdictTest, Unchecked)
{
    for (const Kind kind : {Kind::Convergence, Kind::Limit})
    {
        const Check check = unchecked(kind);
        EXPECT_EQ(check.kind, kind);
        EXPECT_EQ(check.verdict, Verdict::Skipped);
        EXPECT_EQ(check.status, TerminationStatus::NotSolved);
        EXPECT_TRUE(std::isnan(check.value));
        EXPECT_TRUE(std::isnan(check.threshold));
    }
}

TEST(VerdictTest, Measures)
{
    const std::unique_ptr<Env> env = solver_env();
    Options options(*env);
    options.set_double(Option::ComplRel, 1e-4);
    const Lookup lookup(options);
    const FakeClock clock;
    const Interrupt interrupt;
    const Deadline deadline(lookup, clock, interrupt);
    const std::array<Entry, 2> bounds{{{.value = -2e-6, .lower = 0.0, .upper = 1.0, .own = {}},
                                       {.value = 3.0, .lower = 0.0, .upper = 2.5, .own = {}}}};
    const std::array<Entry, 1> rows{{{.value = 1.0, .lower = 1.0, .upper = 1.0, .own = {}}}};
    Record record = filled(deadline);
    record.bounds = bounds;
    record.rows = rows;
    record.stationarity = 0.25;
    record.complementarity = 3e-3;
    record.scales = {.gradient = 40.0,
                     .multipliers = Multipliers{.rows = kLarge, .bounds = kHundred},
                     .objective = 1.0,
                     .restoration = std::nullopt};
    const Measures measured = measures(record, Tolerances(lookup), Stopping::Kkt);
    const Measures unfilled = measures(Record{}, Tolerances(lookup), Stopping::Kkt);
    const std::array<std::pair<std::string_view, const Check *>, 3> pairs{
        {{kNames[0], &measured.feasibility},
         {kNames[1], &measured.stationarity},
         {kNames[2], &measured.complementarity}}};
    for (const auto &[name, check] : pairs)
    {
        SCOPED_TRACE(name);
        const std::unique_ptr<Role> brick = env->registry().make<Role>(name, lookup);
        expect_same(brick->check(record), *check);
        EXPECT_EQ(brick->check(Record{}).verdict, Verdict::Skipped);
    }
    EXPECT_EQ(measured.feasibility.value, 0.5);
    EXPECT_EQ(measured.stationarity.scale, 100.5);
    EXPECT_EQ(measured.complementarity.relative, 1e-4);
    EXPECT_EQ(measured.barrier, measured.complementarity.threshold);
    EXPECT_EQ(unfilled.feasibility.verdict, Verdict::Skipped);
    EXPECT_EQ(unfilled.stationarity.verdict, Verdict::Skipped);
    EXPECT_EQ(unfilled.complementarity.verdict, Verdict::Skipped);
}

TEST(VerdictTest, Charge)
{
    const std::unique_ptr<Env> env = solver_env();
    const Lookup lookup(env->options());
    const FakeClock clock;
    const Interrupt interrupt;
    const Deadline deadline(lookup, clock, interrupt);
    const std::unique_ptr<Role> kkt = env->registry().make<Role>(kComplementarity, lookup);
    const std::unique_ptr<Role> gap = env->registry().make<Role>("gap_complementarity", lookup);
    Record record = filled(deadline);
    record.complementarity = 1e-12;
    record.charge = 1.0;
    EXPECT_EQ(kkt->check(record).verdict, Verdict::Failed);
    EXPECT_EQ(kkt->check(record).value, 1.0);
    EXPECT_EQ(gap->check(record).verdict, Verdict::Failed);
    const Measures measured = measures(record, Tolerances(lookup), Stopping::Kkt);
    EXPECT_EQ(measured.complementarity.verdict, Verdict::Passed);
    EXPECT_EQ(measured.complementarity.value, 1e-12);
    record.charge = std::numeric_limits<Real>::quiet_NaN();
    EXPECT_EQ(kkt->check(record).verdict, Verdict::Failed);
    record.charge = std::nullopt;
    EXPECT_EQ(kkt->check(record).verdict, Verdict::Passed);
    EXPECT_EQ(gap->check(record).verdict, Verdict::Passed);
}

TEST(VerdictTest, Error)
{
    const Real nan = std::numeric_limits<Real>::quiet_NaN();
    Measures measured{.feasibility = scaled(0.5, 2.0, {}),
                      .stationarity = scaled(3.0, 4.0, {}),
                      .complementarity = scaled(0.1, 1.0, {}),
                      .barrier = 0.0};
    EXPECT_EQ(errors_of(measured), (Errors{0.25, 0.75, 0.1}));
    EXPECT_EQ(error_of(measured), 0.75);
    measured.stationarity = unchecked(Kind::Convergence);
    EXPECT_EQ(errors_of(measured), (Errors{0.25, 0.0, 0.1}));
    EXPECT_EQ(error_of(measured), 0.25);
    measured.feasibility.value = -1.0;
    EXPECT_EQ(error_of(measured), 0.1);
    measured.complementarity = unchecked(Kind::Convergence);
    EXPECT_EQ(error_of(measured), 0.0);
    measured.stationarity = scaled(nan, 1.0, {});
    EXPECT_TRUE(std::isnan(error_of(measured)));
    measured.complementarity = scaled(9.0, 1.0, {});
    EXPECT_TRUE(std::isnan(error_of(measured)));
    measured.feasibility = scaled(nan, 1.0, {});
    measured.stationarity = scaled(9.0, 1.0, {});
    EXPECT_TRUE(std::isnan(error_of(measured)));
}

TEST(SlacknessTest, Lower)
{
    const Entry entry{.value = 1.5, .lower = 1.0, .upper = kInfinity, .own = {}};
    EXPECT_EQ(product_of(entry, 2.0), 1.0);
}

TEST(SlacknessTest, Upper)
{
    const Entry entry{.value = 0.5, .lower = -kInfinity, .upper = 1.0, .own = {}};
    EXPECT_EQ(product_of(entry, -2.0), 1.0);
}

TEST(SlacknessTest, Outside)
{
    const Entry entry{.value = 3.0, .lower = 0.0, .upper = 2.0, .own = {}};
    EXPECT_EQ(product_of(entry, -2.0), 2.0);
    EXPECT_EQ(product_of({.value = -1.0, .lower = 0.0, .upper = 2.0, .own = {}}, 2.0), 2.0);
}

TEST(SlacknessTest, Missed)
{
    const Entry crossed{.value = 3.0, .lower = 0.0, .upper = 2.0, .own = {}};
    EXPECT_TRUE(missed(crossed, -2.0));
    EXPECT_FALSE(missed(crossed, 2.0));
    EXPECT_FALSE(missed(crossed, 0.0));
    const Entry pinned{.value = 3.0, .lower = 2.0, .upper = 2.0, .own = {}};
    EXPECT_TRUE(missed(pinned, 2.0));
    EXPECT_TRUE(missed(pinned, -2.0));
    EXPECT_FALSE(missed(pinned, 0.0));
    const Entry open{.value = -1.0, .lower = 0.0, .upper = kInfinity, .own = {}};
    EXPECT_TRUE(missed(open, 2.0));
    EXPECT_FALSE(missed(open, -2.0));
}

TEST(SlacknessTest, Added)
{
    const Entry inside{.value = 1.0, .lower = 0.0, .upper = 4.0, .own = {}};
    const Entry crossed{.value = 6.0, .lower = 0.0, .upper = 4.0, .own = {}};
    const Entry pinned{.value = 3.0, .lower = 2.0, .upper = 2.0, .own = {}};
    Gaps gaps;
    add(gaps, inside, 2.0);
    add(gaps, inside, -2.0);
    add(gaps, crossed, -2.0);
    add(gaps, crossed, -3.0);
    add(gaps, pinned, 50.0);
    EXPECT_EQ(gaps.inside.total, 2.0 + 6.0);
    EXPECT_EQ(gaps.inside.largest, 6.0);
    EXPECT_EQ(gaps.missed.total, 4.0 + 6.0 + 50.0);
    EXPECT_EQ(gaps.missed.largest, 6.0);
}

TEST(SlacknessTest, Absorbed)
{
    Env env;
    const Tolerances tolerances{Lookup(Options(env))};
    Record record;
    record.complementarity = 0.25;
    record.scales = {.gradient = 1.0,
                     .multipliers = Multipliers{},
                     .objective = -100.0,
                     .restoration = std::nullopt};
    const Real threshold = gap_threshold(record, tolerances);
    EXPECT_EQ(threshold, threshold_of(100.0, tolerances.gap()));
    record.missed = {.largest = 0.5, .total = threshold};
    EXPECT_EQ(complementarity_of(record, tolerances).value, 0.25);
    record.missed.total = 2.0 * threshold;
    EXPECT_EQ(complementarity_of(record, tolerances).value, 0.5);
    record.complementarity = 0.75;
    EXPECT_EQ(complementarity_of(record, tolerances).value, 0.75);
}

TEST(SlacknessTest, WrongSign)
{
    const Entry entry{.value = 1.0, .lower = 0.0, .upper = kInfinity, .own = {}};
    EXPECT_EQ(product_of(entry, -2.0), 2.0);
    EXPECT_EQ(product_of(entry, 0.0), 0.0);
}

TEST(SlacknessTest, Binds)
{
    const Entry open{.value = 1.0, .lower = 0.0, .upper = kInfinity, .own = {}};
    EXPECT_TRUE(binds(open, 2.0));
    EXPECT_FALSE(binds(open, -2.0));
    EXPECT_FALSE(binds(open, 0.0));
    const Entry below{.value = -1.0, .lower = -kInfinity, .upper = 0.0, .own = {}};
    EXPECT_TRUE(binds(below, -2.0));
    EXPECT_FALSE(binds(below, 2.0));
    EXPECT_FALSE(binds(below, 0.0));
    EXPECT_FALSE(binds(open, std::numeric_limits<Real>::quiet_NaN()));
}

TEST(SlacknessTest, Supported)
{
    const Entry open{.value = 0.0, .lower = 0.0, .upper = kInfinity, .own = {}};
    const Entry below{.value = 0.0, .lower = -kInfinity, .upper = 0.0, .own = {}};
    const Entry both{.value = 0.0, .lower = 0.0, .upper = 1.0, .own = {}};
    const Entry free{.value = 0.0, .lower = -kInfinity, .upper = kInfinity, .own = {}};
    const std::array entries{open, open, below, below, both, both, free, free};
    const std::array multipliers{2.0, -2.0, 3.0, -3.0, 4.0, -4.0, 5.0, -5.0};
    std::array<Real, 8> out{};
    supported(entries, multipliers, out);
    const std::array expected{2.0, 0.0, 0.0, -3.0, 4.0, -4.0, 0.0, 0.0};
    EXPECT_EQ(out, expected);
}

TEST(SlacknessTest, Nan)
{
    const Real nan = std::numeric_limits<Real>::quiet_NaN();
    const Entry entry{.value = nan, .lower = 0.0, .upper = 1.0, .own = {}};
    EXPECT_TRUE(std::isnan(product_of(entry, 2.0)));
    EXPECT_TRUE(std::isnan(product_of(entry, -2.0)));
    EXPECT_TRUE(std::isnan(product_of({.value = 0.5, .lower = 0.0, .upper = 1.0, .own = {}}, nan)));
}

TEST(SlacknessTest, Infinite)
{
    const Entry entry{.value = kInfinity, .lower = 0.0, .upper = kInfinity, .own = {}};
    EXPECT_EQ(product_of(entry, 2.0), kInfinity);
    EXPECT_EQ(product_of(entry, 0.0), 0.0);
    EXPECT_EQ(product_of({.value = 1.0, .lower = 0.0, .upper = 1.0, .own = {}}, kInfinity),
              kInfinity);
}

TEST(SlacknessTest, Support)
{
    Env env;
    const Tolerances tolerances{Lookup(Options(env))};
    const Band own{.absolute = 1.0, .relative = 0.5};
    const Entry entry{.value = 2.0, .lower = -1.0, .upper = 8.0, .own = own};
    EXPECT_EQ(support_of(entry, 3.0, tolerances), 3.0 * (-3.0 - 1.0));
    EXPECT_EQ(support_of(entry, -3.0, tolerances), -3.0 * (6.0 + 4.0));
    EXPECT_EQ(support_of(entry, 0.0, tolerances), 0.0);
    EXPECT_EQ(support_of(entry, std::numeric_limits<Real>::quiet_NaN(), tolerances), 0.0);
    EXPECT_EQ(support_of(entry, -kInfinity, tolerances), -kInfinity);
    const Entry missed{.value = 2.0, .lower = 5.0, .upper = kInfinity, .own = own};
    EXPECT_EQ(support_of(missed, 3.0, tolerances), 3.0 * (3.0 - 2.5));
    EXPECT_EQ(support_of(missed, -3.0, tolerances), 0.0);
}

TEST(SlacknessTest, Refutes)
{
    Env env;
    const Tolerances tolerances{Lookup(Options(env))};
    EXPECT_TRUE(refutes(2.0, tolerances));
    for (const Real support : {0.0, -1.0, kInfinity, std::nan("")})
    {
        SCOPED_TRACE(support);
        EXPECT_FALSE(refutes(support, tolerances));
    }
}

TEST(SlacknessTest, Loose)
{
    Env env;
    const Tolerances tolerances{Lookup(Options(env))};
    const Band own{.absolute = 1.0, .relative = 0.5};
    const Entry far{.value = 2.0, .lower = -1.0, .upper = 8.0, .own = own};
    EXPECT_EQ(loose_of(far, 3.0, tolerances), 3.0);
    EXPECT_EQ(loose_of(far, -3.0, tolerances), 3.0);
    EXPECT_EQ(loose_of(far, 0.0, tolerances), 0.0);
    const Entry near{.value = -0.75, .lower = -1.0, .upper = kInfinity, .own = own};
    EXPECT_EQ(loose_of(near, 3.0, tolerances), 3.0 * 0.25);
    EXPECT_EQ(loose_of(near, -3.0, tolerances), 3.0);
    const Entry held{.value = -1.0, .lower = -1.0, .upper = 8.0, .own = own};
    EXPECT_EQ(loose_of(held, 3.0, tolerances), 0.0);
    const Entry missed{.value = 2.0, .lower = 5.0, .upper = kInfinity, .own = own};
    EXPECT_EQ(loose_of(missed, 3.0, tolerances), 0.0);
}

TEST(SlacknessTest, Pull)
{
    Env env;
    const Tolerances tolerances{Lookup(Options(env))};
    const Band own{.absolute = 1.0, .relative = 0.5};
    const Entry entry{.value = 2.0, .lower = -1.0, .upper = 8.0, .own = own};
    EXPECT_EQ(pull_of(entry, 3.0, tolerances).distance, 3.0 * -3.0);
    EXPECT_EQ(pull_of(entry, 3.0, tolerances).allowance, 3.0);
    EXPECT_EQ(pull_of(entry, -3.0, tolerances).distance, -3.0 * 6.0);
    EXPECT_EQ(pull_of(entry, -3.0, tolerances).allowance, 3.0 * 4.0);
    const Entry open{.value = 2.0, .lower = 5.0, .upper = kInfinity, .own = own};
    EXPECT_EQ(pull_of(open, -3.0, tolerances).distance, 0.0);
    EXPECT_EQ(pull_of(open, -3.0, tolerances).allowance, 0.0);
}

TEST(SlacknessTest, Share)
{
    Env env;
    const Tolerances tolerances{Lookup(Options(env))};
    const Band own{.absolute = 1.0, .relative = 0.5};
    const Entry below{.value = 2.0, .lower = 5.0, .upper = 8.0, .own = own};
    EXPECT_EQ(share_of(below, tolerances), 3.0 / 2.5);
    const Entry above{.value = 9.0, .lower = 5.0, .upper = 8.0, .own = own};
    EXPECT_EQ(share_of(above, tolerances), 1.0 / 4.0);
    const Entry inside{.value = 6.0, .lower = 5.0, .upper = 8.0, .own = own};
    EXPECT_EQ(share_of(inside, tolerances), 0.0);
    const Entry open{.value = 6.0, .lower = -kInfinity, .upper = kInfinity, .own = own};
    EXPECT_EQ(share_of(open, tolerances), 0.0);
    const Entry undefined{.value = kNan, .lower = 5.0, .upper = 8.0, .own = own};
    EXPECT_TRUE(std::isnan(share_of(undefined, tolerances)));
}

TEST(SlacknessTest, WorstShare)
{
    Env env;
    const Tolerances tolerances{Lookup(Options(env))};
    const Band own{.absolute = 1.0, .relative = 0.0};
    const std::array held{Entry{.value = 0.5, .lower = 0.0, .upper = 1.0, .own = own}};
    for (const Real miss : {2.0, kNan})
    {
        SCOPED_TRACE(miss);
        const std::array missed{Entry{.value = -miss, .lower = 0.0, .upper = 1.0, .own = own}};
        const std::array records{limited(missed, held, held),
                                 limited(held, missed, held),
                                 limited(held, held, missed)};
        for (const Record &record : records)
        {
            const Real share = share_of(record, tolerances);
            EXPECT_EQ(std::isnan(share), std::isnan(miss));
            EXPECT_FALSE(share < miss);
        }
    }
    EXPECT_EQ(share_of(limited(held, held, held), tolerances), 0.0);
}

TEST_P(StoppingTest, Unfilled)
{
    const Check check = made()->check(Record{});
    EXPECT_EQ(check.verdict, Verdict::Skipped);
    EXPECT_EQ(check.status, TerminationStatus::NotSolved);
}

TEST_P(StoppingTest, Filled)
{
    const auto brick = made();
    const Check check = brick->check(filled(deadline_));
    const Verdict expected = check.kind == Kind::Convergence ? Verdict::Passed : Verdict::Failed;
    EXPECT_EQ(check.verdict, expected);
    EXPECT_EQ(check.kind, made()->check(Record{}).kind);
}

TEST_P(StoppingTest, Repeated)
{
    const auto brick = made();
    const Record record = filled(deadline_);
    const Check first = brick->check(record);
    const Check second = brick->check(record);
    EXPECT_EQ(first.verdict, second.verdict);
    EXPECT_EQ(first.status, second.status);
}

INSTANTIATE_TEST_SUITE_P(Bricks,
                         StoppingTest,
                         testing::ValuesIn(registered<Role, solver_env>()),
                         brick_name);

TEST(RegistrationTest, Names)
{
    const std::vector<std::string> names = registered<Role, solver_env>();
    ASSERT_EQ(names.size(), kBricks.size());
    for (std::size_t i = 0; i < kBricks.size(); ++i)
    {
        EXPECT_EQ(names[i], kBricks[i]);
        EXPECT_TRUE(solver_env()->registry().options<Role>(names[i]).empty());
    }
}

TEST(RegistrationTest, Solved)
{
    const std::unique_ptr<Env> env = solver_env();
    const Lookup lookup(env->options());
    const FakeClock clock;
    const Interrupt interrupt;
    const Deadline deadline(lookup, clock, interrupt);
    Policy policy(env->registry(), lookup, Stopping::Kkt);
    TimingTree tree;
    const Report &report = policy.decide(filled(deadline), Timing{env->stream(), tree});
    EXPECT_EQ(report.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(report.claim, Claim::Local);
}

TEST(RegistrationTest, Limited)
{
    const std::unique_ptr<Env> env = solver_env();
    Options options(*env);
    options.set_int(Option::IterationLimit, 0);
    const Lookup lookup(options);
    const FakeClock clock;
    const Interrupt interrupt;
    const Deadline deadline(lookup, clock, interrupt);
    Record record = filled(deadline);
    record.stationarity = 1.0;
    Policy policy(env->registry(), lookup, Stopping::Kkt);
    TimingTree tree;
    const Report &report = policy.decide(record, Timing{env->stream(), tree});
    EXPECT_EQ(report.status, TerminationStatus::IterationLimit);
    EXPECT_EQ(report.claim, Claim::None);
}
