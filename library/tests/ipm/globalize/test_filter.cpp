#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/globalize/filter.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/step/step.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::ipm::Acceptance;
using biyos::ipm::Accepted;
using biyos::ipm::Corrected;
using biyos::ipm::Filter;
using biyos::ipm::Lengths;
using biyos::ipm::Measures;
using biyos::ipm::Noise;
using biyos::ipm::Slope;
using biyos::ipm::Trial;

using Answers = std::vector<Measures>;
using Corrections = std::vector<Corrected>;

constexpr Real kMu = 0.1;
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Lengths kLengths{.primal = 1.0, .dual = 0.75};
constexpr Measures kBroken{.theta = kNan, .objective = kNan, .barrier = kNan};
constexpr Slope kRising{.objective = 1.0, .barrier = 0.0};
constexpr Slope kFalling{.objective = -1.0, .barrier = 0.0};
constexpr Slope kLevel{.objective = 0.0, .barrier = 0.0};
constexpr Corrected kRefused{.measures = kBroken, .lengths = {}};
constexpr Real kSmall = 0x1p-20;
constexpr Measures kNear{.theta = kSmall, .objective = 0.0, .barrier = 0.0};
constexpr Measures kRaised{.theta = 2.0 * kSmall, .objective = 1e-3, .barrier = 0.0};
constexpr Measures kLowered{.theta = 2.0 * kSmall, .objective = -1.0, .barrier = 0.0};
constexpr Noise kNoise{.theta = 1e-6, .phi = 1e-3};
constexpr Measures kNoisy{.theta = 1e-4, .objective = 1.0, .barrier = 0.0, .noise = kNoise};
constexpr Slope kTilted{.objective = 1e-6, .barrier = 0.0};
constexpr Noise kWide{.theta = 1.0, .phi = 1e-7};
constexpr Noise kSharp{.theta = 0.5, .phi = 1e-7};
constexpr Measures kFlat{.theta = 1.0, .objective = 1.0, .barrier = 0.0, .noise = kWide};
constexpr Real kScale = 1e-6;
constexpr Measures kBand{.theta = 3.0, .objective = 1.0, .barrier = 0.0, .noise = kWide};
constexpr Real kUnit = 1e6;
constexpr Real kNarrow = 1e4;
constexpr Slope kGentle{.objective = -1e-3, .barrier = 0.0};
constexpr Measures kInside{.theta = 1.0, .objective = 0.0, .barrier = 0.0};
constexpr Measures kDrift{.theta = 9.0, .objective = -8.5e-7, .barrier = 0.0};
constexpr Measures kFled{.theta = 200.0, .objective = -8.5e-7, .barrier = 0.0};
constexpr Measures kHalf{.theta = 0.5, .objective = 0.0, .barrier = 0.0};
constexpr Measures kBrink{.theta = 1.0, .objective = -8.5e-7, .barrier = 0.0};
constexpr Measures kSlight{.theta = 1.25, .objective = -8.5e-7, .barrier = 0.0};
constexpr Measures kLevied{.theta = 9.0, .objective = -8.5e-7, .barrier = 1e-6};
constexpr Measures kCreep{.theta = 9.0, .objective = -8.5e-11, .barrier = 0.0};
constexpr Noise kBlur{.theta = 1e-6, .phi = 0.0};
constexpr Measures kHazy{.theta = 1.0, .objective = 0.0, .barrier = 0.0, .noise = kBlur};
constexpr Measures kNudged{.theta = 1.0 + 5e-7, .objective = -1e-9, .barrier = 0.0, .noise = kBlur};
constexpr Measures kMurky{.theta = 1.0, .objective = 0.0, .barrier = 0.0, .noise = kNoise};
constexpr Measures kSunk{.theta = 9.0, .objective = -1e-4, .barrier = 0.0, .noise = kNoise};
constexpr Measures kFar{.theta = 1e6, .objective = 1.0, .barrier = 0.0};
constexpr Measures kCentred{.theta = 2e6, .objective = 1.0, .barrier = -10.0};
constexpr Measures kCloser{.theta = 5e5, .objective = 1.0, .barrier = 0.0};
constexpr Measures kBought{.theta = 2e6, .objective = 0.5, .barrier = 0.0};
constexpr Measures kLifted{.theta = 2.0, .objective = 0.0, .barrier = -10.0};
constexpr Noise kFuzz{.theta = 0.0, .phi = 1e-3};
constexpr Measures kFuzzy{.theta = 1e6, .objective = 1.0, .barrier = 0.0, .noise = kFuzz};
constexpr Measures kShaded{.theta = 2e6, .objective = 1.0 - 1e-4, .barrier = -10.0, .noise = kFuzz};
constexpr Slope kSteep{.objective = -1e6, .barrier = 0.0};
constexpr Slope kClimb{.theta = 1e-5, .objective = -1e-3, .barrier = 0.0};
constexpr Slope kFaint{.theta = 5e-7, .objective = -1e-3, .barrier = 0.0};
constexpr Slope kMounting{.theta = 4.0, .objective = -1e-3, .barrier = 0.0};
constexpr Slope kLevelClimb{.theta = 3.0, .objective = 0.0, .barrier = 0.0};
constexpr Real kSwerve = 1.5e-6;
constexpr Measures kBumped{.theta = 1.0 + 1e-5, .objective = -1e-9, .barrier = 0.0, .noise = kBlur};
constexpr Measures kDipped{.theta = 1.0 - 5e-6, .objective = -1e-9, .barrier = 0.0, .noise = kBlur};
constexpr Measures kTripled{.theta = 3.0, .objective = -8.5e-7, .barrier = 0.0};
constexpr Measures kFarHazy{.theta = 1e6, .objective = 1.0, .barrier = 0.0, .noise = kWide};
constexpr Measures kFarNudged{.theta = 1e6 + 1.0,
                              .objective = 1.0,
                              .barrier = -10.0,
                              .noise = kWide};

class Scripted final : public Trial
{
  public:
    Scripted(Measures now, Slope slope, Answers answers, Corrections corrections = {})
        : now_(now), slope_(slope), answers_(std::move(answers)),
          corrections_(std::move(corrections))
    {
    }

    Measures current(Real) override { return now_; }
    Slope slope() override { return slope_; }
    Real unmoved() override { return still; }
    Real price() override { return rate; }
    Measures at(Real alpha) override
    {
        alphas.push_back(alpha);
        return answers_[(std::min)(alphas.size(), answers_.size()) - 1];
    }
    Corrected correct(Real weight, Real) override
    {
        weights.push_back(weight);
        if (weights.size() > corrections_.size())
        {
            return kRefused;
        }
        return corrections_[weights.size() - 1];
    }

    std::vector<Real> alphas;
    std::vector<Real> weights;
    Real still = 0.0;
    Real rate = 0.0;

  private:
    Measures now_;
    Slope slope_;
    Answers answers_;
    Corrections corrections_;
};

