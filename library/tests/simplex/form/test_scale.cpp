#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "linalg/sparse/columns.hpp"
#include "simplex/form/form.hpp"
#include "simplex/form/scale.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Band;
using biyos::Env;
using biyos::Error;
using biyos::Index;
using biyos::kInfinity;
using biyos::Offset;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_index;
using biyos::to_size;
using biyos::linalg::multiply;
using biyos::linalg::multiply_transposed;
using biyos::simplex::Form;
using biyos::simplex::form_of;
using biyos::simplex::scale;
using biyos::simplex::scale_dual;
using biyos::simplex::scale_primal;
using biyos::simplex::transposed;
using biyos::simplex::unscale;
using biyos::simplex::unscale_dual;
using biyos::simplex::unscale_primal;

using Reals = std::vector<Real>;
using Words = std::vector<std::uint64_t>;

constexpr std::array kRowShifts{40, -30, 0, 55, -60, 10};
constexpr std::array kColumnShifts{-45, 20, 0, 35, -15};
constexpr std::array kMantissas{1.0, 1.5, 1.25, 1.75, 1.125};
constexpr Index kPattern = 3;
constexpr Real kSubnormal = 0x3p-1074;
constexpr int kBoost = 300;
constexpr std::size_t kPath = 3;
constexpr int kStep = 100;
constexpr std::size_t kLong = 20;
constexpr std::size_t kChain = 400;
constexpr std::size_t kWide = 4;

struct Entry
{
    Index row;
    Real value;
};

using Column = std::vector<Entry>;

Words bits(std::span<const Real> values)
{
    Words words;
    for (const Real value : values)
    {
        words.push_back(std::bit_cast<std::uint64_t>(value));
    }
    return words;
}

struct Extras
{
    Reals constants{};
    Reals lower{};
    Reals upper{};
};

Reals or_zeros(Reals values, std::size_t size)
{
    return values.empty() ? Reals(size, 0.0) : std::move(values);
}

Form assembled(Index height,
               const std::vector<Column> &columns,
               Reals costs,
               Reals lower,
               Reals upper,
               Extras extras = {})
{
    std::vector<Offset> starts{0};
    std::vector<Index> rows;
    Reals values;
    for (const Column &column : columns)
    {
        for (const Entry entry : column)
        {
            rows.push_back(entry.row);
            values.push_back(entry.value);
        }
        starts.push_back(biyos::to_offset(rows.size()));
    }
    const std::size_t variables = lower.size();
    return form_of({.pattern = biyos::linalg::Columns(height, std::move(starts), std::move(rows)),
                    .values = std::move(values)},
                   {.costs = std::move(costs), .constant = 0.0},
                   {.lower = std::move(lower),
                    .upper = std::move(upper),
                    .allowances = {.lower = or_zeros(std::move(extras.lower), variables),
                                   .upper = or_zeros(std::move(extras.upper), variables)}},
                   or_zeros(std::move(extras.constants), to_size(height)));
}

Form badly()
{
    std::vector<Column> columns;
    const auto height = to_index(kRowShifts.size());
    for (std::size_t j = 0; j < kColumnShifts.size(); ++j)
    {
        Column column;
        for (std::size_t i = 0; i < kRowShifts.size(); ++i)
        {
            if ((i + 2 * j) % to_size(kPattern) != 0)
            {
                const Real mantissa = kMantissas[(i + j) % kMantissas.size()];
                const Real sign = (i + j) % 2 == 0 ? 1.0 : -1.0;
                const int exponent = kRowShifts[i] + kColumnShifts[j];
                column.push_back(
                    {.row = to_index(i), .value = sign * std::ldexp(mantissa, exponent)});
            }
        }
        columns.push_back(std::move(column));
    }
    return assembled(
        height,
        columns,
        {3.0, -0.5, 0.0, 1.25, 1e6},
        {-kInfinity, 0.0, -2.0, 1.5, -kInfinity, 1.0, -3.0, 0.0, -kInfinity, 2.0, -1.0},
        {kInfinity, 4.0, 2.0, 1.5, 7.0, 2.0, kInfinity, 0.0, 5.0, 2.0, 1.0},
        {.constants = {0x1.8p40, -0.75, 0.0, 0x1p-50, 3.0, -0x1.4p20},
         .lower = {0.0,
                   0x1p-20,
                   0x1p-20,
                   0x1.8p-20,
                   0.0,
                   0x1p-20,
                   0x1.8p-19,
                   0x1p-20,
                   0.0,
                   0x1p-19,
                   0x1p-20},
         .upper = {0.0,
                   0x1p-18,
                   0x1p-19,
                   0x1.8p-20,
                   0x1.cp-18,
                   0x1p-19,
                   0.0,
                   0x1p-20,
                   0x1.4p-18,
                   0x1p-19,
                   0x1p-20}});
}

