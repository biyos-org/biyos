#include "linalg/pivot/pivot.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/kernel/native.hpp"
#include "linalg/sparse/block.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::Tolerances;
using biyos::linalg::Block;
using biyos::linalg::Elimination;
using biyos::linalg::Front;
using biyos::linalg::Kernel;
using biyos::linalg::Native;
using biyos::linalg::Pivoting;
using biyos::linalg::Report;
using biyos::linalg::settings_of;
using biyos::linalg::Signs;
using biyos::linalg::Tile;
using biyos::linalg::tile_of;
using biyos::test::refusal;

using Settings = Pivoting::Settings;

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kTiniest = std::numeric_limits<Real>::denorm_min();
constexpr Real kLargest = (std::numeric_limits<Real>::max)();

class Stub final : public Pivoting
{
  public:
    Capabilities capabilities() const noexcept override
    {
        return {.delays = delays, .perturbs = false};
    }

    void prepare(Index) override {}

    std::unique_ptr<Pivoting> fresh() const override { return std::make_unique<Stub>(); }

    int runs = 0;
    bool delays = true;
    Elimination result{};

  private:
    Elimination do_eliminate(Kernel &, Front, Signs, const Settings &) override
    {
        ++runs;
        return result;
    }
};

const Settings kSettings{.u = 0.1, .small = 1e-20, .delta = 1e-8};

std::string refused(Front front, Signs signs, const Settings &settings)
{
    Native kernel;
    Stub stub;
    const std::string message = refusal([&] { stub.eliminate(kernel, front, signs, settings); });
    EXPECT_EQ(stub.runs, 0);
    return message;
}

Report::Claim claimed(Index perturbed, Index nonfinite, Index count, bool delays)
{
    Native kernel;
    Stub stub;
    Block square(2, 2);
    stub.delays = delays;
    stub.result.count = count;
    stub.result.counts.perturbed = perturbed;
    stub.result.counts.nonfinite = nonfinite;
    stub.result.claim = Report::Claim::Perturbed;
    return stub.eliminate(kernel, {tile_of(square), 2}, {}, kSettings).claim;
}

}

TEST(PivotTest, Front)
{
    Block square(3, 3);
    Block wide(3, 4);
    Block tall(3, 2);
    const Tile<Real> tile = tile_of(square);
    const std::vector<signed char> two{1, -1};
    EXPECT_EQ(refused({tile_of(wide), 3}, {}, kSettings),
              "invalid argument: pivoting: front columns are 4, above 3 rows");
    EXPECT_EQ(refused({tile, -1}, {}, kSettings),
              "invalid argument: pivoting: summed columns are -1, outside [0, 3]");
    EXPECT_EQ(refused({tile, 4}, {}, kSettings),
              "invalid argument: pivoting: summed columns are 4, outside [0, 3]");
    EXPECT_EQ(refused({tile_of(tall), 3}, {}, kSettings),
              "invalid argument: pivoting: summed columns are 3, outside [0, 2]");
    EXPECT_EQ(refused({tile, 3}, two, kSettings), "invalid argument: pivoting: signs are 2, not 3");
    const std::vector<Real> references{1.0, 1.0};
    EXPECT_EQ(refused({tile, 3, references}, {}, kSettings),
              "invalid argument: pivoting: references are 2, not 3");
    EXPECT_EQ(refused({tile, 2, {}, -1}, {}, kSettings),
              "invalid argument: pivoting: delayed columns are -1, outside [0, 2]");
    EXPECT_EQ(refused({tile, 2, {}, 3}, {}, kSettings),
              "invalid argument: pivoting: delayed columns are 3, outside [0, 2]");
}

TEST(PivotTest, Signs)
{
    Block square(3, 3);
    const Front front{tile_of(square), 3};
    const std::vector<signed char> zero{1, 0, -1};
    const std::vector<signed char> two{1, -1, 2};
    const std::vector<signed char> lowest{-128, 1, 1};
    EXPECT_EQ(refused(front, zero, kSettings),
              "invalid argument: pivoting: sign 1 is 0, not 1 or -1");
    EXPECT_EQ(refused(front, two, kSettings),
              "invalid argument: pivoting: sign 2 is 2, not 1 or -1");
    EXPECT_EQ(refused(front, lowest, kSettings),
              "invalid argument: pivoting: sign 0 is -128, not 1 or -1");
}

