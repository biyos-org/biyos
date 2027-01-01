#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "expr/evaluation/hessian/elements.hpp"
#include "expr/forms/terms.hpp"
#include "expr/sparsity/reach.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/expressions/callbacks.hpp"
#include "model/model.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <vector>

namespace
{

using biyos::Bits;
using biyos::Checking;
using biyos::Env;
using biyos::ErrorKind;
using biyos::Evaluation;
using biyos::Index;
using biyos::IndexPair;
using biyos::LinearTerm;
using biyos::Lookup;
using biyos::Lower;
using biyos::Model;
using biyos::Offset;
using biyos::Option;
using biyos::Pattern;
using biyos::QuadraticTerm;
using biyos::Real;
using biyos::Request;
using biyos::Variable;
using biyos::VariableKind;
using biyos::evaluation::Outputs;
using biyos::evaluation::Point;
using biyos::test::failure;
using biyos::test::refusal;

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();

constexpr Real kExact = 1e-15;
constexpr Real kStale = 7.0;
constexpr Real kStep = 1e-6;
constexpr Real kCentral = 1e-8;
const std::vector<Real> kPoint{0.3, -0.7, 1.1};

int user_values(const Request &request, std::span<Real> out, void *)
{
    out[0] = request.x[0] * request.x[0];
    out[1] = 3.0 * request.x[2];
    return 0;
}

int user_gradients(const Request &request, std::span<Real> out, void *)
{
    out[0] = 3.0;
    out[1] = request.x[0];
    out[2] = request.x[0];
    return 0;
}

int user_hessian(const Request &request, std::span<Real> out, void *)
{
    out[0] = 2.0 * request.w[0];
    return 0;
}

int user_product(const Request &request, std::span<Real> out, void *)
{
    out[0] = 2.0 * request.w[0] * request.v[0];
    return 0;
}

int returning(const Request &, std::span<Real> out, void *data)
{
    std::ranges::fill(out, 1.0);
    return *static_cast<const int *>(data);
}

int unknown(const Request &, std::span<Real> out, void *)
{
    std::ranges::fill(out, 1.0);
    out.back() = std::numeric_limits<Real>::quiet_NaN();
    return 0;
}

Model with_functions(Index variables, Index functions)
{
    Model model;
    const Variable free{
        .kind = VariableKind::Continuous,
        .lower = -kInfinity,
        .upper = kInfinity,
    };
    model.add_variables(std::vector<Variable>(static_cast<std::size_t>(variables), free));
    const auto n = static_cast<std::size_t>(functions);
    model.add_functions(std::vector<Real>(n, 0.0), std::vector<Offset>(n + 1, 0), {});
    return model;
}

void add_linear(Model &model, Index function, Index variable, Real coefficient)
{
    const std::array functions{function};
    const std::array<Offset, 2> starts{0, 1};
    model.add_linear_terms(functions, starts, {{.variable = variable, .coefficient = coefficient}});
}

void add_quadratic(Model &model, Index function, QuadraticTerm term)
{
    const std::array functions{function};
    const std::array<Offset, 2> starts{0, 1};
    model.add_quadratic_terms(functions, starts, {term});
}

void attach_sine(Model &model, Index function, Index variable)
{
    const Offset x = model.add_variable_node(variable);
    const std::array children{x};
    const Offset node = model.add_node(BIYOS_OP_SIN, children, {});
    const std::array functions{function};
    model.attach_expressions(functions, std::span(&node, 1));
}

Model merged()
{
    Model model = with_functions(3, 2);
    add_linear(model, 0, 2, 2.0);
    add_quadratic(model, 0, {.row = 0, .column = 1, .coefficient = 0.5});
    attach_sine(model, 1, 2);
    const std::array covered{1, 0};
    const Index callback = model.add_callback(covered, nullptr);
    model.set_callback_function(callback, user_values);
    const std::array<Index, 3> functions{0, 1, 1};
    const std::array<Index, 3> variables{2, 0, 0};
    model.set_callback_jacobian(callback, functions, variables, user_gradients);
    const std::array<Index, 1> first{0};
    const std::array<Index, 1> second{0};
    model.set_callback_hessian(callback, first, second, user_hessian);
    return model;
}

std::vector<IndexPair> entries_of(const Pattern &pattern)
{
    std::vector<IndexPair> entries;
    for (std::size_t row = 0; row + 1 < pattern.starts.size(); ++row)
    {
        for (Offset k = pattern.starts[row]; k < pattern.starts[row + 1]; ++k)
        {
            entries.push_back(
                {static_cast<Index>(row), pattern.variables[static_cast<std::size_t>(k)]});
        }
    }
    return entries;
}

std::vector<IndexPair> entries_of(const Lower &lower)
{
    std::vector<IndexPair> entries;
    for (std::size_t column = 0; column + 1 < lower.starts.size(); ++column)
    {
        for (Offset k = lower.starts[column]; k < lower.starts[column + 1]; ++k)
        {
            entries.push_back(
                {lower.rows[static_cast<std::size_t>(k)], static_cast<Index>(column)});
        }
    }
    return entries;
}

std::vector<Real> values_at(Evaluation &evaluation,
                            const Model &model,
                            const Lookup &lookup,
                            std::vector<Real> x)
{
    std::vector<Real> f(static_cast<std::size_t>(model.n_functions()), kStale);
    evaluation.values(lookup, x, f);
    return f;
}

std::vector<Real> jacobian_at(Evaluation &evaluation,
                              const Lookup &lookup,
                              const std::vector<Real> &x)
{
    std::vector<Real> g(evaluation.jacobian_pattern().variables.size(), kStale);
    evaluation.jacobian(lookup, x, g);
    return g;
}

std::vector<Real> central_jacobian(Evaluation &evaluation,
                                   const Model &model,
                                   const Lookup &lookup,
                                   const std::vector<Real> &x)
{
    const Pattern &pattern = evaluation.jacobian_pattern();
    std::vector<Real> g(pattern.variables.size());
    for (std::size_t row = 0; row + 1 < pattern.starts.size(); ++row)
    {
        for (Offset k = pattern.starts[row]; k < pattern.starts[row + 1]; ++k)
        {
            const auto column =
                static_cast<std::size_t>(pattern.variables[static_cast<std::size_t>(k)]);
            std::vector<Real> up = x;
            std::vector<Real> down = x;
            up[column] += kStep;
            down[column] -= kStep;
            const Real rise = values_at(evaluation, model, lookup, up)[row];
            const Real fall = values_at(evaluation, model, lookup, down)[row];
            g[static_cast<std::size_t>(k)] = (rise - fall) / (2.0 * kStep);
        }
    }
    return g;
}

void expect_near(std::span<const Real> found, std::span<const Real> wanted, Real bound)
{
    ASSERT_EQ(found.size(), wanted.size());
    for (std::size_t k = 0; k < found.size(); ++k)
    {
        EXPECT_NEAR(found[k], wanted[k], bound) << "entry " << k;
    }
}

void expect_exact(std::span<const Real> found, std::span<const Real> wanted)
{
    ASSERT_EQ(found.size(), wanted.size());
    for (std::size_t k = 0; k < found.size(); ++k)
    {
        EXPECT_EQ(std::bit_cast<Bits>(found[k]), std::bit_cast<Bits>(wanted[k])) << "entry " << k;
    }
}

Model returning_model(int &status)
{
    Model model = with_functions(2, 2);
    const std::array covered{1};
    const Index callback = model.add_callback(covered, &status);
    model.set_callback_function(callback, returning);
    const std::array<Index, 1> functions{1};
    const std::array<Index, 1> variables{0};
    model.set_callback_jacobian(callback, functions, variables, returning);
    return model;
}

Model unknown_model()
{
    Model model = with_functions(2, 1);
    const std::array covered{0};
    const Index callback = model.add_callback(covered, nullptr);
    model.set_callback_function(callback, unknown);
    return model;
}

Model bare_model()
{
    Model model = with_functions(2, 1);
    add_linear(model, 0, 0, 1.0);
    const std::array covered{0};
    model.add_callback(covered, nullptr);
    return model;
}

Lookup at_level(Env &env, Checking checking)
{
    env.options().set_int(Option::Checking, static_cast<int>(checking));
    return Lookup(env.options());
}

}

