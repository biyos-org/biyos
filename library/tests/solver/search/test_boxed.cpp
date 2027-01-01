#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "solver/search/boxed.hpp"

#include <gtest/gtest.h>

#include <array>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Band;
using biyos::kInfinity;
using biyos::Real;
using biyos::ipm::Bounds;
using biyos::ipm::Extent;
using biyos::ipm::MultiplierStarts;
using biyos::ipm::Shape;
using biyos::ipm::Standing;
using biyos::linalg::Columns;
using biyos::linalg::Pattern;
using biyos::solver::search::Boxed;

constexpr Band kOwn{.absolute = 1e-6, .relative = 1e-8};
constexpr std::array kLower{-1.0, 0.0};
constexpr std::array kUpper{1.0, kInfinity};
constexpr std::array kBands{kOwn, kOwn};
constexpr std::array kNodeLower{0.0, 2.0};
constexpr std::array kNodeUpper{0.0, 3.0};
constexpr std::array kRowLower{-kInfinity};
constexpr std::array kRowUpper{4.0};
constexpr std::array kRowBands{kOwn};
constexpr std::array kStarts{0.5};
constexpr std::array kBoundStarts{0.25, 0.75};
constexpr std::array kPoint{0.5, 2.5};
constexpr Real kObjective = 3.0;
constexpr Real kTrial = 5.0;
constexpr Real kWeight = 2.0;
constexpr Real kScale = 7.0;
constexpr Real kValue = 11.0;

class Marked final : public biyos::ipm::Problem
{
  public:
    Shape shape() const override
    {
        record("shape");
        return {.variables = 2, .rows = 1};
    }

    Bounds variable_bounds() const override
    {
        record("variable_bounds");
        return {.lower = kLower, .upper = kUpper, .own = kBands};
    }

    Bounds row_bounds() const override
    {
        record("row_bounds");
        return {.lower = kRowLower, .upper = kRowUpper, .own = kRowBands};
    }

    MultiplierStarts multiplier_starts() const override
    {
        record("multiplier_starts");
        return {.rows = kStarts, .variables = kBoundStarts};
    }

    const Columns &jacobian_pattern() const override
    {
        record("jacobian_pattern");
        return jacobian_;
    }

    const Pattern &hessian_pattern() const override
    {
        record("hessian_pattern");
        return hessian_;
    }

    Real objective(std::span<const Real> x) override
    {
        seen(x);
        return kObjective;
    }

    void gradient(std::span<const Real> x, std::span<Real> g) override
    {
        seen(x);
        g[0] = kValue;
    }

    void rows(std::span<const Real> x, std::span<Real> values) override
    {
        seen(x);
        values[0] = kValue;
    }

    Real trial(std::span<const Real> x, std::span<Real> values) override
    {
        seen(x);
        values[0] = kValue;
        return kTrial;
    }

    void jacobian(std::span<const Real> x, std::span<Real> values) override
    {
        seen(x);
        values[0] = kValue;
    }

    void hessian(std::span<const Real> x,
                 Real weight,
                 std::span<const Real>,
                 std::span<Real> values) override
    {
        seen(x);
        values[0] = weight;
    }

    bool weighted() const override
    {
        record("weighted");
        return true;
    }

    bool reweight(const Standing &at, std::span<const Real> x) override
    {
        seen(x);
        standing = &at;
        return at.mu > 0.0;
    }

    void follow(const Bounds &box) noexcept override { held = box; }

    std::vector<Extent> extents(const Bounds &box) const override
    {
        return {{.lower = box.lower[1]}, {.upper = box.upper[1]}};
    }

    std::optional<Real> restoration_scale(std::span<const Real> x) const override
    {
        record("restoration_scale");
        return x[0] + kScale;
    }

    bool linear() const override
    {
        record("linear");
        return true;
    }

    bool affine() const override { return true; }

    mutable std::vector<std::string> calls;
    std::vector<Real> points;
    const Standing *standing = nullptr;
    Bounds held;

  private:
    void record(const std::string &name) const { calls.push_back(name); }

    void seen(std::span<const Real> x) { points.insert(points.end(), x.begin(), x.end()); }