class FilterTest : public testing::Test
{
  protected:
    FilterTest() { filter.prepare({.iterations = 10, .unit = 1.0}); }

    std::optional<Accepted> accept(Scripted &trial)
    {
        return filter.accept(trial, kLengths, kMu, timing);
    }

    std::optional<Accepted> accept(Measures now, Slope slope, Answers answers)
    {
        Scripted trial(now, slope, std::move(answers));
        return accept(trial);
    }

    std::optional<Accepted> priced(Measures now, Measures next, Real rate)
    {
        Scripted trial(now, kGentle, {next, now});
        trial.rate = rate;
        return accept(trial);
    }

    Env env;
    TimingTree tree;
    Timing timing{env.stream(), tree};
    Filter filter;
};

void expect_corners(const Filter &filter, const std::vector<Measures> &expected)
{
    ASSERT_EQ(filter.corners().size(), expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i)
    {
        EXPECT_EQ(filter.corners()[i].theta, expected[i].theta);
        EXPECT_EQ(filter.corners()[i].objective, expected[i].objective);
        EXPECT_EQ(filter.corners()[i].barrier, expected[i].barrier);
    }
}

}

TEST_F(FilterTest, Armijo)
{
    const Measures now{.theta = 0.0, .objective = 1.0, .barrier = 0.0};
    Scripted trial(now,
                   {.objective = -1.0, .barrier = 0.0},
                   {{.theta = 0.0, .objective = 1.0, .barrier = 0.0},
                    {.theta = 0.0, .objective = 0.5, .barrier = 0.0}});
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->lengths.primal, 0.5);
    EXPECT_EQ(accepted->lengths.dual, kLengths.dual);
    EXPECT_EQ(accepted->trials, 3);
    EXPECT_EQ(accepted->kind, Acceptance::Objective);
    EXPECT_EQ(trial.alphas, (std::vector<Real>{1.0, 0.5}));
    EXPECT_TRUE(filter.corners().empty());
}

TEST_F(FilterTest, Unmoved)
{
    const Measures now{.theta = 0.0, .objective = 1.0, .barrier = 0.0};
    Scripted trial(now, kFalling, {{.theta = 0.0, .objective = 2.0, .barrier = 0.0}});
    trial.still = 2.0 * kLengths.primal;
    EXPECT_FALSE(accept(trial).has_value());
    EXPECT_EQ(trial.alphas, (std::vector<Real>{kLengths.primal}));
}

TEST_F(FilterTest, Rounding)
{
    const Measures now{.theta = 0.0, .objective = 1.0, .barrier = 0.0};
    Scripted trial(now, kFalling, {{.theta = 0.0, .objective = 2.0, .barrier = 0.0}});
    trial.still = 0.3;
    EXPECT_FALSE(accept(trial).has_value());
    EXPECT_EQ(trial.alphas, (std::vector<Real>{1.0, 0.5}));
}

TEST_F(FilterTest, Barrier)
{
    const Measures now{.theta = 0.0, .objective = 1.0, .barrier = 2.0};
    const std::optional<Accepted> accepted =
        accept(now,
               {.objective = 0.0, .barrier = -1000.0},
               {{.theta = 0.0, .objective = 0.9, .barrier = 4.0},
                {.theta = 0.0, .objective = 0.96, .barrier = 2.0}});
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->trials, 3);
}

TEST_F(FilterTest, Switch)
{
    const Measures now{.theta = 1.0, .objective = 0.0, .barrier = 0.0};
    const std::optional<Accepted> accepted =
        accept(now,
               {.objective = -100.0, .barrier = 0.0},
               {{.theta = 0.5, .objective = 0.0, .barrier = 0.0}});
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->trials, 1);
    EXPECT_EQ(accepted->kind, Acceptance::Feasibility);
    expect_corners(filter, {now});
}

TEST_F(FilterTest, Decrease)
{
    const Measures now{.theta = 1.0, .objective = 0.0, .barrier = 0.0};
    const std::optional<Accepted> accepted =
        accept(now,
               kRising,
               {{.theta = 1.0, .objective = -5e-6, .barrier = 0.0},
                {.theta = 1.0, .objective = -1.5e-5, .barrier = 0.0}});
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->trials, 3);
}

TEST_F(FilterTest, Feasibility)
{
    const Measures now{.theta = 1.0, .objective = 2.0, .barrier = 3.0};
    ASSERT_TRUE(
        accept(now, kRising, {{.theta = 0.5, .objective = 4.0, .barrier = 3.0}}).has_value());
    expect_corners(filter, {now});
    const Measures feasible{.theta = 0.0, .objective = 4.0, .barrier = 3.0};
    ASSERT_TRUE(accept(feasible,
                       {.objective = -1.0, .barrier = 0.0},
                       {{.theta = 0.0, .objective = 3.0, .barrier = 3.0}})
                    .has_value());
    expect_corners(filter, {now});
}

TEST_F(FilterTest, Acceptable)
{
    EXPECT_FALSE(filter.acceptable({.theta = 0.5, .objective = 0.0, .barrier = 0.0}, kMu));
    filter.augment({.theta = 1.0, .objective = 2.0, .barrier = 3.0});
    EXPECT_TRUE(filter.acceptable({.theta = 0.5, .objective = 10.0, .barrier = 3.0}, kMu));
    EXPECT_TRUE(filter.acceptable({.theta = 1.0, .objective = 1.0, .barrier = 3.0}, kMu));
    EXPECT_TRUE(filter.acceptable({.theta = 1.0, .objective = 2.0, .barrier = 2.0}, kMu));
    EXPECT_FALSE(filter.acceptable({.theta = 1.0, .objective = 2.0, .barrier = 3.0}, kMu));
    EXPECT_FALSE(filter.acceptable({.theta = 0.999995, .objective = 2.0, .barrier = 3.0}, kMu));
    EXPECT_FALSE(filter.acceptable({.theta = 1.0, .objective = 2.0 - 5e-6, .barrier = 3.0}, kMu));
    EXPECT_FALSE(filter.acceptable({.theta = 0.5, .objective = kNan, .barrier = 0.0}, kMu));
    EXPECT_FALSE(filter.acceptable({.theta = 1e4, .objective = -1e9, .barrier = 0.0}, kMu));
    EXPECT_TRUE(filter.acceptable({.theta = 9e3, .objective = -1e9, .barrier = 0.0}, kMu));
}

TEST_F(FilterTest, Augment)
{
    const Measures first{.theta = 2.0, .objective = 2.0, .barrier = 3.0};
    filter.augment(first);
    expect_corners(filter, {first});
    EXPECT_TRUE(filter.acceptable({.theta = 1.9e4, .objective = -1e9, .barrier = 0.0}, kMu));
    EXPECT_FALSE(filter.acceptable({.theta = 2e4, .objective = -1e9, .barrier = 0.0}, kMu));
    const Measures beside{.theta = 1.0, .objective = 5.0, .barrier = 3.0};
    filter.augment(beside);
    expect_corners(filter, {first, beside});
    const Measures over{.theta = 0.5, .objective = 1.0, .barrier = 3.0};
    filter.augment(over);
    expect_corners(filter, {over});
    EXPECT_TRUE(filter.acceptable({.theta = 1.9e4, .objective = -1e9, .barrier = 0.0}, kMu));
}