Form unbounded(Index height, const std::vector<Column> &columns)
{
    const std::size_t variables = columns.size() + to_size(height);
    return assembled(height,
                     columns,
                     Reals(columns.size(), 0.0),
                     Reals(variables, -kInfinity),
                     Reals(variables, kInfinity));
}

Form chain(std::size_t length, std::size_t width, Real first, Real second)
{
    const std::size_t height = length * width;
    std::vector<Column> columns(height + width);
    for (std::size_t i = 0; i < height; ++i)
    {
        const std::size_t start = i - i % width;
        for (std::size_t j = start; j < start + width; ++j)
        {
            columns[j].push_back({.row = to_index(i), .value = first});
            columns[j + width].push_back({.row = to_index(i), .value = second});
        }
    }
    return unbounded(to_index(height), columns);
}

Form path(std::size_t length)
{
    return chain(length, 1, std::ldexp(1.0, kStep), std::ldexp(1.0, -kStep));
}

Form growth(std::size_t length, std::size_t width)
{
    return chain(length, width, -8.0, 1.0);
}

Form fractional(Real sign)
{
    return unbounded(2,
                     {{{.row = 0, .value = sign * std::exp2(-3.6)},
                       {.row = 1, .value = sign * std::exp2(2.4)}}});
}

Form extreme()
{
    const std::vector<Column> columns{
        {{.row = 0, .value = std::ldexp(1.5, 1000)}, {.row = 1, .value = std::ldexp(1.0, 600)}},
        {{.row = 0, .value = std::ldexp(1.25, 1010)}},
        {{.row = 1, .value = std::ldexp(1.0, -1000)}, {.row = 2, .value = std::ldexp(1.75, -990)}},
        {{.row = 2, .value = std::ldexp(1.0, -1010)}}};
    return assembled(3,
                     columns,
                     {1.0, 2.0, std::ldexp(1.0, 100), -1.0},
                     {0.0, -1.0, std::ldexp(1.0, -100), 0.0, std::ldexp(1.0, -100), -1.0, 0.0},
                     {1.0, 1.0, 1.0, std::ldexp(1.0, 50), kInfinity, 1.0, 1.0});
}

Form boosted(Form form)
{
    const std::span<const Offset> starts = form.columns.pattern.starts();
    for (auto p = to_size(starts[0]); p < to_size(starts[1]); ++p)
    {
        form.columns.values[p] = std::ldexp(form.columns.values[p], kBoost);
    }
    form.rows = transposed(form.columns);
    return form;
}

Real ratio(const Form &form)
{
    Real largest = 0.0;
    Real smallest = kInfinity;
    for (const Real value : form.columns.values)
    {
        largest = (std::max)(largest, std::abs(value));
        smallest = (std::min)(smallest, std::abs(value));
    }
    return largest / smallest;
}

int reach(const Form &form)
{
    int largest = 0;
    for (const int exponent : form.exponents)
    {
        largest = (std::max)(largest, std::abs(exponent));
    }
    return largest;
}

bool normal(Real value)
{
    const int kind = std::fpclassify(value);
    return kind == FP_NORMAL || kind == FP_ZERO || kind == FP_INFINITE;
}