TEST(EvaluationTest, Patterns)
{
    Env env;
    const Model model = merged();
    const Evaluation evaluation(model, env.stream(), env.pool());
    const std::vector<IndexPair> jacobian{{0, 0}, {0, 1}, {0, 2}, {1, 0}, {1, 2}};
    EXPECT_EQ(entries_of(evaluation.jacobian_pattern()), jacobian);
    const std::vector<IndexPair> hessian{{0, 0}, {1, 0}, {2, 2}};
    EXPECT_EQ(entries_of(evaluation.hessian_pattern()), hessian);
}

TEST(EvaluationTest, Empty)
{
    Env env;
    const Model model = with_functions(2, 2);
    const Evaluation evaluation(model, env.stream(), env.pool());
    EXPECT_EQ(evaluation.jacobian_pattern().starts, (std::vector<Offset>{0, 0, 0}));
    EXPECT_TRUE(evaluation.jacobian_pattern().variables.empty());
    EXPECT_EQ(evaluation.hessian_pattern().starts, (std::vector<Offset>{0, 0, 0}));
    EXPECT_TRUE(evaluation.hessian_pattern().rows.empty());
}

TEST(EvaluationTest, Rebuild)
{
    Env env;
    Model model = merged();
    add_linear(model, 1, 1, 3.0);
    add_quadratic(model, 1, {.row = 2, .column = 2, .coefficient = 1.0});
    const Evaluation evaluation(model, env.stream(), env.pool());
    const std::vector<IndexPair> jacobian{{0, 0}, {0, 1}, {0, 2}, {1, 0}, {1, 1}, {1, 2}};
    EXPECT_EQ(entries_of(evaluation.jacobian_pattern()), jacobian);
    const std::vector<IndexPair> hessian{{0, 0}, {1, 0}, {2, 2}};
    EXPECT_EQ(entries_of(evaluation.hessian_pattern()), hessian);
}