TEST_F(FilterTest, Corner)
{
    const Measures corner{.theta = 1.0, .objective = 0.0, .barrier = 0.0};
    ASSERT_TRUE(
        accept(corner, kRising, {{.theta = 0.5, .objective = 10.0, .barrier = 0.0}}).has_value());
    Scripted trial({.theta = 0.5, .objective = 10.0, .barrier = 0.0},
                   kRising,
                   {{.theta = 1.0, .objective = 5.0, .barrier = 0.0},
                    {.theta = 0.2, .objective = 5.0, .barrier = 0.0}});
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->trials, 3);
}

TEST_F(FilterTest, Margin)
{
    const Measures corner{.theta = 1.0, .objective = 0.0, .barrier = 0.0};
    ASSERT_TRUE(
        accept(corner, kRising, {{.theta = 0.5, .objective = 10.0, .barrier = 0.0}}).has_value());
    const Measures now{.theta = 0.5, .objective = 10.0, .barrier = 0.0};
    EXPECT_EQ(accept(now,
                     kRising,
                     {{.theta = 1.0 - 1e-5, .objective = 5.0, .barrier = 0.0},
                      {.theta = 0.999985, .objective = 5.0, .barrier = 0.0}})
                  .value()
                  .trials,
              3);
    EXPECT_EQ(accept(now,
                     kRising,
                     {{.theta = 1.5, .objective = -1e-5, .barrier = 0.0},
                      {.theta = 1.5, .objective = -1.5e-5, .barrier = 0.0}})
                  .value()
                  .trials,
              3);
}

TEST_F(FilterTest, Prune)
{
    const Measures first{.theta = 1.0, .objective = 0.0, .barrier = 0.0};
    ASSERT_TRUE(
        accept(first, kRising, {{.theta = 0.5, .objective = 0.0, .barrier = 0.0}}).has_value());
    const Measures second{.theta = 0.5, .objective = -1.0, .barrier = 1.0};
    ASSERT_TRUE(
        accept(second, kRising, {{.theta = 0.25, .objective = 0.0, .barrier = 0.0}}).has_value());
    expect_corners(filter, {first, second});
    const Measures third{.theta = 0.25, .objective = -2.0, .barrier = 0.0};
    ASSERT_TRUE(
        accept(third, kRising, {{.theta = 0.125, .objective = 0.0, .barrier = 0.0}}).has_value());
    expect_corners(filter, {third});
}

TEST_F(FilterTest, Kept)
{
    const Measures first{.theta = 1.0, .objective = 0.0, .barrier = 0.0};
    ASSERT_TRUE(
        accept(first, kRising, {{.theta = 0.5, .objective = 0.0, .barrier = 0.0}}).has_value());
    const Measures second{.theta = 0.5, .objective = -1e-6, .barrier = 0.0};
    ASSERT_TRUE(
        accept(second, kRising, {{.theta = 0.25, .objective = 0.0, .barrier = 0.0}}).has_value());
    expect_corners(filter, {first, second});
}

TEST_F(FilterTest, Tie)
{
    const Measures first{.theta = 1.0, .objective = 0.0, .barrier = 0.0};
    ASSERT_TRUE(
        accept(first, kRising, {{.theta = 0.5, .objective = 0.0, .barrier = 0.0}}).has_value());
    const Measures second{.theta = 1.0, .objective = -1.0, .barrier = 0.0};
    ASSERT_TRUE(
        accept(second, kRising, {{.theta = 0.5, .objective = -1.0, .barrier = 0.0}}).has_value());
    expect_corners(filter, {second});
}

TEST_F(FilterTest, Ceiling)
{
    const Measures now{.theta = 2.0, .objective = 0.0, .barrier = 0.0};
    const Measures ceiling{.theta = 2e4, .objective = -1e6, .barrier = 0.0};
    const Measures below{.theta = 1.5e4, .objective = -1e6, .barrier = 0.0};
    const std::optional<Accepted> accepted = accept(now, kRising, {ceiling, below});
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->trials, 3);
    EXPECT_FALSE(
        accept({.theta = 3.0, .objective = 0.0, .barrier = 0.0}, kRising, {ceiling}).has_value());
}

TEST_F(FilterTest, Floor)
{
    ASSERT_TRUE(accept({.theta = 100.0, .objective = 0.0, .barrier = 0.0},
                       kRising,
                       {{.theta = 50.0, .objective = 0.0, .barrier = 0.0}})
                    .has_value());
    const std::optional<Accepted> accepted =
        accept({.theta = 0.005, .objective = 0.0, .barrier = 0.0},
               {.objective = -100.0, .barrier = 0.0},
               {{.theta = 0.001, .objective = 0.0, .barrier = 0.0},
                {.theta = 0.001, .objective = -1.0, .barrier = 0.0}});
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->trials, 2);
}

TEST_F(FilterTest, Unit)
{
    Filter ceiling;
    ceiling.prepare({.iterations = 10, .unit = 8.0});
    Scripted above({.theta = 2.0, .objective = 0.0, .barrier = 0.0},
                   kRising,
                   {{.theta = 8e4, .objective = -1e6, .barrier = 0.0},
                    {.theta = 7e4, .objective = -1e6, .barrier = 0.0}});
    const std::optional<Accepted> below = ceiling.accept(above, kLengths, kMu, timing);
    ASSERT_TRUE(below.has_value());
    EXPECT_EQ(below->trials, 3);
    Filter floor;
    floor.prepare({.iterations = 10, .unit = 8.0});
    Scripted switched({.theta = 5e-4, .objective = 0.0, .barrier = 0.0},
                      {.objective = -100.0, .barrier = 0.0},
                      {{.theta = 1e-4, .objective = 0.0, .barrier = 0.0},
                       {.theta = 1e-4, .objective = -1.0, .barrier = 0.0}});
    const std::optional<Accepted> accepted = floor.accept(switched, kLengths, kMu, timing);
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->trials, 2);
    EXPECT_EQ(accepted->kind, Acceptance::Objective);
}

TEST_F(FilterTest, Scale)
{
    const Measures now{.theta = 1e6, .objective = 3.0, .barrier = 0.0};
    const Answers answers{{.theta = 2e6, .objective = 1.0, .barrier = 0.0}};
    EXPECT_FALSE(accept(now, kFalling, answers).has_value());
    Filter scaled;
    scaled.prepare({.iterations = 10, .unit = 1.0, .scale = kScale});
    Scripted trial(now, kFalling, answers);
    const std::optional<Accepted> accepted = scaled.accept(trial, kLengths, kMu, timing);
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->trials, 1);
    EXPECT_EQ(accepted->kind, Acceptance::Feasibility);
    expect_corners(scaled, {now});
}