bool normal(std::span<const Real> values)
{
    return std::ranges::all_of(values, [](Real value) { return normal(value); });
}

std::array<const Reals *, 7> parts_of(const Form &form)
{
    return {&form.columns.values,
            &form.objective.costs,
            &form.bounds.lower,
            &form.bounds.upper,
            &form.bounds.allowances.lower,
            &form.bounds.allowances.upper,
            &form.constants};
}

bool normal(const Form &form)
{
    return std::ranges::all_of(parts_of(form), [](const Reals *part) { return normal(*part); });
}

Words data_of(const Form &form)
{
    Words words;
    for (const Reals *part : parts_of(form))
    {
        const Words more = bits(*part);
        words.insert(words.end(), more.begin(), more.end());
    }
    return words;
}

Words unscaled(Form form)
{
    unscale(form);
    return data_of(form);
}

bool moved(const Form &form)
{
    return std::ranges::any_of(form.exponents, [](int exponent) { return exponent != 0; });
}

Words shifted(const Form &original, const Form &scaled)
{
    const auto n = to_size(original.n());
    const std::span<const Offset> starts = original.columns.pattern.starts();
    const std::span<const Index> rows = original.columns.pattern.rows();
    Words words;
    for (std::size_t j = 0; j < n; ++j)
    {
        for (auto p = to_size(starts[j]); p < to_size(starts[j + 1]); ++p)
        {
            const int exponent = scaled.exponents[n + to_size(rows[p])] - scaled.exponents[j];
            words.push_back(
                std::bit_cast<std::uint64_t>(std::ldexp(original.columns.values[p], exponent)));
        }
    }
    return words;
}

Reals costs_of(const Form &original, const Form &scaled)
{
    Reals costs;
    for (std::size_t j = 0; j < original.objective.costs.size(); ++j)
    {
        costs.push_back(std::ldexp(original.objective.costs[j], -scaled.exponents[j]));
    }
    return costs;
}

Reals constants_of(const Form &original, const Form &scaled)
{
    const auto n = to_size(original.n());
    Reals constants;
    for (std::size_t i = 0; i < original.constants.size(); ++i)
    {
        constants.push_back(std::ldexp(original.constants[i], scaled.exponents[n + i]));
    }
    return constants;
}

Reals bounds_of(std::span<const Real> original, const Form &scaled)
{
    Reals bounds;
    for (std::size_t k = 0; k < original.size(); ++k)
    {
        bounds.push_back(std::ldexp(original[k], scaled.exponents[k]));
    }
    return bounds;
}

Reals activity_of(const Form &form, std::span<const Real> point)
{
    Reals activity(to_size(form.m()));
    multiply(form.columns.pattern, form.columns.values, point.first(to_size(form.n())), activity);
    for (std::size_t i = 0; i < activity.size(); ++i)
    {
        activity[i] += form.constants[i];
    }
    return activity;
}

Reals point_of(const Form &form)
{
    Reals point;
    for (std::size_t j = 0; j < to_size(form.n()); ++j)
    {
        point.push_back(kMantissas[j % kMantissas.size()] - static_cast<Real>(j));
    }
    const Reals activity = activity_of(form, point);
    point.insert(point.end(), activity.begin(), activity.end());
    return point;
}

Reals multipliers_of(const Form &form)
{
    const auto n = to_size(form.n());
    Reals multipliers(n + to_size(form.m()));
    for (std::size_t i = n; i < multipliers.size(); ++i)
    {
        multipliers[i] = kMantissas[i % kMantissas.size()] * static_cast<Real>(i % 3) - 1.0;
    }
    multiply_transposed(form.columns.pattern,
                        form.columns.values,
                        std::span(multipliers).subspan(n),
                        std::span(multipliers).first(n));
    for (std::size_t j = 0; j < n; ++j)
    {
        multipliers[j] = form.objective.costs[j] - multipliers[j];
    }
    return multipliers;
}

class ScaleTest : public testing::Test
{
  protected:
    Form scaled(Form form)
    {
        scale(form, timing_);
        return form;
    }

