#include "contract.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/options.hpp"
#include "environment.hpp"
#include "random.hpp"
#include "simplex/ratio/ratio.hpp"
#include "tolerances.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <vector>

namespace
{

using biyos::Index;
using biyos::kInfinity;
using biyos::Option;
using biyos::Real;
using biyos::to_index;
using biyos::Tolerances;
using biyos::simplex::Limits;
using biyos::simplex::Ratio;
using biyos::simplex::Step;
using biyos::simplex::Window;
using biyos::test::brick_name;
using biyos::test::Contract;
using biyos::test::default_tolerances;
using biyos::test::Engine;
using biyos::test::pick;
using biyos::test::registered;
using biyos::test::simplex_env;
using biyos::test::unit;

using Indices = std::vector<Index>;
using Reals = std::vector<Real>;

constexpr Real kAllowance = 0x1p-10;
constexpr Window kWindow{.start = 0.5, .steps = 10};
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr std::size_t kColumns = 30;
constexpr int kWindows = 3;
constexpr Index kTenths = 10;
constexpr std::uint64_t kSeed = 20261224;

struct Row
{
    Reals values;
    Reals direction;
    Reals lower;
    Reals upper;
    Reals allowances;
    Reals widths;
};

void add(Row &row, Real value, Real rate, Real lower, Real upper, Real width)
{
    row.values.push_back(value);
    row.direction.push_back(rate);
    row.lower.push_back(lower);
    row.upper.push_back(upper);
    row.allowances.push_back(kAllowance);
    row.widths.push_back(width);
}

void at_lower(Row &row, Real value, Real rate, Real width = kInfinity)
{
    add(row, value, rate, 0.0, kInfinity, width);
}

void at_upper(Row &row, Real value, Real rate, Real width = kInfinity)
{
    add(row, value, rate, -kInfinity, 0.0, width);
}

Limits limits_of(const Row &row)
{
    return Limits{
        .lower = row.lower,
        .upper = row.upper,
        .allowances = row.allowances,
        .widths = row.widths,
    };
}

Indices held(const Step &step)
{
    return Indices(step.flips.begin(), step.flips.end());
}

Real theta_of(Window window, Index k)
{
    const Real growth = (1.0 - window.start) / static_cast<Real>(window.steps);
    return (std::min)(1.0, window.start + static_cast<Real>(k) * growth);
}

Real small_pivot()
{
    return default_tolerances().threshold<Option::PivotThresholdSmall>();
}

class RatioTest : public Contract<Ratio, simplex_env>
{
  protected:
    Step chosen(const Row &row, Real slope = kInfinity, Window window = kWindow)
    {
        brick_ = made();
        brick_->prepare(to_index(row.values.size()));
        brick_->reset(window);
        return again(row, slope);
    }

    Step again(const Row &row, Real slope = kInfinity)
    {
        return brick_->choose(row.values, row.direction, limits_of(row), slope);
    }

    std::unique_ptr<Ratio> brick_;
};

Row tenths(Real gap)
{
    Row row;
    for (Index j = 0; j < kTenths; ++j)
    {
        at_lower(row, 1.0 + static_cast<Real>(j) * gap, -1.0, 0.1);
    }
    return row;
}

void expect_kept(const Row &row, const Step &step, Real theta)
{
    for (std::size_t j = 0; j < row.values.size(); ++j)
    {
        const Real rate = std::abs(row.direction[j]) > step.floor ? row.direction[j] : 0.0;
        const Real move = step.length * rate;
        const Real value = row.values[j] + move;
        const Real slack = Tolerances::compounded(2) * (std::abs(row.values[j]) + std::abs(move));
        const Real reach = theta * row.allowances[j] + slack;
        EXPECT_GE(value, row.lower[j] - reach) << "column " << j;
        EXPECT_LE(value, row.upper[j] + reach) << "column " << j;
    }
}

}

TEST_P(RatioTest, Empty)
{
    const Step step = chosen(Row{});
    EXPECT_EQ(step.block, std::nullopt);
    EXPECT_EQ(step.length, kInfinity);
    EXPECT_TRUE(step.flips.empty());
}

TEST_P(RatioTest, Zero)
{
    Row row;
    at_lower(row, 1.0, 0.0);
    at_upper(row, -1.0, 0.0);
    const Step step = chosen(row);
    EXPECT_EQ(step.block, std::nullopt);
    EXPECT_EQ(step.length, kInfinity);
}

TEST_P(RatioTest, Unbounded)
{
    Row row;
    at_lower(row, 0.0, 1.0);
    at_upper(row, 0.0, -1.0);
    const Step step = chosen(row);
    EXPECT_EQ(step.block, std::nullopt);
    EXPECT_TRUE(step.flips.empty());
}

TEST_P(RatioTest, One)
{
    Row row;
    at_lower(row, 2.0, -1.0);
    const Step step = chosen(row);
    EXPECT_EQ(step.block, 0);
    EXPECT_DOUBLE_EQ(step.length, 2.0);
    EXPECT_TRUE(step.flips.empty());
}