TEST_F(FilterTest, Domination)
{
    const Measures wide{.theta = 2e6, .objective = 1.0, .barrier = 0.0};
    const Measures narrow{.theta = 1e6, .objective = 0.0, .barrier = 0.0};
    filter.augment(wide);
    filter.augment(narrow);
    expect_corners(filter, {wide, narrow});
    Filter scaled;
    scaled.prepare({.iterations = 10, .unit = 1.0, .scale = kScale});
    scaled.augment(wide);
    scaled.augment(narrow);
    expect_corners(scaled, {narrow});
    const Measures low{.theta = 2e6, .objective = 0.5, .barrier = 0.0};
    const Measures high{.theta = 1e6, .objective = 1.0, .barrier = 0.0};
    Filter kept;
    kept.prepare({.iterations = 10, .unit = 1.0, .scale = kScale});
    kept.augment(low);
    kept.augment(high);
    expect_corners(kept, {low, high});
}

TEST_F(FilterTest, Edge)
{
    Scripted armijo({.theta = 0.0, .objective = 1.0, .barrier = 0.0},
                    {.objective = -1.0, .barrier = 0.0},
                    {{.theta = 0.0, .objective = 1.0 - 1e-4, .barrier = 0.0}});
    EXPECT_EQ(accept(armijo).value().trials, 1);
    Filter fresh;
    fresh.prepare({.iterations = 10, .unit = 1.0});
    Scripted threshold({.theta = 1e-4, .objective = 0.0, .barrier = 0.0},
                       {.objective = -100.0, .barrier = 0.0},
                       {{.theta = 5e-5, .objective = 0.0, .barrier = 0.0},
                        {.theta = 5e-5, .objective = -1.0, .barrier = 0.0}});
    EXPECT_EQ(fresh.accept(threshold, kLengths, kMu, timing).value().trials, 2);
}

TEST_F(FilterTest, Shortest)
{
    struct Case
    {
        Real theta;
        Real slope;
        std::size_t trials;
        Real scale = 1.0;
    };
    const std::vector<Case> cases{{.theta = 1.0, .slope = 1.0, .trials = 21},
                                  {.theta = 1.0, .slope = -10.0, .trials = 21},
                                  {.theta = 1.0, .slope = -10.0, .trials = 21, .scale = 1e-3},
                                  {.theta = 1e-4, .slope = -1.0, .trials = 35},
                                  {.theta = 1e-5, .slope = 1.0, .trials = 21},
                                  {.theta = 1e-5, .slope = -1.0, .trials = 38},
                                  {.theta = 1e-5, .slope = -1e-3, .trials = 28},
                                  {.theta = 5e-5, .slope = -1e4, .trials = 51},
                                  {.theta = 1e-5, .slope = -1.0, .trials = 28, .scale = 1e3}};
    for (const Case &tried : cases)
    {
        SCOPED_TRACE(tried.slope);
        Filter fresh;
        fresh.prepare({.iterations = 10, .unit = 1.0, .scale = tried.scale});
        Scripted trial({.theta = tried.theta, .objective = 0.0, .barrier = 0.0},
                       {.objective = tried.slope, .barrier = 0.0},
                       {kBroken});
        EXPECT_FALSE(fresh.accept(trial, kLengths, kMu, timing).has_value());
        EXPECT_EQ(trial.alphas.size(), tried.trials);
    }
}

TEST_F(FilterTest, Prepare)
{
    const Measures now{.theta = 1.0, .objective = 0.0, .barrier = 0.0};
    ASSERT_TRUE(
        accept(now, kRising, {{.theta = 0.5, .objective = 0.0, .barrier = 0.0}}).has_value());
    filter.prepare({.iterations = 10, .unit = 1.0});
    EXPECT_TRUE(filter.corners().empty());
}

TEST_F(FilterTest, Reset)
{
    const Measures now{.theta = 2.0, .objective = 0.0, .barrier = 0.0};
    ASSERT_TRUE(
        accept(now, kRising, {{.theta = 0.5, .objective = 10.0, .barrier = 0.0}}).has_value());
    expect_corners(filter, {now});
    filter.reset();
    EXPECT_TRUE(filter.corners().empty());
    const Measures above{.theta = 100.0, .objective = 0.0, .barrier = 0.0};
    const Measures ceiling{.theta = 2e4, .objective = -1e6, .barrier = 0.0};
    EXPECT_FALSE(accept(above, kRising, {ceiling}).has_value());
    Filter fresh;
    fresh.prepare({.iterations = 10, .unit = 1.0});
    Scripted trial(above, kRising, {ceiling});
    EXPECT_TRUE(fresh.accept(trial, kLengths, kMu, timing).has_value());
}

TEST_F(FilterTest, Nonfinite)
{
    const Measures now{.theta = 1.0, .objective = 0.0, .barrier = 0.0};
    const Real infinity = std::numeric_limits<Real>::infinity();
    for (const Real objective : {kNan, infinity, -infinity})
    {
        SCOPED_TRACE(objective);
        Filter fresh;
        fresh.prepare({.iterations = 10, .unit = 1.0});
        Scripted trial(now,
                       kRising,
                       {{.theta = 0.5, .objective = objective, .barrier = 0.0},
                        {.theta = 0.5, .objective = 0.0, .barrier = 0.0}});
        const std::optional<Accepted> accepted = fresh.accept(trial, kLengths, kMu, timing);
        ASSERT_TRUE(accepted.has_value());
        EXPECT_EQ(accepted->lengths.primal, 0.5);
        EXPECT_EQ(trial.alphas, (std::vector<Real>{1.0, 0.5}));
    }
}

TEST_F(FilterTest, Overflow)
{
    const Real infinity = std::numeric_limits<Real>::infinity();
    Scripted trial(kNear,
                   kFalling,
                   {{.theta = infinity, .objective = infinity, .barrier = infinity}, kLowered},
                   {{.measures = kLowered, .lengths = kLengths}});
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted.has_value());
    EXPECT_FALSE(accepted->along_correction);
    EXPECT_EQ(accepted->trials, 2);
    EXPECT_EQ(trial.alphas, (std::vector<Real>{1.0, 0.5}));
    EXPECT_TRUE(trial.weights.empty());
}

TEST_F(FilterTest, Underflow)
{
    const Real infinity = std::numeric_limits<Real>::infinity();
    Scripted trial(kNear,
                   kFalling,
                   {{.theta = 2.0 * kSmall, .objective = -1.0, .barrier = infinity}},
                   {{.measures = kLowered, .lengths = kLengths}});
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted.has_value());
    EXPECT_TRUE(accepted->along_correction);
    EXPECT_EQ(trial.weights, (std::vector<Real>{1.0}));
}