    Env env_;
    TimingTree tree_;
    Timing timing_{env_.stream(), tree_};
};

TEST_F(ScaleTest, RoundTrip)
{
    const Form original = badly();
    Form form = badly();
    scale(form, timing_);
    EXPECT_TRUE(std::ranges::any_of(form.exponents, [](int exponent) { return exponent != 0; }));
    unscale(form);
    EXPECT_EQ(bits(form.columns.values), bits(original.columns.values));
    EXPECT_EQ(bits(form.rows.values), bits(original.rows.values));
    EXPECT_EQ(bits(form.objective.costs), bits(original.objective.costs));
    EXPECT_EQ(bits(form.bounds.lower), bits(original.bounds.lower));
    EXPECT_EQ(bits(form.bounds.upper), bits(original.bounds.upper));
    EXPECT_EQ(bits(form.bounds.allowances.lower), bits(original.bounds.allowances.lower));
    EXPECT_EQ(bits(form.bounds.allowances.upper), bits(original.bounds.allowances.upper));
    EXPECT_EQ(bits(form.constants), bits(original.constants));
    EXPECT_EQ(form.exponents, std::vector<int>(original.exponents.size(), 0));
}

TEST_F(ScaleTest, Ratio)
{
    Form form = badly();
    const Real before = ratio(form);
    scale(form, timing_);
    EXPECT_LT(ratio(form), before);
}

TEST_F(ScaleTest, Powers)
{
    const Form original = badly();
    Form form = badly();
    scale(form, timing_);
    EXPECT_EQ(bits(form.columns.values), shifted(original, form));
    EXPECT_EQ(bits(form.rows.values), bits(transposed(form.columns).values));
    EXPECT_EQ(bits(form.objective.costs), bits(costs_of(original, form)));
    EXPECT_EQ(bits(form.bounds.lower), bits(bounds_of(original.bounds.lower, form)));
    EXPECT_EQ(bits(form.bounds.upper), bits(bounds_of(original.bounds.upper, form)));
    const biyos::simplex::Allowances &allowances = original.bounds.allowances;
    EXPECT_EQ(bits(form.bounds.allowances.lower), bits(bounds_of(allowances.lower, form)));
    EXPECT_EQ(bits(form.bounds.allowances.upper), bits(bounds_of(allowances.upper, form)));
    EXPECT_EQ(bits(form.constants), bits(constants_of(original, form)));
}

TEST_F(ScaleTest, Limits)
{
    const Form original = extreme();
    Form form = extreme();
    scale(form, timing_);
    EXPECT_LT(ratio(form), ratio(original));
    EXPECT_TRUE(normal(form));
    unscale(form);
    EXPECT_EQ(data_of(form), data_of(original));
    EXPECT_EQ(bits(form.rows.values), bits(original.rows.values));
}

TEST_F(ScaleTest, Twice)
{
    const Form original = badly();
    Form form = badly();
    scale(form, timing_);
    const std::vector<int> first = form.exponents;
    scale(form, timing_);
    EXPECT_EQ(form.exponents, first);
    unscale(form);
    EXPECT_EQ(bits(form.columns.values), bits(original.columns.values));
}

TEST_F(ScaleTest, Changed)
{
    const Form given = boosted(badly());
    Form form = badly();
    scale(form, timing_);
    const std::vector<int> first = form.exponents;
    form = boosted(std::move(form));
    scale(form, timing_);
    EXPECT_NE(form.exponents, first);
    unscale(form);
    EXPECT_EQ(data_of(form), data_of(given));
    EXPECT_EQ(bits(form.rows.values), bits(given.rows.values));
}

TEST_F(ScaleTest, Point)
{
    const Form original = badly();
    Form form = badly();
    scale(form, timing_);
    const Reals point = point_of(original);
    Reals scaled = point;
    scale_primal(form, scaled);
    EXPECT_EQ(bits(activity_of(form, scaled)), bits(std::span(scaled).subspan(to_size(form.n()))));
    unscale_primal(form, scaled);
    EXPECT_EQ(bits(scaled), bits(point));
}

