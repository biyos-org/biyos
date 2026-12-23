#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/convergence/strong.hpp"
#include "core/stopping/stopping.hpp"

#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::stopping::Check;
using biyos::stopping::Corners;
using biyos::stopping::Duals;
using biyos::stopping::GapStrong;
using biyos::stopping::Kind;
using biyos::stopping::Multipliers;
using biyos::stopping::Record;
using biyos::stopping::Strong;
using biyos::stopping::Verdict;

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

Corners lower(Real a, Real b)
{
    return {.lower = Duals{.a = a, .b = b}, .upper = std::nullopt};
}

Corners both(Duals at_lower, Duals at_upper)
{
    return {.lower = at_lower, .upper = at_upper};
}

Corners beside(Duals at_lower, Real vanishing)
{
    return {.lower = at_lower, .upper = std::nullopt, .vanishing = vanishing};
}

class StrongTest : public testing::Test
{
  protected:
    Record scaled(Real gradient = 0.5) const
    {
        Record record;
        record.scales.gradient = gradient;
        record.scales.multipliers = Multipliers{.rows = multipliers_, .bounds = {}};
        return record;
    }

    Check check(std::vector<Corners> corners, Real gradient = 0.5)
    {
        corners_ = std::move(corners);
        Record record = scaled(gradient);
        record.corners = corners_;
        return Strong(Lookup(options_)).check(record);
    }

    Env env_;
    Options options_{env_};
    std::vector<Corners> corners_;
    std::vector<Real> multipliers_{10.0};
};

}

TEST_F(StrongTest, Negative)
{
    const Check held = check({lower(1.0, -0.5)});
    EXPECT_EQ(held.kind, Kind::Convergence);
    EXPECT_EQ(held.verdict, Verdict::Failed);
    EXPECT_EQ(held.value, 0.5);
    EXPECT_EQ(held.scale, 1.0);
    EXPECT_EQ(held.threshold, 1e-6);
    EXPECT_EQ(check({lower(-2.0, 1.0)}).value, 2.0);
}

TEST_F(StrongTest, Nonnegative)
{
    const Check held = check({lower(1.0, 0.5), lower(0.0, 0.0)});
    EXPECT_EQ(held.verdict, Verdict::Passed);
    EXPECT_EQ(held.value, 0.0);
    EXPECT_EQ(check({lower(1.0, -5e-7)}).verdict, Verdict::Passed);
}

TEST_F(StrongTest, Largest)
{
    EXPECT_EQ(check({lower(-0.2, 1.0), lower(1.0, -0.7), Corners{}}).value, 0.7);
}

TEST_F(StrongTest, Apart)
{
    const Check held = check({Corners{}, Corners{}});
    EXPECT_EQ(held.verdict, Verdict::Passed);
    EXPECT_EQ(held.value, 0.0);
}

TEST_F(StrongTest, Either)
{
    const Duals positive{.a = 1.0, .b = 2.0};
    const Duals negative{.a = -1.0, .b = -2.0};
    EXPECT_EQ(check({both(positive, negative)}).verdict, Verdict::Passed);
    EXPECT_EQ(check({both(negative, positive)}).verdict, Verdict::Passed);
}

TEST_F(StrongTest, Zero)
{
    const Check held = check({both({.a = 0.0, .b = -3.0}, {.a = 0.0, .b = 3.0})});
    EXPECT_EQ(held.verdict, Verdict::Passed);
    EXPECT_EQ(held.value, 0.0);
}

TEST_F(StrongTest, Neither)
{
    const Check held = check({both({.a = -1.0, .b = 2.0}, {.a = 1.0, .b = -2.0})});
    EXPECT_EQ(held.verdict, Verdict::Failed);
    EXPECT_EQ(held.value, 1.0);
}