TEST_F(FilterTest, Boundary)
{
    const Lengths lengths{.primal = 1e-8, .dual = 1.0};
    const Measures now{.theta = 1.0, .objective = 0.0, .barrier = 0.0};
    Scripted taken(now, kRising, {{.theta = 0.5, .objective = 0.0, .barrier = 0.0}});
    const std::optional<Accepted> accepted = filter.accept(taken, lengths, kMu, timing);
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->lengths.primal, lengths.primal);
    EXPECT_EQ(accepted->trials, 1);
    Scripted refused(now, kRising, {kBroken});
    EXPECT_FALSE(filter.accept(refused, lengths, kMu, timing).has_value());
    EXPECT_EQ(refused.alphas, (std::vector<Real>{lengths.primal}));
}

TEST_F(FilterTest, Flat)
{
    Scripted trial({.theta = 0.0, .objective = 0.0, .barrier = 0.0},
                   {.objective = -1e-12, .barrier = 0.0},
                   {{.theta = 0.0, .objective = 1e-16, .barrier = 0.0}});
    EXPECT_FALSE(accept(trial).has_value());
    EXPECT_EQ(trial.alphas.size(), std::size_t{std::numeric_limits<Real>::digits});
}

TEST_F(FilterTest, Unlimited)
{
    EXPECT_NO_THROW(
        filter.prepare({.iterations = (std::numeric_limits<Index>::max)(), .unit = 1.0}));
    EXPECT_TRUE(filter.corners().empty());
}

TEST_F(FilterTest, Correction)
{
    const Lengths lengths{.primal = 0.8, .dual = 0.75};
    Scripted trial(kNear,
                   kFalling,
                   {kRaised},
                   {{.measures = {.theta = 0.5 * kSmall, .objective = -1e-3, .barrier = 0.0},
                     .lengths = {.primal = 0.7, .dual = 0.6}}});
    const std::optional<Accepted> accepted = filter.accept(trial, lengths, kMu, timing);
    ASSERT_TRUE(accepted.has_value());
    EXPECT_TRUE(accepted->along_correction);
    EXPECT_EQ(accepted->lengths.primal, 0.7);
    EXPECT_EQ(accepted->lengths.dual, 0.6);
    EXPECT_EQ(accepted->trials, 2);
    EXPECT_EQ(accepted->kind, Acceptance::Objective);
    EXPECT_EQ(trial.alphas, (std::vector<Real>{0.8}));
    EXPECT_EQ(trial.weights, (std::vector<Real>{0.8}));
}

TEST_F(FilterTest, Original)
{
    Scripted trial(kNear,
                   kFalling,
                   {kRaised, kLowered},
                   {{.measures = {.theta = 0.5 * kSmall, .objective = -5e-5, .barrier = 0.0},
                     .lengths = {.primal = 0.01, .dual = 0.01}}});
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted.has_value());
    EXPECT_FALSE(accepted->along_correction);
    EXPECT_EQ(accepted->lengths.primal, 0.5);
    EXPECT_EQ(accepted->trials, 3);
    EXPECT_EQ(trial.alphas, (std::vector<Real>{1.0, 0.5}));
}

TEST_F(FilterTest, Fallen)
{
    Scripted trial(kNear,
                   kFalling,
                   {{.theta = 0.5 * kSmall, .objective = 1e-3, .barrier = 0.0}, kLowered});
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->trials, 2);
    EXPECT_TRUE(trial.weights.empty());
}

TEST_F(FilterTest, Backtracked)
{
    Scripted trial(kNear,
                   kFalling,
                   {{.theta = 0.5 * kSmall, .objective = 1e-3, .barrier = 0.0}, kRaised, kLowered});
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->trials, 3);
    EXPECT_EQ(trial.alphas, (std::vector<Real>{1.0, 0.5, 0.25}));
    EXPECT_TRUE(trial.weights.empty());
}

TEST_F(FilterTest, Corrections)
{
    Corrections corrections;
    Real theta = kSmall;
    for (const Real length : {0.9, 0.8, 0.7, 0.6, 0.5})
    {
        theta *= 0.25;
        corrections.push_back({.measures = {.theta = theta, .objective = 1e-3, .barrier = 0.0},
                               .lengths = {.primal = length, .dual = length}});
    }
    Scripted trial(kNear, kFalling, {kRaised, kLowered}, corrections);
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted.has_value());
    EXPECT_FALSE(accepted->along_correction);
    EXPECT_EQ(accepted->lengths.primal, 0.5);
    EXPECT_EQ(accepted->trials, 6);
    EXPECT_EQ(trial.weights, (std::vector<Real>{1.0, 0.9, 0.8, 0.7}));
    EXPECT_EQ(trial.alphas, (std::vector<Real>{1.0, 0.5}));
}

TEST_F(FilterTest, Contraction)
{
    const Corrected taken{.measures = {.theta = 0.0, .objective = -1.0, .barrier = 0.0},
                          .lengths = {.primal = 1.0, .dual = 1.0}};
    const Corrected slow{.measures = {.theta = 0.3 * kSmall, .objective = 1e-3, .barrier = 0.0},
                         .lengths = {.primal = 1.0, .dual = 1.0}};
    Scripted first(kNear, kFalling, {kRaised, kLowered}, {slow, taken});
    EXPECT_FALSE(accept(first).value().along_correction);
    EXPECT_EQ(first.weights.size(), 1U);
    EXPECT_EQ(first.alphas, (std::vector<Real>{1.0, 0.5}));
    const Corrected fast{.measures = {.theta = 0.25 * kSmall, .objective = 1e-3, .barrier = 0.0},
                         .lengths = {.primal = 1.0, .dual = 1.0}};
    const Corrected stalled{
        .measures = {.theta = 0.125 * kSmall, .objective = 1e-3, .barrier = 0.0},
        .lengths = {.primal = 1.0, .dual = 1.0}};
    Scripted second(kNear, kFalling, {kRaised, kLowered}, {fast, stalled, taken});
    EXPECT_FALSE(accept(second).value().along_correction);
    EXPECT_EQ(second.weights.size(), 2U);
}

TEST_F(FilterTest, Switched)
{
    const Measures now{.theta = 1.0, .objective = 0.0, .barrier = 0.0};
    Scripted trial(now,
                   {.objective = -2.0, .barrier = 0.0},
                   {{.theta = 1.0, .objective = 1.0, .barrier = 0.0}},
                   {{.measures = {.theta = 0.1, .objective = -1e-3, .barrier = 0.0},
                     .lengths = {.primal = 0.01, .dual = 0.01}}});
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted.has_value());
    EXPECT_TRUE(accepted->along_correction);
    EXPECT_EQ(accepted->kind, Acceptance::Feasibility);
    expect_corners(filter, {now});
}