TEST(EvaluationTest, Values)
{
    Env env;
    const Model model = merged();
    Evaluation evaluation(model, env.stream(), env.pool());
    const std::vector<Real> f = values_at(evaluation, model, Lookup(env.options()), kPoint);
    const Real f0 = 2.0 * 1.1 + 0.5 * 0.3 * -0.7 + 3.0 * 1.1;
    const Real f1 = std::sin(1.1) + 0.3 * 0.3;
    expect_near(f, std::vector{f0, f1}, kExact);
}

TEST(EvaluationTest, Jacobian)
{
    Env env;
    const Model model = merged();
    Evaluation evaluation(model, env.stream(), env.pool());
    const Lookup lookup(env.options());
    std::vector<Real> g(evaluation.jacobian_pattern().variables.size());
    evaluation.jacobian(lookup, kPoint, g);
    expect_near(g, central_jacobian(evaluation, model, lookup, kPoint), kCentral);
    const std::vector<Real> exact{0.5 * -0.7, 0.5 * 0.3, 5.0, 0.6, std::cos(1.1)};
    expect_near(g, exact, kExact);
}

TEST(EvaluationTest, Refresh)
{
    Env env;
    Model model = merged();
    add_linear(model, 0, 0, -1.5);
    add_linear(model, 1, 1, 3.0);
    Evaluation evaluation(model, env.stream(), env.pool());
    const std::array<Offset, 3> terms{0, 1, 2};
    const std::array changed{0.1, -0.7, 1.0 / 3.0};
    model.set_linear_coefficients(terms, changed);
    evaluation.refresh();
    Evaluation fresh(model, env.stream(), env.pool());
    EXPECT_EQ(entries_of(evaluation.jacobian_pattern()), entries_of(fresh.jacobian_pattern()));
    const Lookup lookup(env.options());
    expect_exact(values_at(evaluation, model, lookup, kPoint),
                 values_at(fresh, model, lookup, kPoint));
    const std::vector<Real> g = jacobian_at(evaluation, lookup, kPoint);
    expect_exact(g, jacobian_at(fresh, lookup, kPoint));
    expect_near(g, central_jacobian(evaluation, model, lookup, kPoint), kCentral);
}