TEST_F(ScaleTest, Multipliers)
{
    const Form original = badly();
    Form form = badly();
    scale(form, timing_);
    const Reals multipliers = multipliers_of(original);
    Reals scaled = multipliers;
    scale_dual(form, scaled);
    Reals expected = scaled;
    const auto n = to_size(form.n());
    multiply_transposed(form.columns.pattern,
                        form.columns.values,
                        std::span(scaled).subspan(n),
                        std::span(expected).first(n));
    for (std::size_t j = 0; j < n; ++j)
    {
        expected[j] = form.objective.costs[j] - expected[j];
    }
    EXPECT_EQ(bits(scaled), bits(expected));
    unscale_dual(form, scaled);
    EXPECT_EQ(bits(scaled), bits(multipliers));
}

TEST_F(ScaleTest, Empty)
{
    Form form = assembled(2, {{}, {}}, {1.0, 2.0}, Reals(4, 0.0), Reals(4, 1.0));
    scale(form, timing_);
    EXPECT_EQ(form.exponents, std::vector<int>(4, 0));
    EXPECT_EQ(bits(form.objective.costs), bits(Reals{1.0, 2.0}));
}

TEST_F(ScaleTest, Untouched)
{
    const Form original = assembled(3,
                                    {{{.row = 0, .value = 1.0}, {.row = 1, .value = 0x1p10}}, {}},
                                    {1.0, kSubnormal},
                                    Reals(5, 0.0),
                                    {1.0, 1.0, 1.0, 1.0, kSubnormal});
    const Form form = scaled(original);
    EXPECT_TRUE(moved(form));
    EXPECT_EQ(form.exponents[1], 0);
    EXPECT_EQ(form.exponents[4], 0);
    EXPECT_EQ(unscaled(form), data_of(original));
}

TEST_F(ScaleTest, RowWindow)
{
    const Form original = assembled(2,
                                    {{{.row = 0, .value = 0x1p-1000}, {.row = 1, .value = 1.0}}},
                                    {1.0},
                                    {0.0, -1.0, 0.0},
                                    {1.0, 0x1p100, 1.0});
    const Form form = scaled(original);
    EXPECT_TRUE(moved(form));
    EXPECT_TRUE(normal(form));
    EXPECT_EQ(unscaled(form), data_of(original));
}

TEST_F(ScaleTest, LowerWindow)
{
    const Form original = assembled(2,
                                    {{{.row = 0, .value = 0x1p-1000}, {.row = 1, .value = 1.0}}},
                                    {1.0},
                                    {0.0, -0x1p600, 0.0},
                                    {1.0, 1.0, 1.0});
    const Form form = scaled(original);
    EXPECT_TRUE(moved(form));
    EXPECT_TRUE(normal(form));
    EXPECT_EQ(unscaled(form), data_of(original));
}

TEST_F(ScaleTest, ColumnWindow)
{
    const Form original = assembled(1,
                                    {{{.row = 0, .value = 0x1p-1000}}, {{.row = 0, .value = 1.0}}},
                                    {1.0, 0x1.4p-600},
                                    Reals(3, 0.0),
                                    {0x1.4p-600, 1.0, 1.0});
    const Form form = scaled(original);
    EXPECT_TRUE(moved(form));
    EXPECT_TRUE(normal(form));
    EXPECT_EQ(unscaled(form), data_of(original));
}

TEST_F(ScaleTest, Subnormal)
{
    const Form original = assembled(2,
                                    {{{.row = 0, .value = kSubnormal}, {.row = 1, .value = 1.0}},
                                     {{.row = 0, .value = 0x1p600}, {.row = 1, .value = 0x1p-300}}},
                                    {1.0, 1.0},
                                    Reals(4, 0.0),
                                    Reals(4, 1.0));
    const Form form = scaled(original);
    EXPECT_TRUE(normal(form));
    EXPECT_EQ(unscaled(form), data_of(original));
}