TEST_P(RatioTest, Upper)
{
    Row row;
    at_upper(row, -3.0, 2.0);
    const Step step = chosen(row);
    EXPECT_EQ(step.block, 0);
    EXPECT_DOUBLE_EQ(step.length, 1.5);
}

TEST_P(RatioTest, Degenerate)
{
    Row row;
    at_lower(row, 0.0, -1.0);
    at_lower(row, 0.0, -4.0);
    at_upper(row, 0.0, 2.0);
    const Step step = chosen(row);
    EXPECT_EQ(step.block, 1);
    EXPECT_GT(step.minimum, 0.0);
    EXPECT_GE(step.length, step.minimum);
    expect_kept(row, step, theta_of(kWindow, 1));
}

TEST_P(RatioTest, Minimum)
{
    Row row;
    at_lower(row, 0.0, -1.0);
    at_lower(row, 0.0, -4.0);
    const Real rise = theta_of(kWindow, 1) - theta_of(kWindow, 0);
    const Step step = chosen(row);
    EXPECT_DOUBLE_EQ(step.minimum, rise * kAllowance / 4.0);
    EXPECT_GE(step.length, step.minimum);
}

TEST_P(RatioTest, Spent)
{
    Row row;
    at_lower(row, 0.0, -1.0);
    const Window window{.start = 0.5, .steps = 2};
    EXPECT_GT(chosen(row, kInfinity, window).minimum, 0.0);
    EXPECT_GT(again(row).minimum, 0.0);
    const Step step = again(row);
    EXPECT_EQ(step.minimum, 0.0);
    EXPECT_EQ(step.block, 0);
    expect_kept(row, step, 1.0);
}

TEST_P(RatioTest, Tie)
{
    Row equal;
    at_lower(equal, 1.0, -2.0);
    at_lower(equal, 1.0, -2.0);
    EXPECT_EQ(chosen(equal).block, 0);
    Row larger;
    at_lower(larger, 1.0, -1.0);
    at_lower(larger, 2.0, -2.0);
    EXPECT_EQ(chosen(larger).block, 1);
}

TEST_P(RatioTest, Harris)
{
    Row row;
    at_lower(row, 1.0, -1.0);
    at_lower(row, 10.002, -10.0);
    const Step step = chosen(row);
    EXPECT_EQ(step.block, 1);
    EXPECT_DOUBLE_EQ(step.length, 1.0002);
    expect_kept(row, step, theta_of(kWindow, 1));
}

TEST_P(RatioTest, Flip)
{
    Row row;
    at_lower(row, 1.0, -1.0, 0.5);
    at_lower(row, 2.0, -1.0);
    const Step step = chosen(row, 1.0);
    EXPECT_EQ(step.block, 1);
    EXPECT_EQ(held(step), Indices{0});
    EXPECT_DOUBLE_EQ(step.slope, 0.5);
    EXPECT_DOUBLE_EQ(step.length, 2.0);
}

TEST_P(RatioTest, Wide)
{
    Row row;
    at_lower(row, 1.0, -1.0, 2.0);
    at_lower(row, 2.0, -1.0);
    const Step step = chosen(row, 1.0);
    EXPECT_EQ(step.block, 0);
    EXPECT_TRUE(step.flips.empty());
    EXPECT_DOUBLE_EQ(step.slope, 1.0);
}

TEST_P(RatioTest, Fixed)
{
    Row row;
    at_lower(row, 1.0, -5.0, 0.0);
    at_upper(row, -2.0, 1.0);
    const Step step = chosen(row, 1.0);
    EXPECT_EQ(step.block, 1);
    EXPECT_EQ(held(step), Indices{0});
    EXPECT_DOUBLE_EQ(step.slope, 1.0);
}

TEST_P(RatioTest, Flipped)
{
    Row row;
    at_lower(row, 1.0, -1.0, 0.5);
    at_upper(row, -1.0, 1.0, 0.25);
    const Step step = chosen(row, 1.0);
    EXPECT_EQ(step.block, std::nullopt);
    EXPECT_EQ(step.length, kInfinity);
    EXPECT_EQ(held(step), (Indices{0, 1}));
    EXPECT_DOUBLE_EQ(step.slope, 0.25);
}

TEST_P(RatioTest, Together)
{
    const Step step = chosen(tenths(0.0), 1.0);
    EXPECT_EQ(step.block, 0);
    EXPECT_TRUE(step.flips.empty());
    EXPECT_EQ(step.slope, 1.0);
}

TEST_P(RatioTest, Apart)
{
    const Step step = chosen(tenths(0.5), 1.0);
    EXPECT_EQ(step.block, kTenths - 1);
    EXPECT_EQ(held(step).size(), 9U);
    EXPECT_NEAR(step.slope, 0.1, 0x1p-50);
}