TEST(EvaluationTest, RefreshZero)
{
    Env env;
    Model model = with_functions(2, 1);
    add_linear(model, 0, 0, 1.0);
    add_linear(model, 0, 1, 0.0);
    Evaluation evaluation(model, env.stream(), env.pool());
    const Lookup lookup(env.options());
    const std::vector<Real> x{0.3, -0.7};
    expect_exact(jacobian_at(evaluation, lookup, x), std::vector{1.0, 0.0});
    const std::array<Offset, 2> terms{0, 1};
    model.set_linear_coefficients(terms, std::array{0.0, -2.5});
    evaluation.refresh();
    expect_exact(jacobian_at(evaluation, lookup, x), std::vector{0.0, -2.5});
}

TEST(EvaluationTest, Positive)
{
    Env env;
    int status = 1;
    const Model model = returning_model(status);
    Evaluation evaluation(model, env.stream(), env.pool());
    const Lookup lookup(env.options());
    const std::vector<Real> f = values_at(evaluation, model, lookup, {1.0, 2.0});
    EXPECT_NEAR(f[0], 0.0, kExact);
    EXPECT_TRUE(std::isnan(f[1]));
    std::vector<Real> g(1);
    evaluation.jacobian(lookup, std::vector{1.0, 2.0}, g);
    EXPECT_TRUE(std::isnan(g[0]));
}

TEST(EvaluationTest, Negative)
{
    Env env;
    int status = -1;
    const Model model = returning_model(status);
    Evaluation evaluation(model, env.stream(), env.pool());
    const Lookup lookup(env.options());
    std::vector<Real> f(2);
    EXPECT_EQ(
        failure([&] { evaluation.values(lookup, std::vector{1.0, 2.0}, f); }, ErrorKind::Callback),
        "callback: callback 0: function returned -1");
    std::vector<Real> g(1);
    EXPECT_EQ(failure([&] { evaluation.jacobian(lookup, std::vector{1.0, 2.0}, g); },
                      ErrorKind::Callback),
              "callback: callback 0: Jacobian returned -1");
}

TEST(EvaluationTest, Unknown)
{
    Env env;
    const Model model = unknown_model();
    Evaluation evaluation(model, env.stream(), env.pool());
    std::vector<Real> f(1);
    const Lookup cheap = at_level(env, Checking::Cheap);
    EXPECT_EQ(
        failure([&] { evaluation.values(cheap, std::vector{1.0, 2.0}, f); }, ErrorKind::Callback),
        "callback: callback 0: check 'finite output' failed: function output 0 is nan");
    const Lookup none = at_level(env, Checking::None);
    evaluation.values(none, std::vector{1.0, 2.0}, f);
    EXPECT_TRUE(std::isnan(f[0]));
}

TEST(EvaluationTest, Unchecked)
{
    Env env;
    const Model model = unknown_model();
    Evaluation evaluation(model, env.stream(), env.pool());
    std::vector<Real> f(1);
    evaluation.values(at_level(env, Checking::Cheap), std::vector{1.0, 2.0}, f, Outputs::Unchecked);
    EXPECT_TRUE(std::isnan(f[0]));
}

TEST(EvaluationTest, UncheckedDerivatives)
{
    Env env;
    Model model = unknown_model();
    const std::array<Index, 1> first{0};
    model.set_callback_jacobian(0, first, first, unknown);
    model.set_callback_hessian(0, first, first, unknown);
    Evaluation evaluation(model, env.stream(), env.pool());
    const Lookup lookup = at_level(env, Checking::Cheap);
    const std::vector<Real> x{1.0, 2.0};
    std::vector<Real> g(1);
    EXPECT_EQ(failure([&] { evaluation.jacobian(lookup, x, g); }, ErrorKind::Callback),
              "callback: callback 0: check 'finite output' failed: Jacobian output 0 is nan");
    evaluation.jacobian(lookup, x, g, Outputs::Unchecked);
    EXPECT_TRUE(std::isnan(g[0]));
    const std::vector<Real> w{1.0};
    const Evaluation::Point point{.x = x, .w = w, .v = {}};
    std::vector<Real> h(1);
    EXPECT_EQ(failure([&] { evaluation.hessian(lookup, point, h); }, ErrorKind::Callback),
              "callback: callback 0: check 'finite output' failed: Hessian output 0 is nan");
    evaluation.hessian(lookup, point, h, Outputs::Unchecked);
    EXPECT_TRUE(std::isnan(h[0]));
}