TEST_F(StrongTest, Vanishing)
{
    const Check held = check({{.lower = std::nullopt, .upper = std::nullopt, .vanishing = -0.5}});
    EXPECT_EQ(held.verdict, Verdict::Failed);
    EXPECT_EQ(held.value, 0.5);
    EXPECT_EQ(check({{.lower = std::nullopt, .upper = std::nullopt, .vanishing = 0.0}}).value, 0.0);
}

TEST_F(StrongTest, Beside)
{
    const Duals held{.a = 4.0, .b = 0.4};
    const Duals broken{.a = -4.0, .b = 0.4};
    EXPECT_EQ(check({beside(held, 0.4)}).value, 0.0);
    EXPECT_EQ(check({beside(broken, 0.4)}).value, 0.4);
    EXPECT_EQ(check({beside({.a = 4.0, .b = -0.1}, 4.0)}).value, 0.1);
}

TEST_F(StrongTest, Empty)
{
    const Check held = check({});
    EXPECT_EQ(held.kind, Kind::Convergence);
    EXPECT_EQ(held.verdict, Verdict::Passed);
    EXPECT_EQ(held.value, 0.0);
}

TEST_F(StrongTest, Absent)
{
    const Lookup lookup(options_);
    EXPECT_EQ(Strong(lookup).check(scaled()).verdict, Verdict::Skipped);
    EXPECT_EQ(GapStrong(lookup).check(scaled()).verdict, Verdict::Skipped);
}

TEST_F(StrongTest, Stationarity)
{
    const std::array corners{lower(1.0, -0.5)};
    Record record = scaled();
    record.corners = corners;
    record.stationarity = 2.0;
    EXPECT_EQ(Strong(Lookup(options_)).check(record).value, 0.5);
}

TEST_F(StrongTest, Scale)
{
    const Check held = check({lower(1.0, -5e-5)}, 100.0);
    EXPECT_EQ(held.scale, 100.0);
    EXPECT_EQ(held.verdict, Verdict::Passed);
    multipliers_.assign(1, 1e4);
    EXPECT_EQ(check({lower(1.0, -5e-5)}).scale, 100.0);
}

TEST_F(StrongTest, Gap)
{
    multipliers_.assign(1, 1e12);
    const std::array corners{lower(-0.5, 0.0)};
    Record record = scaled();
    record.corners = corners;
    record.stationarity = 2.0;
    const Check held = GapStrong(Lookup(options_)).check(record);
    EXPECT_EQ(held.verdict, Verdict::Failed);
    EXPECT_EQ(held.value, 0.5);
    EXPECT_EQ(held.scale, 1.0);
    EXPECT_EQ(held.threshold, 1e-6);
}

TEST_F(StrongTest, Options)
{
    EXPECT_EQ(check({lower(1.0, -5e-5)}).verdict, Verdict::Failed);
    options_.set_double(Option::StatRel, 1e-4);
    EXPECT_EQ(check({lower(1.0, -5e-5)}).verdict, Verdict::Passed);
}

TEST_F(StrongTest, Nan)
{
    EXPECT_EQ(check({lower(kNan, 1.0)}).verdict, Verdict::Failed);
    EXPECT_EQ(check({lower(1.0, kNan), lower(-1.0, 0.0)}).verdict, Verdict::Failed);
    EXPECT_EQ(check({both({.a = kNan, .b = 1.0}, {.a = 1.0, .b = 1.0})}).verdict, Verdict::Failed);
    EXPECT_EQ(check({both({.a = 1.0, .b = 1.0}, {.a = kNan, .b = 1.0})}).verdict, Verdict::Failed);
    EXPECT_EQ(check({lower(1.0, kNan)}).verdict, Verdict::Failed);
    EXPECT_EQ(check({beside({.a = 1.0, .b = 1.0}, kNan)}).verdict, Verdict::Failed);
    EXPECT_EQ(check({beside({.a = kNan, .b = 1.0}, 0.0)}).verdict, Verdict::Failed);
}