TEST_P(RatioTest, Beyond)
{
    for (const Real gap : {0.0, 0.5})
    {
        SCOPED_TRACE(gap);
        const Step step = chosen(tenths(gap), 1.0 + 0x1p-40);
        EXPECT_EQ(step.block, std::nullopt);
        EXPECT_EQ(held(step).size(), 10U);
        EXPECT_GT(step.slope, 0.0);
    }
}

TEST_P(RatioTest, Above)
{
    const Real floor = Tolerances::pivot_floor(small_pivot(), 1.0);
    Row row;
    at_lower(row, 5.0, 1.0);
    at_lower(row, 0.0, -std::nextafter(floor, kInfinity));
    const Step step = chosen(row);
    EXPECT_EQ(step.floor, floor);
    EXPECT_EQ(step.block, 1);
}

TEST_P(RatioTest, Below)
{
    const Real floor = Tolerances::pivot_floor(small_pivot(), 1.0);
    Row at;
    at_lower(at, 5.0, 1.0);
    at_lower(at, 0.0, -floor);
    EXPECT_EQ(chosen(at).block, std::nullopt);
    Row below;
    at_lower(below, 5.0, 1.0);
    at_lower(below, 0.0, -std::nextafter(floor, 0.0));
    EXPECT_EQ(chosen(below).block, std::nullopt);
}

TEST_P(RatioTest, Nan)
{
    Row row;
    at_lower(row, 0.0, kNan);
    at_lower(row, kNan, -1.0);
    at_lower(row, 3.0, -1.0);
    EXPECT_EQ(chosen(row).block, 2);
}

namespace
{

struct Column
{
    bool boxed;
    bool upper;
};

void place(Row &row, std::size_t j, bool upper)
{
    row.lower[j] = upper ? -kInfinity : 0.0;
    row.upper[j] = upper ? 0.0 : kInfinity;
}

Row drawn(Engine &engine, std::vector<Column> &columns)
{
    Row row;
    for (std::size_t j = 0; j < kColumns; ++j)
    {
        const Column column{.boxed = pick(engine, 2) == 0, .upper = pick(engine, 2) == 0};
        columns.push_back(column);
        const Real value = pick(engine, 3) == 0 ? 0.0 : unit(engine);
        add(row,
            column.upper ? -value : value,
            0.0,
            0.0,
            0.0,
            column.boxed ? unit(engine) : kInfinity);
        place(row, j, column.upper);
        row.allowances[j] = kAllowance * (0.5 + unit(engine));
    }
    return row;
}

void directed(Engine &engine, Row &row)
{
    for (Real &rate : row.direction)
    {
        rate = pick(engine, 4) == 0 ? 0.0 : 2.0 * unit(engine) - 1.0;
    }
}

void shifted(Row &row)
{
    for (std::size_t j = 0; j < row.values.size(); ++j)
    {
        row.values[j] = std::clamp(row.values[j], row.lower[j], row.upper[j]);
    }
}

void flipped(Row &row, std::vector<Column> &columns, const Step &step)
{
    for (const Index j : step.flips)
    {
        const std::size_t k = static_cast<std::size_t>(j);
        EXPECT_TRUE(columns[k].boxed) << "column " << j;
        columns[k].upper = !columns[k].upper;
        place(row, k, columns[k].upper);
    }
}

void moved(Row &row, const Step &step)
{
    for (std::size_t j = 0; j < row.values.size(); ++j)
    {
        if (std::abs(row.direction[j]) > step.floor)
        {
            row.values[j] += step.length * row.direction[j];
        }
    }
    row.values[static_cast<std::size_t>(*step.block)] = 0.0;
}

}

TEST_P(RatioTest, Window)
{
    Engine engine(kSeed);
    std::vector<Column> columns;
    Row row = drawn(engine, columns);
    brick_ = made();
    brick_->prepare(to_index(kColumns));
    int blocked = 0;
    for (int window = 0; window < kWindows; ++window)
    {
        shifted(row);
        brick_->reset(kWindow);
        for (Index k = 1; k <= kWindow.steps; ++k)
        {
            directed(engine, row);
            const Real slope = unit(engine);
            const Step step = again(row, slope);
            if (!step.block)
            {
                continue;
            }
            ++blocked;
            const Real theta = theta_of(kWindow, k);
            EXPECT_GT(std::abs(row.direction[static_cast<std::size_t>(*step.block)]), step.floor);
            EXPECT_GT(step.minimum, 0.0);
            EXPECT_GE(step.length, step.minimum);
            EXPECT_GT(step.slope, 0.0);
            flipped(row, columns, step);
            expect_kept(row, step, theta);
            moved(row, step);
        }
    }
    EXPECT_GT(blocked, kWindows * kWindow.steps / 2);
}

INSTANTIATE_TEST_SUITE_P(Bricks,
                         RatioTest,
                         testing::ValuesIn(registered<Ratio, simplex_env>()),
                         brick_name);