TEST_F(FilterTest, Inside)
{
    const Measures corner{.theta = 0.1, .objective = 0.0, .barrier = 0.0};
    ASSERT_TRUE(
        accept(corner, kRising, {{.theta = 0.05, .objective = 10.0, .barrier = 0.0}}).has_value());
    expect_corners(filter, {corner});
    const Measures now{.theta = 1.0, .objective = -1.0, .barrier = 0.0};
    const Corrected inside{.measures = {.theta = 0.2, .objective = 1.0, .barrier = 0.0},
                           .lengths = {.primal = 1.0, .dual = 1.0}};
    const Corrected taken{.measures = {.theta = 0.01, .objective = -2.0, .barrier = 0.0},
                          .lengths = {.primal = 1.0, .dual = 1.0}};
    Scripted trial(now,
                   kRising,
                   {{.theta = 2.0, .objective = 5.0, .barrier = 0.0},
                    {.theta = 0.5, .objective = -1.0, .barrier = 0.0}},
                   {inside, taken});
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted.has_value());
    EXPECT_FALSE(accepted->along_correction);
    EXPECT_EQ(accepted->lengths.primal, 0.5);
    EXPECT_EQ(accepted->trials, 3);
    EXPECT_EQ(trial.weights, (std::vector<Real>{1.0}));
    EXPECT_EQ(trial.alphas, (std::vector<Real>{1.0, 0.5}));
}

TEST_F(FilterTest, Uncorrected)
{
    filter.prepare({.iterations = 10, .unit = 1.0, .corrections = false});
    Scripted trial(kNear,
                   kFalling,
                   {kRaised, kLowered},
                   {{.measures = {.theta = 0.5 * kSmall, .objective = -1e-3, .barrier = 0.0},
                     .lengths = {.primal = 0.7, .dual = 0.6}}});
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted.has_value());
    EXPECT_FALSE(accepted->along_correction);
    EXPECT_EQ(accepted->trials, 2);
    EXPECT_TRUE(trial.weights.empty());
}

TEST_F(FilterTest, Equal)
{
    Scripted trial(kFlat, kLevel, {kBand});
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->trials, 1);
    EXPECT_EQ(accepted->kind, Acceptance::Equal);
    EXPECT_EQ(accepted->lengths.primal, kLengths.primal);
    EXPECT_FALSE(accepted->along_correction);
    EXPECT_TRUE(filter.corners().empty());
    EXPECT_EQ(trial.alphas, (std::vector<Real>{1.0}));
}

TEST_F(FilterTest, Unequal)
{
    EXPECT_FALSE(accept(kFlat, kTilted, {kBand}).has_value());
    EXPECT_FALSE(
        accept(kFlat, kLevel, {{.theta = 3.0, .objective = 2.0, .barrier = 0.0, .noise = kWide}})
            .has_value());
    EXPECT_FALSE(
        accept(kFlat, kLevel, {{.theta = 5.0, .objective = 1.0, .barrier = 0.0, .noise = kWide}})
            .has_value());
    const Measures steep{.theta = 1.0, .objective = 1.0, .barrier = 0.0, .noise = kSharp};
    EXPECT_FALSE(
        accept(steep, kLevel, {{.theta = 2.0, .objective = 1.0, .barrier = 0.0, .noise = kSharp}})
            .has_value());
    EXPECT_FALSE(
        accept(
            kNoisy,
            kRising,
            {{.theta = 1e-4 + 2.5e-6, .objective = 1.0 + 2.5e-3, .barrier = 0.0, .noise = kNoise}})
            .has_value());
    EXPECT_TRUE(filter.corners().empty());
}

TEST_F(FilterTest, Short)
{
    const Lengths lengths{.primal = 0.01, .dual = 1.0};
    const Measures steep{.theta = 1.0, .objective = 1.0, .barrier = 0.0, .noise = kSharp};
    Scripted trial(steep,
                   kTilted,
                   {{.theta = 2.0, .objective = 1.0, .barrier = 0.0, .noise = kSharp}});
    const std::optional<Accepted> accepted = filter.accept(trial, lengths, kMu, timing);
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->kind, Acceptance::Equal);
    EXPECT_EQ(accepted->lengths.primal, lengths.primal);
}

TEST_F(FilterTest, Barred)
{
    filter.augment({.theta = 2.0, .objective = 0.5, .barrier = 0.0});
    EXPECT_FALSE(accept(kFlat, kLevel, {kBand}).has_value());
}

TEST_F(FilterTest, Preferred)
{
    const Noise noise{.theta = 1.0, .phi = 1e-3};
    const Measures now{.theta = 1.0, .objective = 1.0, .barrier = 0.0, .noise = noise};
    const std::optional<Accepted> accepted =
        accept(now,
               kLevel,
               {{.theta = 1.0, .objective = 1.0 - 5e-4, .barrier = 0.0, .noise = noise}});
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->kind, Acceptance::Feasibility);
    expect_corners(filter, {now});
}

TEST_F(FilterTest, Level)
{
    EXPECT_FALSE(
        accept(kNoisy,
               kRising,
               {{.theta = 2e-4, .objective = 1.0 + 1.5e-3, .barrier = 0.0, .noise = kNoise}})
            .has_value());
    EXPECT_TRUE(filter.corners().empty());
}

TEST_F(FilterTest, Lowered)
{
    const std::optional<Accepted> accepted =
        accept(kNoisy,
               kRising,
               {{.theta = 1e-4, .objective = 1.0 - 2.5e-3, .barrier = 0.0, .noise = kNoise}});
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->kind, Acceptance::Feasibility);
    expect_corners(filter, {kNoisy});
}

TEST_F(FilterTest, Rounded)
{
    const Noise noise{.theta = 1e-5, .phi = 1e-3};
    const Measures now{.theta = 1.0, .objective = 0.0, .barrier = 0.0, .noise = noise};
    const Measures raised{.theta = 1.0 - 1e-6, .objective = 1.0, .barrier = 0.0, .noise = noise};
    const std::optional<Accepted> accepted = accept(now, kRising, {raised});
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->kind, Acceptance::Feasibility);
    const Measures exact{.theta = 1.0, .objective = 0.0, .barrier = 0.0};
    EXPECT_FALSE(accept(exact, kRising, {{.theta = 1.0 - 1e-6, .objective = 5e-4, .barrier = 0.0}})
                     .has_value());
}

TEST_F(FilterTest, Lenient)
{
    const Noise noise{.theta = 1e-5, .phi = 1e-3};
    const Measures now{.theta = 1e-6, .objective = 0.0, .barrier = 0.0, .noise = noise};
    const Measures raised{.theta = 2e-6, .objective = 1.0, .barrier = 0.0, .noise = noise};
    const std::optional<Accepted> accepted = accept(now, kRising, {raised});
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->kind, Acceptance::Feasibility);
    expect_corners(filter, {raised});
    EXPECT_TRUE(filter.acceptable(raised, kMu));
    const Measures higher{.theta = 3e-6, .objective = 2.0, .barrier = 0.0, .noise = noise};
    EXPECT_FALSE(accept(raised, kRising, {higher}).has_value());
}