TEST_F(ScaleTest, Conflict)
{
    const Form original = assembled(1,
                                    {{{.row = 0, .value = 0x1p-600}}, {{.row = 0, .value = 1.0}}},
                                    {1.0, kSubnormal},
                                    Reals(3, 0.0),
                                    {1.0, 0x1.0000000000001p-1000, 1.0});
    const Form form = scaled(original);
    EXPECT_TRUE(moved(form));
    EXPECT_EQ(unscaled(form), data_of(original));
}

TEST_F(ScaleTest, Stop)
{
    const Form original = assembled(2,
                                    {{{.row = 0, .value = 1.0}, {.row = 1, .value = 1.0}}},
                                    {1.0},
                                    Reals(3, 0.0),
                                    {1.0, kSubnormal, 1.0});
    const Form form = scaled(original);
    EXPECT_LE(ratio(form), ratio(original));
    EXPECT_EQ(unscaled(form), data_of(original));
}

TEST_F(ScaleTest, Blocked)
{
    const Form original =
        assembled(1,
                  {{{.row = 0, .value = 0x1p1000}}, {{.row = 0, .value = 1.0}}, {}},
                  {0.0, 1.0, 1.0},
                  Reals(4, 0.0),
                  {kInfinity, kSubnormal, kSubnormal, 1.0});
    const Form form = scaled(original);
    EXPECT_EQ(form.exponents[1], 0);
    EXPECT_EQ(form.exponents[2], 0);
    EXPECT_EQ(form.columns.values[0], 1.0);
    EXPECT_EQ(unscaled(form), data_of(original));
}

TEST_F(ScaleTest, Wide)
{
    const Form original =
        assembled(1,
                  {{{.row = 0, .value = 0x1p-1074}}, {{.row = 0, .value = 0x1p1023}}},
                  {0x1p1023, 0x1p-1022},
                  Reals(3, 0.0),
                  Reals(3, 1.0));
    const Form form = scaled(original);
    EXPECT_FALSE(moved(form));
    EXPECT_EQ(unscaled(form), data_of(original));
}

TEST_F(ScaleTest, Clamp)
{
    const Form original = assembled(1,
                                    {{{.row = 0, .value = 0x1p-8}}, {{.row = 0, .value = 0x1p8}}},
                                    {0x1p1019, 1.0},
                                    Reals(3, 0.0),
                                    Reals(3, 1.0));
    const Form form = scaled(original);
    EXPECT_EQ(form.exponents, (std::vector<int>{-4, 8, 0}));
    EXPECT_EQ(unscaled(form), data_of(original));
}

TEST_F(ScaleTest, Path)
{
    const Form original = path(kPath);
    const Form form = scaled(original);
    for (const Real value : form.columns.values)
    {
        EXPECT_LE(std::abs(std::ilogb(value)), 1);
    }
    EXPECT_EQ(unscaled(form), data_of(original));
}

TEST_F(ScaleTest, Far)
{
    const Form original = path(kLong);
    const Form form = scaled(original);
    for (const Real value : form.columns.values)
    {
        EXPECT_LE(std::abs(std::ilogb(value)), kStep);
    }
    EXPECT_EQ(unscaled(form), data_of(original));
}

TEST_F(ScaleTest, Growth)
{
    const int expected = reach(scaled(growth(kChain, 1)));
    EXPECT_GT(expected, 0);
    EXPECT_EQ(reach(scaled(growth(2 * kChain, 1))), expected);
}

TEST_F(ScaleTest, Width)
{
    EXPECT_EQ(reach(scaled(growth(kChain, kWide))), reach(scaled(growth(kChain, 1))));
}

TEST_F(ScaleTest, Constant)
{
    const Form original = assembled(1,
                                    {{{.row = 0, .value = 0x1p-1000}}},
                                    {1.0},
                                    Reals(2, 0.0),
                                    Reals(2, 1.0),
                                    {.constants = {0x1p1000}});
    const Form form = scaled(original);
    EXPECT_TRUE(moved(form));
    EXPECT_TRUE(normal(form));
    EXPECT_EQ(unscaled(form), data_of(original));
}

