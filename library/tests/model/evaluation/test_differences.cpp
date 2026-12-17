#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/events/event.hpp"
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
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace
{

using biyos::Differences;
using biyos::Env;
using biyos::ErrorKind;
using biyos::Evaluation;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Index;
using biyos::Lookup;
using biyos::Lower;
using biyos::Model;
using biyos::Offset;
using biyos::Option;
using biyos::Pattern;
using biyos::Real;
using biyos::Request;
using biyos::Routine;
using biyos::VariableKind;
using biyos::widest;
using biyos::test::failure;
using Dense = std::vector<std::vector<Real>>;

constexpr std::size_t kVariables = 4;
constexpr std::size_t kFunctions = 3;
constexpr Real kExact = 1e-13;
constexpr Real kForward = 1e-6;
constexpr Real kCentral = 1e-9;
constexpr int kStray = -9;
constexpr Real kMarker = 7.0;
const std::vector<Real> kPoint{0.4, -0.3, 0.9, 0.7};
const std::vector<Real> kWide{1.5, -0.3, 1.2, 0.7};
const std::array kPoints{kPoint, kWide};
const std::vector<Real> kWeights{0.8, -1.1, 1.6};
const std::vector<Real> kDirection{0.5, -0.8, 1.3, -0.6};
const std::vector<Index> kCovered{0, 2};
const std::vector<Index> kRead{0, 2, 3};
const std::vector<Index> kJacobianRows{0, 0, 0, 2, 2};
const std::vector<Index> kJacobianColumns{0, 2, 3, 0, 3};
const std::vector<Index> kHessianRows{0, 0, 0, 2, 3};
const std::vector<Index> kHessianColumns{0, 2, 3, 2, 3};
const std::vector<Index> kNone;

struct Slots
{
    std::array<std::size_t, 3> at;
    int status;
    int evaluations;
};

struct Inputs
{
    Real a;
    Real c;
    Real d;
    Real e;
};

struct Given
{
    bool listed;
    bool gradient;
    bool hessian;
};

Inputs inputs_of(const Request &request, void *data)
{
    const auto &slots = *static_cast<const Slots *>(data);
    const Real a = request.x[slots.at[0]];
    const Real d = request.x[slots.at[2]];
    return {.a = a, .c = request.x[slots.at[1]], .d = d, .e = std::exp(a * d)};
}

bool weighted(const Request &request)
{
    return !request.w.empty() || !request.v.empty();
}

int user_values(const Request &request, std::span<Real> out, void *data)
{
    if (weighted(request))
    {
        return kStray;
    }
    auto &slots = *static_cast<Slots *>(data);
    ++slots.evaluations;
    const Inputs in = inputs_of(request, data);
    out[0] = in.a * std::sin(in.c) + in.d * in.d;
    out[1] = in.e;
    return slots.status;
}

int user_gradients(const Request &request, std::span<Real> out, void *data)
{
    if (weighted(request))
    {
        return kStray;
    }
    const Inputs in = inputs_of(request, data);
    out[0] = std::sin(in.c);
    out[1] = in.a * std::cos(in.c);
    out[2] = 2.0 * in.d;
    out[3] = in.d * in.e;
    out[4] = in.a * in.e;
    return static_cast<const Slots *>(data)->status;
}

int user_hessian(const Request &request, std::span<Real> out, void *data)
{
    const Inputs in = inputs_of(request, data);
    const Real first = request.w[0];
    const Real second = request.w[1];
    out[0] = second * in.d * in.d * in.e;
    out[1] = first * std::cos(in.c);
    out[2] = second * (in.e + in.a * in.d * in.e);
    out[3] = -first * in.a * std::sin(in.c);
    out[4] = 2.0 * first + second * in.a * in.a * in.e;
    return 0;
}

int user_product(const Request &, std::span<Real> out, void *)
{
    std::ranges::fill(out, kMarker);
    return 0;
}

Offset unary(Model &model, int code, Offset child)
{
    const std::array children{child};
    return model.add_node(code, children, {});
}

Offset product(Model &model, Offset left, Offset right)
{
    const std::array factors{left, right};
    return model.add_node(BIYOS_OP_PROD, factors, std::array{1.0});
}

Offset sum(Model &model, Offset left, Offset right)
{
    const std::array terms{left, right};
    return model.add_node(BIYOS_OP_SUM, terms, std::array{0.0, 1.0, 1.0});
}

Offset variable(Model &model, Index index)
{
    return model.add_variable_node(index);
}

Model frame()
{
    Model model;
    model.add_variables(std::vector(kVariables, widest(VariableKind::Continuous)));
    model.add_functions(std::vector{0.5, 0.0, -1.0},
                        std::vector<Offset>{0, 1, 1, 1},
                        {{.variable = 1, .coefficient = 1.5}});
    return model;
}

Offset wave(Model &model)
{
    return product(model,
                   unary(model, BIYOS_OP_EXP, variable(model, 1)),
                   unary(model, BIYOS_OP_SIN, variable(model, 2)));
}

Model expressed()
{
    Model model = frame();
    const Offset first =
        product(model, variable(model, 0), unary(model, BIYOS_OP_SIN, variable(model, 2)));
    const Offset rise =
        unary(model, BIYOS_OP_EXP, product(model, variable(model, 0), variable(model, 3)));
    const Offset last = sum(model, rise, unary(model, BIYOS_OP_SIN, variable(model, 1)));
    const std::array nodes{first, wave(model), last};
    model.attach_expressions(std::vector<Index>{0, 1, 2}, nodes);
    model.add_quadratic_terms(std::vector<Index>{0},
                              std::vector<Offset>{0, 1},
                              {{.row = 3, .column = 3, .coefficient = 1.0}});
    return model;
}

Model waved()
{
    Model model = frame();
    const std::array nodes{wave(model), unary(model, BIYOS_OP_SIN, variable(model, 1))};
    model.attach_expressions(std::vector<Index>{1, 2}, nodes);
    return model;
}

Model coded(const Given &given, Slots &slots)
{
    Model model = waved();
    slots.at =
        given.listed ? std::array<std::size_t, 3>{0, 1, 2} : std::array<std::size_t, 3>{0, 2, 3};
    const Index callback = given.listed ? model.add_callback(kCovered, kRead, &slots)
                                        : model.add_callback(kCovered, &slots);
    model.set_callback_function(callback, user_values);
    if (given.gradient)
    {
        model.set_callback_jacobian(callback, kJacobianRows, kJacobianColumns, user_gradients);
    }
    if (given.hessian)
    {
        model.set_callback_hessian(callback, kHessianRows, kHessianColumns, user_hessian);
    }
    return model;
}

class Probe
{
  public:
    explicit Probe(Model model, Differences differences = Differences::Forward, int threads = 1)
        : model_(std::move(model)), evaluation_(model_, env_.stream(), env_.pool())
    {
        env_.options().set_int(Option::Differences, static_cast<int>(differences));
        env_.options().set_int(Option::Threads, threads);
    }

    Dense jacobian(const std::vector<Real> &x)
    {
        const Pattern &pattern = evaluation_.jacobian_pattern();
        std::vector<Real> g(pattern.variables.size());
        evaluation_.jacobian(lookup(), x, g);
        Dense dense(kFunctions, std::vector<Real>(kVariables, 0.0));
        for (std::size_t row = 0; row < kFunctions; ++row)
        {
            for (auto p = to_size(pattern.starts[row]); p < to_size(pattern.starts[row + 1]); ++p)
            {
                dense[row][to_size(pattern.variables[p])] = g[p];
            }
        }
        return dense;
    }

    Dense hessian(const std::vector<Real> &x = kPoint)
    {
        const Lower &lower = evaluation_.hessian_pattern();
        std::vector<Real> h(lower.rows.size());
        evaluation_.hessian(lookup(), {.x = x, .w = kWeights, .v = {}}, h);
        Dense dense(kVariables, std::vector<Real>(kVariables, 0.0));
        for (std::size_t column = 0; column + 1 < lower.starts.size(); ++column)
        {
            for (auto p = to_size(lower.starts[column]); p < to_size(lower.starts[column + 1]); ++p)
            {
                const auto row = to_size(lower.rows[p]);
                dense[row][column] = h[p];
                dense[column][row] = h[p];
            }
        }
        return dense;
    }

    std::vector<Real> product(const std::vector<Real> &v)
    {
        std::vector<Real> hv(kVariables);
        evaluation_.product(lookup(), {.x = kPoint, .w = kWeights, .v = v}, hv);
        return hv;
    }

    Env &env() noexcept { return env_; }
    Evaluation &evaluation() noexcept { return evaluation_; }
    Lookup lookup() const { return Lookup(env_.options()); }

  private:
    static std::size_t to_size(Offset value) { return static_cast<std::size_t>(value); }

    Env env_;
    Model model_;
    Evaluation evaluation_;
};

void expect_close(const Dense &found, const Dense &wanted, Real tolerance)
{
    for (std::size_t row = 0; row < wanted.size(); ++row)
    {
        for (std::size_t column = 0; column < wanted[row].size(); ++column)
        {
            const Real scale = (std::max)(1.0, std::abs(wanted[row][column]));
            EXPECT_NEAR(found[row][column], wanted[row][column], tolerance * scale)
                << "entry " << row << ", " << column;
        }
    }
}

void expect_close(const std::vector<Real> &found, const std::vector<Real> &wanted, Real tolerance)
{
    expect_close(Dense{found}, Dense{wanted}, tolerance);
}

std::vector<std::uint64_t> bits_of(const Dense &dense)
{
    std::vector<std::uint64_t> bits;
    for (const std::vector<Real> &row : dense)
    {
        for (const Real value : row)
        {
            bits.push_back(std::bit_cast<std::uint64_t>(value));
        }
    }
    return bits;
}

Real tolerance_of(Differences differences)
{
    return differences == Differences::Central ? kCentral : kForward;
}

std::vector<Event> messages(Env &env, const Model &model)
{
    std::vector<Event> events;
    const auto keep = [&events](const Event &event) { events.push_back(event); };
    env.events().add_hook(EventKind::Message, EventLevel::Info, keep);
    const Evaluation evaluation(model, env.stream(), env.pool());
    return events;
}

constexpr std::array kSchemes{Differences::Forward, Differences::Central};
constexpr std::array kLayouts{false, true};

TEST(DifferenceTest, Exact)
{
    Slots slots{.at = {}, .status = 0, .evaluations = 0};
    Probe reference(coded({.listed = true, .gradient = true, .hessian = true}, slots));
    Probe expression(expressed());
    expect_close(reference.jacobian(kPoint), expression.jacobian(kPoint), kExact);
    expect_close(reference.hessian(), expression.hessian(), kExact);
    expect_close(reference.product(kDirection), expression.product(kDirection), kExact);
}

TEST(DifferenceTest, Jacobian)
{
    Probe expression(expressed());
    for (const Differences scheme : kSchemes)
    {
        for (const bool listed : kLayouts)
        {
            Slots slots{.at = {}, .status = 0, .evaluations = 0};
            Probe probe(coded({.listed = listed, .gradient = false, .hessian = false}, slots),
                        scheme);
            for (const std::vector<Real> &x : kPoints)
            {
                expect_close(probe.jacobian(x), expression.jacobian(x), tolerance_of(scheme));
            }
        }
    }
}

TEST(DifferenceTest, Hessian)
{
    Probe expression(expressed());
    for (const Differences scheme : kSchemes)
    {
        for (const bool listed : kLayouts)
        {
            Slots slots{.at = {}, .status = 0, .evaluations = 0};
            Probe probe(coded({.listed = listed, .gradient = true, .hessian = false}, slots),
                        scheme);
            for (const std::vector<Real> &x : kPoints)
            {
                expect_close(probe.hessian(x), expression.hessian(x), tolerance_of(scheme));
            }
        }
    }
}

TEST(DifferenceTest, Product)
{
    Probe expression(expressed());
    const std::vector<Real> wanted = expression.product(kDirection);
    for (const Differences scheme : kSchemes)
    {
        for (const bool listed : kLayouts)
        {
            Slots slots{.at = {}, .status = 0, .evaluations = 0};
            Probe probe(coded({.listed = listed, .gradient = true, .hessian = false}, slots),
                        scheme);
            expect_close(probe.product(kDirection), wanted, tolerance_of(scheme));
        }
    }
}

TEST(DifferenceTest, Zero)
{
    Slots slots{.at = {}, .status = 0, .evaluations = 0};
    Probe probe(coded({.listed = true, .gradient = true, .hessian = false}, slots));
    Probe expression(expressed());
    const std::vector<Real> zero(kVariables, 0.0);
    probe.product(kDirection);
    expect_close(probe.product(zero), expression.product(zero), kExact);
    const std::vector<Real> falling{-0.5, -0.8, -1.3, -0.6};
    expect_close(probe.product(falling), expression.product(falling), kForward);
}

TEST(DifferenceTest, Given)
{
    Slots slots{.at = {}, .status = 0, .evaluations = 0};
    Probe probe(coded({.listed = true, .gradient = true, .hessian = true}, slots));
    Probe expression(expressed());
    expect_close(probe.product(kDirection), expression.product(kDirection), kExact);
}

TEST(DifferenceTest, Patterns)
{
    Slots slots{.at = {}, .status = 0, .evaluations = 0};
    Probe listed(coded({.listed = true, .gradient = false, .hessian = false}, slots));
    EXPECT_EQ(listed.evaluation().jacobian_pattern().variables.size(), 4U + 2U + 4U);
    Probe dense(coded({.listed = false, .gradient = true, .hessian = false}, slots));
    EXPECT_EQ(dense.evaluation().hessian_pattern().rows.size(), kVariables * (kVariables + 1) / 2);
    const Lower &lower = listed.evaluation().hessian_pattern();
    for (const Index row : lower.rows)
    {
        EXPECT_TRUE(row == 1 || row == 2) << row;
    }
}

TEST(DifferenceTest, Sparse)
{
    Probe expression(expressed());
    const std::vector<Real> wanted = expression.product(kDirection);
    for (const Differences scheme : kSchemes)
    {
        Slots slots{.at = {}, .status = 0, .evaluations = 0};
        Model values = coded({.listed = false, .gradient = false, .hessian = false}, slots);
        values.set_callback_jacobian(0, kJacobianRows, kJacobianColumns, Routine{});
        Probe first(std::move(values), scheme);
        expect_close(first.jacobian(kPoint), expression.jacobian(kPoint), tolerance_of(scheme));
        Model gradients = coded({.listed = false, .gradient = true, .hessian = false}, slots);
        gradients.set_callback_hessian(0, kHessianRows, kHessianColumns, Routine{});
        Probe second(std::move(gradients), scheme);
        expect_close(second.hessian(), expression.hessian(), tolerance_of(scheme));
        expect_close(second.product(kDirection), wanted, tolerance_of(scheme));
    }
}

void expect_flat(Model model, const Slots &slots)
{
    model.set_callback_jacobian(0, kNone, kNone, Routine{});
    Env env;
    EXPECT_TRUE(messages(env, model).empty());
    Probe probe(std::move(model));
    Probe bare(waved());
    EXPECT_EQ(probe.evaluation().jacobian_pattern().variables,
              bare.evaluation().jacobian_pattern().variables);
    EXPECT_EQ(bits_of(probe.jacobian(kPoint)), bits_of(bare.jacobian(kPoint)));
    EXPECT_EQ(slots.evaluations, 0);
}

void expect_zero(Model model, const Slots &slots)
{
    model.set_callback_hessian(0, kNone, kNone, Routine{});
    Env env;
    EXPECT_TRUE(messages(env, model).empty());
    Probe probe(std::move(model));
    Probe bare(waved());
    EXPECT_EQ(bits_of(probe.hessian()), bits_of(bare.hessian()));
    EXPECT_EQ(bits_of(Dense{probe.product(kDirection)}), bits_of(Dense{bare.product(kDirection)}));
    EXPECT_EQ(slots.evaluations, 0);
}

TEST(DifferenceTest, Empty)
{
    Slots slots{.at = {}, .status = 0, .evaluations = 0};
    const Model values = coded({.listed = false, .gradient = false, .hessian = false}, slots);
    expect_flat(values, slots);
    Model unread = waved();
    unread.add_callback(kCovered, &slots);
    expect_flat(unread, slots);
    unread.set_callback_jacobian(0, kNone, kNone, Routine{});
    expect_zero(unread, slots);
    expect_zero(coded({.listed = false, .gradient = true, .hessian = false}, slots), slots);
}

TEST(DifferenceTest, Supplied)
{
    Slots slots{.at = {}, .status = 0, .evaluations = 0};
    Model model = coded({.listed = false, .gradient = true, .hessian = false}, slots);
    model.set_callback_hessian_product(0, user_product);
    Probe probe(std::move(model));
    Probe bare(waved());
    std::vector<Real> wanted = bare.product(kDirection);
    for (Real &value : wanted)
    {
        value += kMarker;
    }
    EXPECT_EQ(bits_of(Dense{probe.product(kDirection)}), bits_of(Dense{wanted}));
}

TEST(DifferenceTest, Refused)
{
    Slots slots{.at = {}, .status = 0, .evaluations = 0};
    Model model = coded({.listed = false, .gradient = false, .hessian = false}, slots);
    model.set_callback_hessian(0, kHessianRows, kHessianColumns, Routine{});
    Probe probe(std::move(model));
    EXPECT_EQ(failure([&] { probe.hessian(); }, ErrorKind::Unsupported),
              "unsupported: callback 0: has no Hessian and no Jacobian");
    EXPECT_EQ(failure([&] { probe.product(kDirection); }, ErrorKind::Unsupported),
              "unsupported: callback 0: has no Hessian product, no Hessian and no Jacobian");
    EXPECT_EQ(slots.evaluations, 0);
}

TEST(DifferenceTest, Negative)
{
    Slots slots{.at = {}, .status = -4, .evaluations = 0};
    Probe probe(coded({.listed = true, .gradient = true, .hessian = false}, slots));
    EXPECT_EQ(failure([&] { probe.hessian(); }, ErrorKind::Callback),
              "callback: callback 0: Jacobian returned -4 for finite differences");
}

TEST(DifferenceTest, Overflow)
{
    Slots slots{.at = {}, .status = 0, .evaluations = 0};
    Probe probe(coded({.listed = true, .gradient = false, .hessian = false}, slots));
    const std::vector<Real> large(kVariables, 30.0);
    EXPECT_EQ(failure([&] { probe.jacobian(large); }, ErrorKind::Callback),
              "callback: callback 0: check 'finite output' failed: function output 1 is inf");
}

TEST(DifferenceTest, Positive)
{
    Slots slots{.at = {}, .status = 2, .evaluations = 0};
    Probe probe(coded({.listed = true, .gradient = true, .hessian = false}, slots));
    const Dense hessian = probe.hessian();
    EXPECT_TRUE(std::isnan(hessian[0][0]));
    EXPECT_TRUE(std::isnan(hessian[0][2]));
    EXPECT_FALSE(std::isnan(hessian[1][1]));
    const std::vector<Real> hv = probe.product(kDirection);
    EXPECT_TRUE(std::isnan(hv[0]));
    EXPECT_FALSE(std::isnan(hv[1]));
    Probe values(coded({.listed = true, .gradient = false, .hessian = false}, slots));
    const Dense jacobian = values.jacobian(kPoint);
    EXPECT_TRUE(std::isnan(jacobian[0][0]));
    EXPECT_FALSE(std::isnan(jacobian[1][1]));
}

TEST(DifferenceTest, Tiny)
{
    Slots slots{.at = {}, .status = 0, .evaluations = 0};
    Probe probe(coded({.listed = true, .gradient = true, .hessian = false}, slots));
    const std::vector<Real> hv = probe.product({1e-320, 0.0, 0.0, 0.0});
    EXPECT_TRUE(std::isnan(hv[0]));
    EXPECT_FALSE(std::isnan(hv[1]));
}

TEST(DifferenceTest, Threads)
{
    for (const Differences scheme : kSchemes)
    {
        Slots slots{.at = {}, .status = 0, .evaluations = 0};
        Probe one(coded({.listed = true, .gradient = false, .hessian = false}, slots), scheme, 1);
        Probe four(coded({.listed = true, .gradient = false, .hessian = false}, slots), scheme, 4);
        EXPECT_EQ(bits_of(one.jacobian(kPoint)), bits_of(four.jacobian(kPoint)));
        Slots second{.at = {}, .status = 0, .evaluations = 0};
        Probe left(coded({.listed = false, .gradient = true, .hessian = false}, second), scheme, 1);
        Probe right(coded({.listed = false, .gradient = true, .hessian = false}, second),
                    scheme,
                    4);
        EXPECT_EQ(bits_of(left.hessian()), bits_of(right.hessian()));
        EXPECT_EQ(bits_of(Dense{left.product(kDirection)}),
                  bits_of(Dense{right.product(kDirection)}));
    }
}

TEST(DifferenceTest, Messages)
{
    Slots slots{.at = {}, .status = 0, .evaluations = 0};
    Env listed;
    const std::vector<Event> quiet =
        messages(listed, coded({.listed = true, .gradient = false, .hessian = false}, slots));
    ASSERT_EQ(quiet.size(), 1U);
    EXPECT_EQ(quiet[0].level, EventLevel::Info);
    EXPECT_EQ(quiet[0].module, "model");
    EXPECT_EQ(quiet[0].text, "callback 0: Jacobian by differences in 3 groups");
    Env dense;
    const std::vector<Event> loud =
        messages(dense, coded({.listed = false, .gradient = true, .hessian = false}, slots));
    ASSERT_EQ(loud.size(), 2U);
    EXPECT_EQ(loud[0].text, "callback 0: Hessian by differences in 4 groups");
    EXPECT_EQ(loud[1].level, EventLevel::Warning);
    EXPECT_EQ(loud[1].text,
              "callback 0: dense Hessian by differences over every variable; listing the "
              "variables it reads narrows it");
    Model bare = frame();
    bare.add_callback(kCovered, kRead, &slots);
    Env silent;
    EXPECT_TRUE(messages(silent, bare).empty());
}

std::vector<std::string> texts(const Model &model)
{
    Env env;
    std::vector<std::string> found;
    for (const Event &event : messages(env, model))
    {
        found.push_back(event.text);
    }
    return found;
}

TEST(DifferenceTest, Narrowed)
{
    Slots slots{.at = {}, .status = 0, .evaluations = 0};
    Model block = coded({.listed = false, .gradient = false, .hessian = false}, slots);
    const std::vector<std::string> warned = texts(block);
    ASSERT_EQ(warned.size(), 2U);
    EXPECT_EQ(warned[0], "callback 0: Jacobian by differences in 4 groups");
    block.set_callback_jacobian(0, kJacobianRows, kJacobianColumns, Routine{});
    const std::vector<std::string> given{"callback 0: Jacobian by differences in 3 groups"};
    EXPECT_EQ(texts(block), given);
    Model gradients = coded({.listed = false, .gradient = true, .hessian = false}, slots);
    gradients.set_callback_hessian(0, kHessianRows, kHessianColumns, Routine{});
    const std::vector<std::string> colored{"callback 0: Hessian by differences in 2 groups"};
    EXPECT_EQ(texts(gradients), colored);
    const Model listed = coded({.listed = true, .gradient = true, .hessian = false}, slots);
    EXPECT_EQ(texts(listed).size(), 1U);
    Model unread = waved();
    unread.add_callback(kCovered, &slots);
    unread.set_callback_jacobian(0, kJacobianRows, kJacobianColumns, Routine{});
    EXPECT_TRUE(texts(unread).empty());
}

}