TEST_F(FilterTest, Repaired)
{
    const Noise noise{.theta = 1e-5, .phi = 1e-3};
    const Measures now{.theta = 1e-6, .objective = 0.0, .barrier = 0.0, .noise = noise};
    const Measures raised{.theta = 2e-6, .objective = 1.0, .barrier = 0.0, .noise = noise};
    Scripted trial(now,
                   kRising,
                   {{.theta = 1.0, .objective = 0.0, .barrier = 0.0, .noise = noise}},
                   {{.measures = raised, .lengths = {.primal = 0.7, .dual = 0.6}}});
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted.has_value());
    EXPECT_TRUE(accepted->along_correction);
    EXPECT_EQ(accepted->kind, Acceptance::Feasibility);
    expect_corners(filter, {raised});
}

TEST_F(FilterTest, Sloped)
{
    const Noise noise{.theta = 0.0, .phi = 1e-3};
    const Measures now{.theta = 0.0, .objective = 1.0, .barrier = 0.0, .noise = noise};
    const Slope steep{.objective = -100.0, .barrier = 0.0};
    const Measures next{.theta = 0.0, .objective = 1.0 - 9e-3, .barrier = 0.0, .noise = noise};
    const std::optional<Accepted> accepted = accept(now, steep, {next});
    ASSERT_TRUE(accepted.has_value());
    EXPECT_EQ(accepted->trials, 1);
    EXPECT_EQ(accepted->kind, Acceptance::Objective);
    const Measures exact{.theta = 0.0, .objective = 1.0, .barrier = 0.0};
    Scripted refused(exact, steep, {{.theta = 0.0, .objective = 1.0 - 9e-3, .barrier = 0.0}});
    const std::optional<Accepted> later = accept(refused);
    ASSERT_TRUE(later.has_value());
    EXPECT_GT(later->trials, 1);
}

TEST_F(FilterTest, Blurred)
{
    const Noise noise{.theta = 1e-3, .phi = 0.0};
    filter.augment({.theta = 1.0, .objective = 2.0, .barrier = 3.0, .noise = noise});
    EXPECT_TRUE(filter.acceptable({.theta = 1.0, .objective = 2.0, .barrier = 3.0}, kMu));
    EXPECT_FALSE(filter.acceptable({.theta = 1.0 + 2e-3, .objective = 2.0, .barrier = 3.0}, kMu));
}

TEST_F(FilterTest, Pruned)
{
    const Noise noise{.theta = 0.1, .phi = 1e-3};
    const Measures first{.theta = 1.0, .objective = 0.0, .barrier = 0.0, .noise = noise};
    filter.augment(first);
    const Measures second{.theta = 1.05, .objective = -1e-3, .barrier = 0.0, .noise = noise};
    filter.augment(second);
    expect_corners(filter, {first, second});
    const Measures third{.theta = 0.5, .objective = -1.0, .barrier = 0.0, .noise = noise};
    filter.augment(third);
    expect_corners(filter, {third});
}

TEST_F(FilterTest, Capped)
{
    ASSERT_TRUE(accept({.theta = 2.0, .objective = 0.0, .barrier = 0.0},
                       kRising,
                       {{.theta = 1.0, .objective = 0.0, .barrier = 0.0}})
                    .has_value());
    const Noise noise{.theta = 10.0, .phi = 0.0};
    const Measures below{.theta = 2e4 - 1.0, .objective = 0.0, .barrier = 0.0, .noise = noise};
    const Measures ceiling{.theta = 2e4, .objective = 0.0, .barrier = 0.0, .noise = noise};
    EXPECT_FALSE(accept(below, kRising, {ceiling}).has_value());
}

TEST_F(FilterTest, Drift)
{
    filter.prepare({.iterations = 10, .unit = kUnit, .scale = kScale});
    EXPECT_FALSE(priced(kInside, kFled, 1.0));
}

TEST_F(FilterTest, Escape)
{
    filter.prepare({.iterations = 10, .unit = kUnit, .scale = kScale});
    Scripted trial(kInside, kGentle, {kDrift});
    trial.rate = 1.0;
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted);
    EXPECT_EQ(accepted->lengths.primal, 1.0);
    EXPECT_EQ(accepted->trials, 2);
    EXPECT_EQ(trial.weights.size(), 1U);
}

TEST_F(FilterTest, Slight)
{
    filter.prepare({.iterations = 10, .unit = kUnit, .scale = kScale});
    const std::optional<Accepted> accepted = priced(kInside, kSlight, 1.0);
    ASSERT_TRUE(accepted);
    EXPECT_EQ(accepted->lengths.primal, 1.0);
}

TEST_F(FilterTest, Brink)
{
    filter.prepare({.iterations = 10, .unit = kNarrow, .scale = kScale});
    EXPECT_TRUE(priced(kHalf, kBrink, 1.0));
}

TEST_F(FilterTest, Charged)
{
    filter.prepare({.iterations = 10, .unit = kUnit, .scale = kScale});
    Scripted trial(kInside, kGentle, {kFled, kInside}, {{.measures = kDrift, .lengths = kLengths}});
    trial.rate = 1.0;
    EXPECT_FALSE(accept(trial));
}

TEST_F(FilterTest, Crawl)
{
    filter.prepare({.iterations = 10, .unit = kUnit, .scale = kScale});
    const std::optional<Accepted> accepted = priced(kInside, kDrift, 1e-7);
    ASSERT_TRUE(accepted);
    EXPECT_EQ(accepted->kind, Acceptance::Feasibility);
    EXPECT_EQ(accepted->lengths.primal, 1.0);
}

TEST_F(FilterTest, Curved)
{
    filter.prepare({.iterations = 10, .unit = kUnit, .scale = kScale});
    Scripted trial(kInside, kGentle, {kFled});
    trial.rate = 1.0;
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted);
    EXPECT_EQ(accepted->lengths.primal, 0.5);
}

TEST_F(FilterTest, Linear)
{
    filter.prepare({.iterations = 10, .unit = kUnit, .scale = kScale});
    Scripted trial(kInside, kGentle, {kFled, kSlight});
    trial.rate = 1.0;
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted);
    EXPECT_EQ(accepted->lengths.primal, 0.125);
}

TEST_F(FilterTest, Levied)
{
    filter.prepare({.iterations = 10, .unit = kNarrow, .scale = kScale});
    EXPECT_FALSE(priced(kInside, kLevied, 1e-7));
}

TEST_F(FilterTest, Far)
{
    filter.prepare({.iterations = 10, .unit = 1.0, .scale = kScale});
    EXPECT_FALSE(priced(kInside, kDrift, 1.0));
}

TEST_F(FilterTest, Underpaid)
{
    filter.prepare({.iterations = 10, .unit = 1.0, .scale = kScale});
    EXPECT_FALSE(priced(kFar, kBought, 1e-6));
    EXPECT_TRUE(priced(kFar, kBought, 1e-7));
    EXPECT_TRUE(priced(kFar, kBought, 3e-7));
}