    Columns jacobian_{1, {0, 1, 1}, {0}};
    Pattern hessian_{2, {0, 1, 2}, {0, 1}};
};

class BoxedTest : public testing::Test
{
  protected:
    Bounds node() const { return {.lower = kNodeLower, .upper = kNodeUpper, .own = kBands}; }

    Marked base_;
    Boxed boxed_{base_, node()};
    std::array<Real, 1> values_{};
};

}

TEST_F(BoxedTest, Box)
{
    const Bounds box = boxed_.variable_bounds();
    EXPECT_EQ(box.lower.data(), kNodeLower.data());
    EXPECT_EQ(box.upper.data(), kNodeUpper.data());
    EXPECT_EQ(box.own.data(), kBands.data());
}

TEST_F(BoxedTest, Shape)
{
    base_.calls.clear();
    const Shape shape = boxed_.shape();
    EXPECT_EQ(shape.variables, 2);
    EXPECT_EQ(shape.rows, 1);
    EXPECT_EQ(base_.calls, std::vector<std::string>{"shape"});
}

TEST_F(BoxedTest, Rows)
{
    base_.calls.clear();
    const Bounds rows = boxed_.row_bounds();
    EXPECT_EQ(rows.upper.data(), kRowUpper.data());
    EXPECT_EQ(rows.own.data(), kRowBands.data());
    EXPECT_EQ(base_.calls, std::vector<std::string>{"row_bounds"});
}

TEST_F(BoxedTest, Starts)
{
    const MultiplierStarts starts = boxed_.multiplier_starts();
    EXPECT_EQ(starts.rows.data(), kStarts.data());
    EXPECT_EQ(starts.variables.data(), kBoundStarts.data());
    EXPECT_EQ(base_.calls.back(), "multiplier_starts");
}

TEST_F(BoxedTest, Patterns)
{
    EXPECT_EQ(&boxed_.jacobian_pattern(), &base_.jacobian_pattern());
    EXPECT_EQ(&boxed_.hessian_pattern(), &base_.hessian_pattern());
}

TEST_F(BoxedTest, Values)
{
    EXPECT_EQ(boxed_.objective(kPoint), kObjective);
    boxed_.gradient(kPoint, values_);
    EXPECT_EQ(values_[0], kValue);
    values_[0] = 0.0;
    boxed_.rows(kPoint, values_);
    EXPECT_EQ(values_[0], kValue);
    values_[0] = 0.0;
    EXPECT_EQ(boxed_.trial(kPoint, values_), kTrial);
    EXPECT_EQ(values_[0], kValue);
    values_[0] = 0.0;
    boxed_.jacobian(kPoint, values_);
    EXPECT_EQ(values_[0], kValue);
    boxed_.hessian(kPoint, kWeight, kStarts, values_);
    EXPECT_EQ(values_[0], kWeight);
    EXPECT_EQ(base_.points.size(), 6 * kPoint.size());
}

TEST_F(BoxedTest, Barrier)
{
    const Standing raised{.mu = 1.0};
    EXPECT_TRUE(boxed_.weighted());
    EXPECT_TRUE(boxed_.reweight(raised, kPoint));
    EXPECT_EQ(base_.standing, &raised);
    EXPECT_FALSE(boxed_.reweight(Standing{}, kPoint));
    EXPECT_EQ(base_.points.size(), 2 * kPoint.size());
    EXPECT_EQ(boxed_.restoration_scale(kPoint), kPoint[0] + kScale);
    EXPECT_TRUE(boxed_.linear());
    EXPECT_TRUE(boxed_.affine());
}

TEST_F(BoxedTest, Followed)
{
    boxed_.follow(node());
    EXPECT_EQ(base_.held.lower.data(), kNodeLower.data());
    EXPECT_EQ(base_.held.upper.data(), kNodeUpper.data());
    EXPECT_EQ(base_.held.own.data(), kBands.data());
}

TEST_F(BoxedTest, Extents)
{
    const std::vector<Extent> extents = boxed_.extents(boxed_.variable_bounds());
    ASSERT_EQ(extents.size(), 2U);
    EXPECT_EQ(extents[0].lower, kNodeLower[1]);
    EXPECT_EQ(extents[1].upper, kNodeUpper[1]);
}
