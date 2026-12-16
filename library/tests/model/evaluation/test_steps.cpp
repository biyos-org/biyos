#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "model/evaluation/differences/steps.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/expressions/callbacks.hpp"
#include "model/model.hpp"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace
{

using biyos::Differences;
using biyos::Env;
using biyos::Evaluation;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::Request;
using biyos::Variable;
using biyos::VariableKind;
using biyos::differences::Bounds;
using biyos::differences::combine;
using biyos::differences::Form;
using biyos::differences::Scheme;
using biyos::differences::Step;
using biyos::differences::step_along;
using biyos::differences::steps_of;

constexpr Real kNoise = 1e-12;
constexpr Real kLoose = 1e-12;
constexpr Real kOrder = 0.25;
constexpr Real kRelative = 1e-6;
constexpr Real kHalf = 0.5;
constexpr Scheme kForward{.differences = Differences::Forward, .noise = kNoise};
constexpr Scheme kCentral{.differences = Differences::Central, .noise = kNoise};

Step step_at(const Scheme &scheme, Real x, Real lower, Real upper)
{
    const std::array point{x};
    const std::array low{lower};
    const std::array high{upper};
    std::array<Step, 1> steps{};
    steps_of(scheme, point, Bounds{.lower = low, .upper = high}, steps);
    return steps[0];
}

bool exact(Real x, Real step)
{
    return std::bit_cast<std::uint64_t>((x + step) - x) == std::bit_cast<std::uint64_t>(step);
}

bool within(Real x, Real lower, Real upper)
{
    return lower <= x && x <= upper;
}

TEST(StepTest, Exact)
{
    for (const Real x : {0.0, 0.1, -3.7, 1e5, 1e-300, 123456.789})
    {
        const Step forward = step_at(kForward, x, -kInfinity, kInfinity);
        EXPECT_TRUE(exact(x, forward.first)) << x;
        const Step central = step_at(kCentral, x, -kInfinity, kInfinity);
        EXPECT_TRUE(exact(x, central.first)) << x;
        EXPECT_TRUE(exact(x, central.second)) << x;
    }
}

TEST(StepTest, Size)
{
    const Step small = step_at(kForward, 0.5, -kInfinity, kInfinity);
    EXPECT_EQ(small.form, Form::Forward);
    EXPECT_NEAR(small.first, 1e-6, kLoose);
    const Step large = step_at(kForward, -400.0, -kInfinity, kInfinity);
    EXPECT_NEAR(large.first, 4e-4, kLoose * 400.0);
    const Step central = step_at(kCentral, 2.0, -kInfinity, kInfinity);
    EXPECT_EQ(central.form, Form::Central);
    EXPECT_NEAR(central.first, 2e-4, kLoose);
    EXPECT_NEAR(central.second, -2e-4, kLoose);
}

TEST(StepTest, Forward)
{
    const Step below = step_at(kForward, 1.0, 0.0, 1.0);
    EXPECT_LT(below.first, 0.0);
    const Step above = step_at(kForward, 0.0, 0.0, 1.0);
    EXPECT_GT(above.first, 0.0);
    const Real tight = 4e-7;
    const Step cut = step_at(kForward, 1e-7, 0.0, tight);
    EXPECT_GT(cut.first, 0.0);
    EXPECT_TRUE(within(1e-7 + cut.first, 0.0, tight));
    const Step fixed = step_at(kForward, 2.0, 2.0, 2.0);
    EXPECT_GT(fixed.first, 0.0);
    const Step outside = step_at(kForward, 5.0, 0.0, 1.0);
    EXPECT_GT(outside.first, 0.0);
    const Step under = step_at(kForward, -5.0, 0.0, 1.0);
    EXPECT_NEAR(under.first, 5e-6, kLoose);
}

TEST(StepTest, Cut)
{
    const Real x = 9.82812955786977e-08;
    const Real upper = 2.197838286350573e-07;
    ASSERT_GT(x + (upper - x), upper);
    const Step step = step_at(kForward, x, 0.0, upper);
    EXPECT_TRUE(within(x + step.first, 0.0, upper));
    EXPECT_NEAR(step.first, kHalf * (upper - x), kLoose);
}

TEST(StepTest, Central)
{
    const Step sided = step_at(kCentral, 1.0, 0.0, 1.0);
    EXPECT_EQ(sided.form, Form::Sided);
    EXPECT_LT(sided.first, 0.0);
    EXPECT_TRUE(exact(1.0, sided.second));
    EXPECT_TRUE(within(1.0 + sided.second, 0.0, 1.0));
    EXPECT_NEAR(sided.second, 2.0 * sided.first, kLoose);
    const Step rising = step_at(kCentral, 0.0, 0.0, 1.0);
    EXPECT_EQ(rising.form, Form::Sided);
    EXPECT_GT(rising.first, 0.0);
    const Step narrow = step_at(kCentral, 1e-7, 0.0, 2e-7);
    EXPECT_EQ(narrow.form, Form::Forward);
    EXPECT_TRUE(within(1e-7 + narrow.first, 0.0, 2e-7));
    const Step cramped = step_at(kCentral, 0.0, 0.0, 1.5e-4);
    EXPECT_EQ(cramped.form, Form::Forward);
    EXPECT_TRUE(within(cramped.first, 0.0, 1.5e-4));
    EXPECT_NEAR(cramped.first, std::sqrt(kNoise), kRelative * std::sqrt(kNoise));
}

Real slope(const Step &step)
{
    const Real x = 0.3;
    return combine(step, std::exp(x), std::exp(x + step.first), std::exp(x + step.second));
}

Real error_at(Form form, Real h)
{
    const Real second = form == Form::Forward ? 0.0 : (form == Form::Central ? -h : 2.0 * h);
    return std::abs(slope({.form = form, .first = h, .second = second}) - std::exp(0.3));
}

TEST(StepTest, Order)
{
    const Real h = 1e-2;
    EXPECT_NEAR(error_at(Form::Forward, h) / error_at(Form::Forward, h / 2.0), 2.0, kOrder);
    EXPECT_NEAR(error_at(Form::Central, h) / error_at(Form::Central, h / 2.0), 4.0, kOrder);
    EXPECT_NEAR(error_at(Form::Sided, h) / error_at(Form::Sided, h / 2.0), 4.0, kOrder);
    EXPECT_NEAR(error_at(Form::Sided, -h) / error_at(Form::Sided, -h / 2.0), 4.0, kOrder);
}

TEST(StepTest, Along)
{
    const std::vector<Real> x{1.0, 0.5};
    const std::vector<Real> v{2.0, -1.0};
    const std::vector<Real> lower{0.0, 0.0};
    const std::vector<Real> upper{1.0, 1.0};
    const Bounds bounds{.lower = lower, .upper = upper};
    const Step step = step_along(kForward, x, v, bounds);
    EXPECT_LT(step.first, 0.0);
    EXPECT_NEAR(step.first, -5e-7, kLoose);
    const Step central = step_along(kCentral, x, v, bounds);
    EXPECT_EQ(central.form, Form::Sided);
    EXPECT_TRUE(within(x[0] + central.second * v[0], 0.0, 1.0));
    EXPECT_TRUE(within(x[1] + central.second * v[1], 0.0, 1.0));
    const std::vector<Real> inner{0.5, 0.5};
    const Step middle = step_along(kCentral, inner, v, bounds);
    EXPECT_EQ(middle.form, Form::Central);
    const std::vector<Real> astray{0.5, 5.0};
    EXPECT_EQ(step_along(kCentral, astray, v, bounds).form, Form::Central);
}

Real ray_step(Real below, Real above)
{
    const std::array x{0.5};
    const std::array v{3.0};
    const std::array lower{0.5 - below};
    const std::array upper{0.5 + above};
    return step_along(kForward, x, v, Bounds{.lower = lower, .upper = upper}).first;
}

TEST(StepTest, Ray)
{
    const Real near = 3.0 * 0x1p-23;
    const Real far = 3.0 * 0x1p-22;
    EXPECT_NEAR(ray_step(near, far), 0x1p-22, kLoose);
    EXPECT_NEAR(ray_step(far, near), -0x1p-22, kLoose);
}

TEST(StepTest, Tiny)
{
    const std::array x{1.0, 1.0};
    const std::array v{1e-320, 0.0};
    const std::array lower{-kInfinity, -kInfinity};
    const std::array upper{kInfinity, kInfinity};
    const Step step = step_along(kForward, x, v, Bounds{.lower = lower, .upper = upper});
    EXPECT_FALSE(std::isfinite(step.first));
}

struct Box
{
    Real lower;
    Real upper;
    int evaluations;
};

int boxed(const Request &request, std::span<Real> out, void *data)
{
    auto &box = *static_cast<Box *>(data);
    ++box.evaluations;
    if (!within(request.x[0], box.lower, box.upper))
    {
        return -1;
    }
    out[0] = std::exp(request.x[0]);
    return 0;
}

Real slope_at(Real x, Differences differences)
{
    Env env;
    env.options().set_int(Option::Differences, static_cast<int>(differences));
    Box box{.lower = 0.0, .upper = 1.0, .evaluations = 0};
    Model model;
    model.add_variables(
        std::vector{Variable{.kind = VariableKind::Continuous, .lower = 0.0, .upper = 1.0}});
    model.add_functions(std::vector{0.0}, std::vector<Offset>{0, 0}, {});
    const std::array covered{0};
    model.set_callback_function(model.add_callback(covered, &box), boxed);
    Evaluation evaluation(model, env.stream(), env.pool());
    std::vector<Real> g(1);
    const std::array point{x};
    evaluation.jacobian(Lookup(env.options()), point, g);
    EXPECT_GT(box.evaluations, 0);
    return g[0];
}

TEST(StepTest, Bounds)
{
    for (const Differences scheme : {Differences::Forward, Differences::Central})
    {
        for (const Real x : {0.0, 1e-9, 0.25, 1.0 - 1e-9, 1.0})
        {
            EXPECT_NEAR(slope_at(x, scheme), std::exp(x), kRelative * std::exp(x)) << x;
        }
    }
}

}