TEST_F(FilterTest, FarCurved)
{
    filter.prepare({.iterations = 10, .unit = 1.0, .scale = kScale});
    Scripted trial(kFar, kGentle, {kBought});
    trial.rate = 1e-6;
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted);
    EXPECT_EQ(accepted->lengths.primal, 0.5);
}

TEST_F(FilterTest, Threshold)
{
    filter.prepare({.iterations = 10, .unit = kNarrow, .scale = kScale});
    EXPECT_FALSE(priced(kInside, kDrift, 1.0));
}

TEST_F(FilterTest, Unpriced)
{
    filter.prepare({.iterations = 10, .unit = kNarrow, .scale = kScale});
    EXPECT_FALSE(priced(kInside, kCreep, 0.0));
    EXPECT_FALSE(priced(kInside, kCreep, kNan));
}

TEST_F(FilterTest, Hazy)
{
    filter.prepare({.iterations = 10, .unit = kUnit, .scale = kScale});
    EXPECT_TRUE(priced(kHazy, kNudged, 1.0));
}

TEST_F(FilterTest, Unproven)
{
    filter.prepare({.iterations = 10, .unit = kUnit, .scale = kScale});
    EXPECT_FALSE(accept(kMurky, kGentle, {kSunk}));
}

TEST_F(FilterTest, Centring)
{
    filter.prepare({.iterations = 10, .unit = 1.0, .scale = kScale});
    const std::optional<Accepted> accepted = accept(kFar, kFalling, {kCentred, kCloser});
    ASSERT_TRUE(accepted);
    EXPECT_EQ(accepted->lengths.primal, 0.5);
}

TEST_F(FilterTest, FloorCentring)
{
    filter.prepare({.iterations = 10, .unit = kNarrow, .scale = kScale});
    const std::optional<Accepted> accepted = accept(kInside, kGentle, {kBroken, kLifted});
    ASSERT_TRUE(accepted);
    EXPECT_EQ(accepted->lengths.primal, 0.5);
}

TEST_F(FilterTest, NoisyCentring)
{
    filter.prepare({.iterations = 10, .unit = 1.0, .scale = kScale});
    const std::optional<Accepted> accepted = accept(kFuzzy, kFalling, {kShaded, kCloser});
    ASSERT_TRUE(accepted);
    EXPECT_EQ(accepted->lengths.primal, 0.5);
}

TEST_F(FilterTest, Stalled)
{
    filter.prepare({.iterations = 10, .unit = 1.0, .scale = kScale});
    Answers answers(21, kBroken);
    answers.push_back(kCloser);
    EXPECT_FALSE(accept(kFar, kSteep, answers));
}

TEST_F(FilterTest, Climb)
{
    filter.prepare({.iterations = 10, .unit = kUnit, .scale = kScale});
    Scripted trial(kHazy, kClimb, {kBroken, kNudged});
    trial.rate = 1.0;
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted);
    EXPECT_EQ(accepted->lengths.primal, 0x1p-14);
}

TEST_F(FilterTest, FarClimb)
{
    filter.prepare({.iterations = 10, .unit = 1.0, .scale = kScale});
    const std::optional<Accepted> accepted =
        accept(kFarHazy, kLevelClimb, {kFarNudged, kFarNudged, kCloser});
    ASSERT_TRUE(accepted);
    EXPECT_EQ(accepted->lengths.primal, 0.25);
}

TEST_F(FilterTest, Fall)
{
    filter.prepare({.iterations = 10, .unit = kUnit, .scale = kScale});
    Scripted trial(kHazy, kClimb, {kBroken, kDipped});
    trial.rate = 1.0;
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted);
    EXPECT_EQ(accepted->lengths.primal, 0.5);
}

TEST_F(FilterTest, Faint)
{
    filter.prepare({.iterations = 10, .unit = kUnit, .scale = kScale});
    Scripted trial(kHazy, kFaint, {kNudged});
    trial.rate = 1.0;
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted);
    EXPECT_EQ(accepted->trials, 1);
}

TEST_F(FilterTest, Mounting)
{
    filter.prepare({.iterations = 10, .unit = kUnit, .scale = kScale});
    Scripted trial(kInside, kMounting, {kFled, kTripled});
    trial.rate = 1.0;
    const std::optional<Accepted> accepted = accept(trial);
    ASSERT_TRUE(accepted);
    EXPECT_EQ(accepted->lengths.primal, 0.25);
}

TEST_F(FilterTest, Turned)
{
    const auto corrected = [&](Real slope, Real length)
    {
        filter.prepare({.iterations = 10, .unit = kUnit, .scale = kScale});
        const Corrected point{.measures = kNudged,
                              .lengths = {.primal = length, .dual = 1.0},
                              .slope = slope};
        Scripted trial(kHazy, kClimb, {kBumped}, {point});
        trial.rate = 1.0;
        return accept(trial).value().along_correction;
    };
    EXPECT_TRUE(corrected(0.0, 1.0));
    EXPECT_FALSE(corrected(kSwerve, 1.0));
    EXPECT_TRUE(corrected(kSwerve, 0.5));
}

TEST_F(FilterTest, Uneven)
{
    EXPECT_FALSE(accept(kFlat, kLevelClimb, {kBand}));
}

TEST_F(FilterTest, Silent)
{
    const auto silent = [&](Measures next)
    {
        filter.prepare({.iterations = 10, .unit = 1.0});
        return accept(kMurky, kGentle, {next}).value().silent;
    };
    EXPECT_TRUE(silent({.theta = 1.0, .objective = -1e-9, .barrier = 0.0, .noise = kNoise}));
    EXPECT_FALSE(silent({.theta = 1.0, .objective = -1.0, .barrier = 0.0, .noise = kNoise}));
    EXPECT_FALSE(silent({.theta = 0.5, .objective = 0.0, .barrier = 0.0, .noise = kNoise}));
}

TEST_F(FilterTest, SilentCut)
{
    const std::optional<Accepted> accepted = accept(kMurky, kGentle, {kBroken, kMurky});
    ASSERT_TRUE(accepted);
    EXPECT_EQ(accepted->lengths.primal, 0.5);
    EXPECT_TRUE(accepted->silent);
}

TEST_F(FilterTest, SilentCorrection)
{
    const auto silent = [&](Measures next)
    {
        filter.prepare({.iterations = 10, .unit = 1.0});
        Scripted trial(kMurky,
                       kGentle,
                       {{.theta = 2.0, .objective = 1.0, .barrier = 0.0, .noise = kNoise}},
                       {{.measures = next, .lengths = kLengths}});
        const Accepted accepted = accept(trial).value();
        EXPECT_TRUE(accepted.along_correction);
        return accepted.silent;
    };
    EXPECT_TRUE(silent(kMurky));
    EXPECT_FALSE(silent({.theta = 0.5, .objective = 0.0, .barrier = 0.0, .noise = kNoise}));
}