TEST(EvaluationTest, Statuses)
{
    Env env;
    int status = 0;
    const Model model = returning_model(status);
    Evaluation evaluation(model, env.stream(), env.pool());
    const Lookup lookup(env.options());
    std::vector<Real> f(2);
    evaluation.values(lookup, std::vector{1.0, 2.0}, f, Outputs::Unchecked);
    EXPECT_EQ(f[1], 1.0);
    status = 1;
    evaluation.values(lookup, std::vector{1.0, 2.0}, f, Outputs::Unchecked);
    EXPECT_TRUE(std::isnan(f[1]));
    status = -1;
    EXPECT_EQ(failure([&]
                      { evaluation.values(lookup, std::vector{1.0, 2.0}, f, Outputs::Unchecked); },
                      ErrorKind::Callback),
              "callback: callback 0: function returned -1");
}

TEST(EvaluationTest, Missing)
{
    Env env;
    const Model model = bare_model();
    Evaluation evaluation(model, env.stream(), env.pool());
    const Lookup lookup(env.options());
    const std::vector<Real> x{1.0, 2.0};
    std::vector<Real> f(1, kStale);
    EXPECT_EQ(failure([&] { evaluation.values(lookup, x, f); }, ErrorKind::Unsupported),
              "unsupported: callback 0: has no function");
    expect_near(f, std::vector(1, kStale), kExact);
    std::vector<Real> g(1, kStale);
    EXPECT_EQ(failure([&] { evaluation.jacobian(lookup, x, g); }, ErrorKind::Unsupported),
              "unsupported: callback 0: has no Jacobian and no function");
    expect_near(g, std::vector(1, kStale), kExact);
}

TEST(EvaluationTest, Sizes)
{
    Env env;
    const Model model = merged();
    Evaluation evaluation(model, env.stream(), env.pool());
    const Lookup lookup(env.options());
    std::vector<Real> f(2);
    EXPECT_EQ(refusal([&] { evaluation.values(lookup, std::vector{1.0}, f); }),
              "invalid argument: argument 'x': size 1, not 3");
    std::vector<Real> g(4);
    EXPECT_EQ(refusal([&] { evaluation.jacobian(lookup, kPoint, g); }),
              "invalid argument: argument 'g': size 4, not 5");
}

TEST(EvaluationTest, Constant)
{
    Env env;
    Model model = with_functions(2, 2);
    model.set_constants(std::vector<Index>{0, 1}, std::vector{1.5, -2.0});
    Evaluation evaluation(model, env.stream(), env.pool());
    const Lookup lookup(env.options());
    expect_near(values_at(evaluation, model, lookup, {1.0, 2.0}), std::vector{1.5, -2.0}, kExact);
    std::vector<Real> g;
    evaluation.jacobian(lookup, std::vector{1.0, 2.0}, g);
    EXPECT_TRUE(g.empty());
}

TEST(EvaluationTest, Hessian)
{
    Env env;
    const Model model = merged();
    Evaluation evaluation(model, env.stream(), env.pool());
    std::vector<Real> h(evaluation.hessian_pattern().rows.size());
    const std::vector<Real> w{0.7, -1.3};
    evaluation.hessian(Lookup(env.options()), {.x = kPoint, .w = w, .v = {}}, h);
    expect_near(h, std::vector{2.0 * -1.3, 0.5 * 0.7, -1.3 * -std::sin(1.1)}, kExact);
}

TEST(EvaluationTest, Fallback)
{
    Env env;
    const Model model = merged();
    Evaluation evaluation(model, env.stream(), env.pool());
    std::vector<Real> hv(3);
    const std::vector<Real> w{0.7, -1.3};
    const std::vector<Real> v{0.4, -0.9, 1.7};
    evaluation.product(Lookup(env.options()), {.x = kPoint, .w = w, .v = v}, hv);
    const std::vector<Real> wanted{2.0 * -1.3 * 0.4 + 0.5 * 0.7 * -0.9,
                                   0.5 * 0.7 * 0.4,
                                   -1.3 * -std::sin(1.1) * 1.7};
    expect_near(hv, wanted, kExact);
}