TEST(PivotTest, Settings)
{
    Block square(2, 2);
    const Front front{tile_of(square), 2};
    const std::string u = "invalid argument: pivoting: u is ";
    const std::string small = "invalid argument: pivoting: small is ";
    const std::string delta = "invalid argument: pivoting: delta is ";
    const std::string unit = ", outside [5e-324, 0.5]";
    const std::string positive = ", outside [5e-324, 1.7976931348623157e+308]";
    EXPECT_EQ(refused(front, {}, {.u = -0.1, .small = 0.0, .delta = 1.0}), u + "-0.1" + unit);
    EXPECT_EQ(refused(front, {}, {.u = 0.0, .small = 0.0, .delta = 1.0}), u + "0" + unit);
    EXPECT_EQ(refused(front, {}, {.u = 0.6, .small = 0.0, .delta = 1.0}), u + "0.6" + unit);
    EXPECT_EQ(refused(front, {}, {.u = kNan, .small = 0.0, .delta = 1.0}), u + "nan" + unit);
    const std::string weak = "invalid argument: pivoting: weak is ";
    const std::string below = ", outside [5e-324, 0.1]";
    EXPECT_EQ(refused(front, {}, {.u = 0.1, .small = 0.0, .delta = 1.0, .weak = 0.0}),
              weak + "0" + below);
    EXPECT_EQ(refused(front, {}, {.u = 0.1, .small = 0.0, .delta = 1.0, .weak = 0.2}),
              weak + "0.2" + below);
    EXPECT_EQ(refused(front, {}, {.u = 0.1, .small = 0.0, .delta = 1.0, .weak = kNan}),
              weak + "nan" + below);
    EXPECT_EQ(refused(front, {}, {.u = 0.1, .small = -1e-30, .delta = 1.0}),
              small + "-1e-30, not finite and nonnegative");
    EXPECT_EQ(refused(front, {}, {.u = 0.1, .small = kInfinity, .delta = 1.0}),
              small + "inf, not finite and nonnegative");
    EXPECT_EQ(refused(front, {}, {.u = 0.1, .small = 0.0, .delta = 0.0}), delta + "0" + positive);
    EXPECT_EQ(refused(front, {}, {.u = 0.1, .small = 0.0, .delta = -1.0}), delta + "-1" + positive);
    EXPECT_EQ(refused(front, {}, {.u = 0.1, .small = 0.0, .delta = kInfinity}),
              delta + "inf" + positive);
    EXPECT_EQ(refused(front, {}, {.u = 0.1, .small = 0.0, .delta = kNan}),
              delta + "nan" + positive);
}

TEST(PivotTest, Accepted)
{
    Native kernel;
    Stub stub;
    Block square(2, 2);
    const std::vector<signed char> one{1};
    const Settings lowest{.u = kTiniest, .small = 0.0, .delta = kTiniest};
    const Settings highest{.u = 0.5, .small = 1.0, .delta = kLargest};
    stub.eliminate(kernel, {tile_of(square), 1}, one, kSettings);
    stub.eliminate(kernel, {tile_of(square), 2}, {}, lowest);
    stub.eliminate(kernel, {tile_of(square), 0}, {}, highest);
    EXPECT_EQ(stub.runs, 3);
}

TEST(PivotTest, Tolerances)
{
    Env env;
    Options options(env);
    options.set_double(Option::PivotThresholdU, 0.25);
    options.set_double(Option::PivotThresholdSmall, 1e-12);
    options.set_double(Option::PivotQuasidefiniteDelta, 1e-6);
    const Settings settings = settings_of(Tolerances(Lookup(options)));
    EXPECT_DOUBLE_EQ(settings.u, 0.25);
    EXPECT_DOUBLE_EQ(settings.small, 1e-12);
    EXPECT_DOUBLE_EQ(settings.delta, 1e-6);
    const Settings defaults = settings_of(Tolerances(Lookup(Options(env))));
    EXPECT_DOUBLE_EQ(defaults.u, 1e-2);
    EXPECT_EQ(defaults.small, 100.0 * std::numeric_limits<Real>::epsilon());
    EXPECT_DOUBLE_EQ(defaults.delta, 1e-8);
}

TEST(PivotTest, Claim)
{
    EXPECT_EQ(claimed(0, 0, 2, true), Report::Claim::Exact);
    EXPECT_EQ(claimed(0, 0, 1, true), Report::Claim::Exact);
    EXPECT_EQ(claimed(0, 0, 2, false), Report::Claim::Exact);
    EXPECT_EQ(claimed(1, 0, 2, true), Report::Claim::Perturbed);
    EXPECT_EQ(claimed(2, 0, 2, false), Report::Claim::Perturbed);
    EXPECT_EQ(claimed(0, 1, 1, true), Report::Claim::None);
    EXPECT_EQ(claimed(1, 1, 1, true), Report::Claim::None);
    EXPECT_EQ(claimed(0, 0, 1, false), Report::Claim::None);
    EXPECT_EQ(claimed(1, 0, 1, false), Report::Claim::None);
}