TEST_F(ScaleTest, Allowance)
{
    const Form original =
        assembled(2,
                  {{{.row = 0, .value = 0x1p1000}}, {{.row = 1, .value = 0x1p1000}}},
                  {1.0, 1.0},
                  {0.0, 0.0, -1.0, -1.0},
                  Reals(4, 1.0),
                  {.lower = {0.0, 0.0, 0x1p-600, 0.0}, .upper = {0.0, 0.0, 0.0, 0x1p-600}});
    const Form form = scaled(original);
    EXPECT_TRUE(moved(form));
    EXPECT_TRUE(normal(form));
    EXPECT_EQ(unscaled(form), data_of(original));
}

TEST_F(ScaleTest, Independent)
{
    const Form original = assembled(4,
                                    {{{.row = 0, .value = 0x1p250}, {.row = 1, .value = 0x1p-250}},
                                     {{.row = 0, .value = 0x1p-250}, {.row = 1, .value = 0x1p250}},
                                     {{.row = 2, .value = 0x1p200}, {.row = 3, .value = 0x1p-200}},
                                     {{.row = 2, .value = 0x1p200}, {.row = 3, .value = 0x1p-200}}},
                                    Reals(4, 1.0),
                                    Reals(8, 0.0),
                                    Reals(8, 1.0));
    const Form form = scaled(original);
    const std::span<const Real> block = std::span(form.columns.values).subspan(4);
    EXPECT_EQ(bits(block), bits(Reals(4, 1.0)));
    EXPECT_EQ(unscaled(form), data_of(original));
}

TEST_F(ScaleTest, Split)
{
    const Form normal = scaled(unbounded(1, {{{.row = 0, .value = std::exp2(-3.6)}}}));
    EXPECT_EQ(normal.exponents, (std::vector<int>{-2, 2}));
    const Form tiny = scaled(unbounded(1, {{{.row = 0, .value = 0x1p-1064}}}));
    EXPECT_EQ(tiny.exponents, (std::vector<int>{-532, 532}));
}

TEST_F(ScaleTest, Fractional)
{
    const Form form = scaled(fractional(1.0));
    EXPECT_EQ(form.exponents, (std::vector<int>{-1, 3, -3}));
    for (const Real value : form.columns.values)
    {
        EXPECT_EQ(std::ilogb(value), 0);
    }
}

TEST_F(ScaleTest, Negative)
{
    EXPECT_EQ(scaled(fractional(-1.0)).exponents, scaled(fractional(1.0)).exponents);
}

TEST_F(ScaleTest, Settled)
{
    const Real up = std::exp2(0.4);
    const Form original =
        unbounded(2,
                  {{{.row = 1, .value = up}},
                   {{.row = 0, .value = up}, {.row = 1, .value = std::exp2(-1.2)}}});
    EXPECT_FALSE(moved(scaled(original)));
}

TEST_F(ScaleTest, Early)
{
    const Form form = scaled(unbounded(2, {{{.row = 0, .value = 8.0}, {.row = 1, .value = 16.0}}}));
    EXPECT_EQ(form.exponents, (std::vector<int>{2, -2, -2}));
}

TEST_F(ScaleTest, Tie)
{
    const Form original = assembled(1,
                                    {{{.row = 0, .value = 0x1p-19}}},
                                    {0x1p-1060},
                                    Reals(2, 0.0),
                                    {1.0, kSubnormal});
    EXPECT_FALSE(moved(scaled(original)));
}

TEST_F(ScaleTest, Sizes)
{
    const Form form = scaled(badly());
    Reals values(to_size(form.n() + form.m()) - 1);
    EXPECT_THROW(scale_primal(form, values), Error);
    EXPECT_THROW(unscale_primal(form, values), Error);
    EXPECT_THROW(scale_dual(form, values), Error);
    EXPECT_THROW(unscale_dual(form, values), Error);
}

}