TEST(EvaluationTest, Direct)
{
    Env env;
    Model model = with_functions(2, 1);
    const std::array covered{0};
    const Index callback = model.add_callback(covered, nullptr);
    model.set_callback_hessian_product(callback, user_product);
    Evaluation evaluation(model, env.stream(), env.pool());
    std::vector<Real> hv(2, kStale);
    const std::vector<Real> x{1.0, 2.0};
    const std::vector<Real> w{0.5};
    const std::vector<Real> v{3.0, 4.0};
    evaluation.product(Lookup(env.options()), {.x = x, .w = w, .v = v}, hv);
    expect_near(hv, std::vector{3.0, 0.0}, kExact);
}

TEST(EvaluationTest, Unsupported)
{
    Env env;
    const Model model = unknown_model();
    Evaluation evaluation(model, env.stream(), env.pool());
    const Lookup lookup(env.options());
    const std::vector<Real> x{1.0, 2.0};
    const std::vector<Real> w{1.0};
    const Point point{.x = x, .w = w, .v = x};
    std::vector<Real> h(evaluation.hessian_pattern().rows.size());
    EXPECT_EQ(failure([&] { evaluation.hessian(lookup, point, h); }, ErrorKind::Unsupported),
              "unsupported: callback 0: has no Hessian and no Jacobian");
    std::vector<Real> hv(2, kStale);
    EXPECT_EQ(failure([&] { evaluation.product(lookup, point, hv); }, ErrorKind::Unsupported),
              "unsupported: callback 0: has no Hessian product, no Hessian and no Jacobian");
    expect_near(hv, std::vector(2, kStale), kExact);
}

TEST(EvaluationTest, SecondNegative)
{
    Env env;
    int status = -3;
    Model model = returning_model(status);
    const std::array<Index, 1> first{0};
    model.set_callback_hessian(0, first, first, returning);
    Evaluation evaluation(model, env.stream(), env.pool());
    const Lookup lookup(env.options());
    const std::vector<Real> x{1.0, 2.0};
    const std::vector<Real> w{1.0, 1.0};
    const Point point{.x = x, .w = w, .v = x};
    std::vector<Real> h(1);
    EXPECT_EQ(failure([&] { evaluation.hessian(lookup, point, h); }, ErrorKind::Callback),
              "callback: callback 0: Hessian returned -3");
    model.set_callback_hessian_product(0, returning);
    Evaluation rebuilt(model, env.stream(), env.pool());
    std::vector<Real> hv(2);
    EXPECT_EQ(failure([&] { rebuilt.product(lookup, point, hv); }, ErrorKind::Callback),
              "callback: callback 0: Hessian product returned -3");
}

TEST(EvaluationTest, SecondSizes)
{
    Env env;
    const Model model = merged();
    Evaluation evaluation(model, env.stream(), env.pool());
    const Lookup lookup(env.options());
    const std::vector<Real> one{1.0};
    const std::vector<Real> two{1.0, 1.0};
    std::vector<Real> h(3);
    EXPECT_EQ(refusal([&] { evaluation.hessian(lookup, {.x = kPoint, .w = one, .v = {}}, h); }),
              "invalid argument: argument 'w': size 1, not 2");
    std::vector<Real> small(2);
    EXPECT_EQ(refusal([&] { evaluation.hessian(lookup, {.x = kPoint, .w = two, .v = {}}, small); }),
              "invalid argument: argument 'h': size 2, not 3");
    std::vector<Real> hv(3);
    EXPECT_EQ(refusal([&] { evaluation.product(lookup, {.x = kPoint, .w = two, .v = small}, hv); }),
              "invalid argument: argument 'v': size 2, not 3");
    EXPECT_EQ(
        refusal([&] { evaluation.product(lookup, {.x = kPoint, .w = two, .v = kPoint}, small); }),
        "invalid argument: argument 'hv': size 2, not 3");
}
