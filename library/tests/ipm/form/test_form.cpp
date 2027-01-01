#include "cones/kinds.hpp"
#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/block.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/layout.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/form/relaxation.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "problems.hpp"
#include "quadratic.hpp"
#include "shaped.hpp"
#include "spans.hpp"
#include "standing.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <functional>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <vector>

namespace
{

using biyos::Band;
using biyos::ConeKind;
using biyos::Env;
using biyos::Error;
using biyos::ErrorKind;
using biyos::identical;
using biyos::Index;
using biyos::kExactBand;
using biyos::kInfinity;
using biyos::kLargest;
using biyos::kTiniest;
using biyos::Lookup;
using biyos::Offset;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::Tolerances;
using biyos::ipm::Carrier;
using biyos::ipm::Conic;
using biyos::ipm::Form;
using biyos::ipm::kNone;
using biyos::ipm::Pressure;
using biyos::ipm::Problem;
using biyos::ipm::reduce;
using biyos::ipm::Relaxed;
using biyos::ipm::relaxed_lower;
using biyos::ipm::relaxed_upper;
using biyos::ipm::select;
using biyos::ipm::Selection;
using biyos::ipm::Slice;
using biyos::ipm::Standing;
using biyos::ipm::Values;
using biyos::linalg::Columns;
using biyos::linalg::Pattern;
using biyos::test::Bound;
using biyos::test::concave;
using biyos::test::cone;
using biyos::test::expect_same;
using biyos::test::Function;
using biyos::test::kStanding;
using biyos::test::Quadratic;
using biyos::test::Row;
using biyos::test::Shaped;
using biyos::test::Spans;
using biyos::test::spans;
using biyos::test::tables;

Quadratic sample()
{
    const Function objective{.linear = {1.0, 2.0, 3.0},
                             .quadratic = {2.0, 1.0, 0.0, 1.0, 4.0, 5.0, 0.0, 5.0, 6.0}};
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 1.0},
                                       {.lower = 2.0, .upper = 2.0},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{
        {.function = {.linear = {1.0, 1.0, 1.0}, .quadratic = {}},
         .bound = {.lower = 3.0, .upper = 3.0}},
        {.function = {.linear = {1.0, 0.0, -1.0}, .quadratic = {}},
         .bound = {.lower = -1.0, .upper = kInfinity}},
        {.function = {.linear = {0.0, 1.0, 0.0},
                      .quadratic = {0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0}},
         .bound = {.lower = -kInfinity, .upper = 4.0}}};
    return {objective, variables, rows};
}

Quadratic bounded(const std::vector<Bound> &variables)
{
    const Function objective{.linear = std::vector<Real>(variables.size()), .quadratic = {}};
    return {objective, variables, {}};
}

void box(Shaped &shaped)
{
    shaped.size = {.variables = 3, .rows = 1};
    shaped.lower = {0.0, 2.0, -kInfinity};
    shaped.upper = {1.0, 2.0, 1.0};
    shaped.own = std::vector<Band>(3);
    shaped.columns = Columns(1, {0, 0, 0, 0}, {});
    shaped.triangle = Pattern(3, {0, 1, 2, 3}, {0, 1, 2});
}

constexpr unsigned kSeed = 31;
constexpr int kDraws = 8;
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr std::array kInside{0.5, 0.0};

Conic single(Carrier carrier, Index index, Real sign = 1.0, Real offset = 0.0)
{
    return {.kind = ConeKind::SecondOrder,
            .parameters = {},
            .members = {{.carrier = carrier, .index = index, .sign = sign, .offset = offset}}};
}

void expect_slice(const Slice &slice,
                  const std::vector<Index> &columns,
                  const std::vector<Real> &signs,
                  const std::vector<Real> &offsets)
{
    EXPECT_EQ(slice.selection.columns, columns);
    EXPECT_EQ(slice.selection.signs, signs);
    EXPECT_EQ(slice.selection.offsets, offsets);
}

std::vector<Real> copied(std::span<const Real> values)
{
    return {values.begin(), values.end()};
}

std::vector<Real> drawn(std::mt19937 &generator, std::size_t size)
{
    std::uniform_real_distribution<Real> uniform(-2.0, 2.0);
    std::vector<Real> values(size);
    for (Real &value : values)
    {
        value = uniform(generator);
    }
    return values;
}

std::vector<Real> selected(const Selection &selection,
                           const std::vector<Real> &x,
                           const std::vector<Real> &s)
{
    std::vector<Real> u(selection.columns.size());
    select(selection, x, s, u);
    return u;
}

void expect_close(const std::vector<Real> &actual, const std::vector<Real> &expected)
{
    ASSERT_EQ(actual.size(), expected.size());
    for (std::size_t i = 0; i < actual.size(); ++i)
    {
        EXPECT_DOUBLE_EQ(actual[i], expected[i]) << "at " << i;
    }
}

class FormTest : public testing::Test
{
  protected:
    Form form(Problem &problem) { return Form::build(problem, Lookup(options), timing); }

    std::optional<ErrorKind> refused(const std::function<void(Shaped &)> &breaks)
    {
        Shaped shaped;
        breaks(shaped);
        try
        {
            form(shaped);
        }
        catch (const Error &error)
        {
            return error.kind();
        }
        return std::nullopt;
    }

    Env env;
    Options options{env};
    TimingTree tree;
    Timing timing{env.stream(), tree};
};

}

TEST_F(FormTest, Rows)
{
    Quadratic problem = sample();
    const Form built = form(problem);
    EXPECT_EQ(built.counts().rows, 3);
    EXPECT_EQ(built.counts().slacks, 2);
    EXPECT_EQ(built.layout().rows.members, (std::vector<Index>{1, 2}));
    EXPECT_EQ(built.layout().rows.slots, (std::vector<Index>{kNone, 0, 1}));
    EXPECT_EQ(built.jacobian_pattern().height(), 3);
}

TEST_F(FormTest, Fixed)
{
    Quadratic problem = sample();
    const Form built = form(problem);
    EXPECT_EQ(built.counts().variables, 2);
    EXPECT_EQ(built.layout().variables.members, (std::vector<Index>{0, 2}));
    EXPECT_EQ(built.layout().variables.slots, (std::vector<Index>{0, kNone, 1}));
    const Columns &jacobian = built.jacobian_pattern();
    EXPECT_EQ(jacobian.width(), 2);
    EXPECT_EQ(std::vector<Offset>(jacobian.starts().begin(), jacobian.starts().end()),
              (std::vector<Offset>{0, 3, 6}));
    EXPECT_EQ(std::vector<Index>(jacobian.rows().begin(), jacobian.rows().end()),
              (std::vector<Index>{0, 1, 2, 0, 1, 2}));
    const Pattern &hessian = built.hessian_pattern();
    EXPECT_EQ(hessian.size(), 2);
    EXPECT_EQ(std::vector<Offset>(hessian.starts().begin(), hessian.starts().end()),
              (std::vector<Offset>{0, 2, 3}));
    EXPECT_EQ(std::vector<Index>(hessian.rows().begin(), hessian.rows().end()),
              (std::vector<Index>{0, 1, 1}));
}

TEST_F(FormTest, Kept)
{
    const Function objective{.linear = {1.0, 2.0}, .quadratic = {2.0, 1.0, 1.0, 4.0}};
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 1.0},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    Quadratic problem(objective, variables, {});
    Form built = form(problem);
    EXPECT_EQ(&built.hessian_pattern(), &problem.hessian_pattern());
    const std::vector<Real> x{0.5, 1.5};
    std::vector<Real> reduced(3);
    std::vector<Real> full(3);
    built.hessian_at(x, 0.5, {}, reduced);
    problem.hessian(x, 0.5, {}, full);
    EXPECT_EQ(reduced, full);
}

TEST_F(FormTest, Finite)
{
    Quadratic problem = sample();
    const Form built = form(problem);
    EXPECT_EQ(built.finite().x.lower, (std::vector<Index>{0}));
    EXPECT_EQ(built.finite().x.upper, (std::vector<Index>{0}));
    EXPECT_EQ(built.finite().s.lower, (std::vector<Index>{0}));
    EXPECT_EQ(built.finite().s.upper, (std::vector<Index>{1}));
}

TEST_F(FormTest, Values)
{
    Quadratic problem = sample();
    Form built = form(problem);
    Values values = built.values();
    const std::vector<Real> x{0.5, 1.5};
    built.evaluate(x, values, timing);
    EXPECT_EQ(values.objective, 40.0);
    EXPECT_EQ(values.gradient, (std::vector<Real>{4.0, 22.0}));
    EXPECT_EQ(values.rows, (std::vector<Real>{4.0, -1.0, 2.75}));
    EXPECT_EQ(values.jacobian, (std::vector<Real>{1.0, 1.0, 1.5, 1.0, -1.0, 0.5}));
    std::vector<Real> hessian(3);
    const std::vector<Real> weights{7.0, 8.0, 10.0};
    built.hessian(x, 0.5, weights, hessian, timing);
    EXPECT_EQ(hessian, (std::vector<Real>{1.0, 10.0, 3.0}));
}

TEST_F(FormTest, Partial)
{
    Quadratic problem = sample();
    Form built = form(problem);
    const std::vector<Real> x{0.5, 1.5};
    Values full = built.values();
    built.evaluate(x, full, timing);
    Values partial = built.values();
    partial.gradient.assign(partial.gradient.size(), -1.0);
    partial.jacobian.assign(partial.jacobian.size(), -1.0);
    TimingTree timed;
    built.values_at(x, partial, {env.stream(), timed});
    EXPECT_EQ(partial.objective, full.objective);
    EXPECT_EQ(partial.rows, full.rows);
    EXPECT_EQ(partial.gradient, std::vector<Real>(2, -1.0));
    EXPECT_EQ(partial.jacobian, std::vector<Real>(6, -1.0));
    EXPECT_EQ(spans(timed, TimingTree::kNone), (Spans{{"evaluate", 1}}));
    std::vector<Real> rows(3);
    EXPECT_EQ(built.trial_at(x, rows), full.objective);
    EXPECT_EQ(rows, full.rows);
}

TEST_F(FormTest, Parts)
{
    Quadratic problem = sample();
    Form built = form(problem);
    const std::vector<Real> x{0.5, 1.5};
    std::vector<Real> rows(3);
    std::vector<Real> jacobian(6);
    built.rows_at(x, rows);
    std::vector<Real> hessian(3);
    built.jacobian_at(x, jacobian);
    built.hessian_at(x, 0.5, std::vector<Real>{7.0, 8.0, 10.0}, hessian);
    EXPECT_EQ(rows, (std::vector<Real>{4.0, -1.0, 2.75}));
    EXPECT_EQ(jacobian, (std::vector<Real>{1.0, 1.0, 1.5, 1.0, -1.0, 0.5}));
    EXPECT_EQ(hessian, (std::vector<Real>{1.0, 10.0, 3.0}));
}

TEST_F(FormTest, Expand)
{
    Quadratic problem = sample();
    const Form built = form(problem);
    std::vector<Real> full(3);
    built.expand(std::vector<Real>{0.25, -4.0}, full);
    EXPECT_EQ(full, (std::vector<Real>{0.25, 2.0, -4.0}));
}

TEST_F(FormTest, Reduce)
{
    Quadratic problem = sample();
    const Form built = form(problem);
    std::vector<Real> reduced(2);
    reduce(built.layout().variables, std::vector<Real>{0.25, 2.0, -4.0}, reduced);
    EXPECT_EQ(reduced, (std::vector<Real>{0.25, -4.0}));
}

TEST_F(FormTest, Relaxed)
{
    const Band own{.absolute = 1e-3, .relative = 0.0};
    const Band relative{.absolute = 0.0, .relative = 1e-3};
    const std::vector<Bound> bounds{{.lower = 0.0, .upper = 1.0},
                                    {.lower = -1e6, .upper = 3e6},
                                    {.lower = 5.0, .upper = 9.0, .own = own},
                                    {.lower = 0.5, .upper = 0.75, .own = relative}};
    Quadratic problem = bounded(bounds);
    const Form built = form(problem);
    const auto &relaxed = built.relaxed().x;
    expect_close(relaxed.lower, {-1e-8, -1e6 - 1e-2, 5.0 - 1e-5, 0.5 - 1e-5});
    expect_close(relaxed.upper, {1.0 + 1e-8, 3e6 + 3e-2, 9.0 + 1e-5, 0.75 + 1e-5});
    const Tolerances tolerances{Lookup(options)};
    for (std::size_t j = 0; j < bounds.size(); ++j)
    {
        EXPECT_LT(relaxed.lower[j], bounds[j].lower);
        EXPECT_GT(relaxed.upper[j], bounds[j].upper);
        EXPECT_TRUE(tolerances.satisfies_lower(relaxed.lower[j], bounds[j].lower, bounds[j].own));
        EXPECT_TRUE(tolerances.satisfies_upper(relaxed.upper[j], bounds[j].upper, bounds[j].own));
    }
}

TEST_F(FormTest, Relaxation)
{
    const Band own{.absolute = 1e-3, .relative = 0.0};
    const Band relative{.absolute = 0.0, .relative = 1e-3};
    const std::vector<Bound> bounds{{.lower = -0.0, .upper = 1.0 / 3.0},
                                    {.lower = -1e6 / 7.0, .upper = 3e6},
                                    {.lower = 5.0, .upper = 9.0, .own = own},
                                    {.lower = -0.1, .upper = 0.7, .own = relative},
                                    {.lower = -kInfinity, .upper = kInfinity},
                                    {.lower = -kLargest, .upper = kLargest}};
    Quadratic problem = bounded(bounds);
    const Form built = form(problem);
    const auto &relaxed = built.relaxed().x;
    const Tolerances tolerances{Lookup(options)};
    ASSERT_EQ(relaxed.lower.size(), bounds.size());
    for (std::size_t j = 0; j < bounds.size(); ++j)
    {
        const Bound &bound = bounds[j];
        const Real lower = relaxed_lower(bound.lower, bound.own, tolerances);
        const Real upper = relaxed_upper(bound.upper, bound.own, tolerances);
        EXPECT_TRUE(identical(lower, relaxed.lower[j])) << "at " << j;
        EXPECT_TRUE(identical(upper, relaxed.upper[j])) << "at " << j;
    }
}

TEST_F(FormTest, Slacks)
{
    Quadratic problem = sample();
    const Form built = form(problem);
    expect_close(built.relaxed().s.lower, {-1.0 - 1e-8, -kInfinity});
    expect_close(built.relaxed().s.upper, {kInfinity, 4.0 + 4e-8});
}

TEST_F(FormTest, Spread)
{
    Quadratic problem = sample();
    const Form built = form(problem);
    const Form wide = built.spread(0.5, Lookup(options));
    EXPECT_EQ(built.layout().rows.slots, (std::vector<Index>{kNone, 0, 1}));
    EXPECT_EQ(wide.layout().rows.slots, (std::vector<Index>{0, 1, 2}));
    EXPECT_EQ(wide.layout().variables.slots, built.layout().variables.slots);
    expect_close(wide.relaxed().x.lower, {-5e-7, -kInfinity});
    expect_close(wide.relaxed().x.upper, {1.0 + 5e-7, kInfinity});
    expect_close(wide.relaxed().s.lower, {3.0 - 1.5e-6, -1.0 - 5e-7, -kInfinity});
    expect_close(wide.relaxed().s.upper, {3.0 + 1.5e-6, kInfinity, 4.0 + 2e-6});
    EXPECT_EQ(wide.original().rows.box.lower, built.original().rows.box.lower);
    EXPECT_EQ(wide.original().rows.box.upper, built.original().rows.box.upper);
}

TEST_F(FormTest, SpreadPinned)
{
    const Function objective{.linear = {0.0}, .quadratic = {}};
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity}};
    const Function function{.linear = {1.0}, .quadratic = {}};
    const std::vector<Row> rows{
        {.function = function, .bound = {.lower = 1.0, .upper = 1.0, .own = kExactBand}},
        {.function = function, .bound = {.lower = 1.0, .upper = 1.0}}};
    Quadratic problem{objective, variables, rows};
    const Form wide = form(problem).spread(0.5, Lookup(options));
    EXPECT_EQ(wide.layout().rows.slots, (std::vector<Index>{kNone, 0}));
    EXPECT_EQ(wide.relaxed().targets[0], 1.0);
}

TEST_F(FormTest, SpreadInner)
{
    Quadratic problem = sample();
    const Form outer = form(problem);
    Quadratic other = sample();
    const Form wide = outer.spread(0.5, Lookup(options));
    const Form inner = Form::build(other, wide, Lookup(options), timing);
    EXPECT_EQ(inner.layout().rows.slots, wide.layout().rows.slots);
    EXPECT_EQ(inner.layout().variables.slots, wide.layout().variables.slots);
    expect_close(inner.relaxed().s.lower, {3.0 - 3e-8, -1.0 - 1e-8, -kInfinity});
}

TEST_F(FormTest, Loosened)
{
    Quadratic problem = sample();
    Form built = form(problem);
    const Tolerances tolerances{Lookup(options)};
    const std::vector<Real> rows{3.0 + 1e-6, -1.0 - 5e-7, 4.0 + 5e-6};
    std::vector<Real> s{0.0, 1.0};
    EXPECT_TRUE(built.loosen(kInside, rows, s, tolerances));
    EXPECT_EQ(s, (std::vector<Real>{rows[1], 1.0}));
    const Relaxed &relaxed = built.relaxed();
    EXPECT_EQ(relaxed.targets[0], rows[0]);
    expect_close(relaxed.s.lower, {rows[1] - 1e-8, -kInfinity});
    expect_close(relaxed.s.upper, {kInfinity, 4.0 + 4e-8});
    EXPECT_EQ(built.original().rows.box.lower, (std::vector<Real>{3.0, -1.0, -kInfinity}));
    EXPECT_FALSE(built.loosen(kInside, rows, s, tolerances));
}

TEST_F(FormTest, Ranged)
{
    const Function objective{.linear = {0.0}, .quadratic = {}};
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity}};
    const Row ranged{.function = {.linear = {1.0}, .quadratic = {}},
                     .bound = {.lower = 0.0, .upper = 1.0}};
    Quadratic problem{objective, variables, std::vector<Row>(2, ranged)};
    Form built = form(problem);
    const std::vector<Real> rows{1.0 + 5e-7, -5e-7};
    std::vector<Real> s{0.5, 0.5};
    EXPECT_TRUE(built.loosen(std::vector<Real>{0.0}, rows, s, Tolerances(Lookup(options))));
    EXPECT_EQ(s, rows);
    expect_close(built.relaxed().s.lower, {-1e-8, -5.1e-7});
    expect_close(built.relaxed().s.upper, {1.0 + 5.1e-7, 1.0 + 1e-8});
}

TEST_F(FormTest, Near)
{
    Shaped shaped;
    box(shaped);
    Form built = form(shaped);
    const Relaxed before = built.relaxed();
    const Tolerances tolerances{Lookup(options)};
    const std::vector<Real> x{before.x.lower[0] + 2e-9, before.x.upper[1] - 2e-9};
    std::vector<Real> s{0.5};
    EXPECT_TRUE(built.loosen(x, std::vector<Real>{0.5}, s, tolerances));
    const Relaxed &relaxed = built.relaxed();
    expect_close(relaxed.x.lower, {x[0] - 1e-8, -kInfinity});
    expect_close(relaxed.x.upper, {before.x.upper[0], x[1] + 1e-8});
    EXPECT_EQ(relaxed.s.lower, before.s.lower);
    EXPECT_EQ(relaxed.s.upper, before.s.upper);
    EXPECT_EQ(s[0], 0.5);
    EXPECT_EQ(copied(shaped.held.lower), (std::vector<Real>{relaxed.x.lower[0], 2.0, -kInfinity}));
    EXPECT_EQ(copied(shaped.held.upper),
              (std::vector<Real>{relaxed.x.upper[0], 2.0, relaxed.x.upper[1]}));
    EXPECT_EQ(built.original().variables.box.lower, shaped.lower);
    EXPECT_EQ(built.original().variables.box.upper, shaped.upper);
    EXPECT_FALSE(built.loosen(x, std::vector<Real>{0.5}, s, tolerances));
}

TEST_F(FormTest, Edges)
{
    Shaped shaped;
    box(shaped);
    shaped.edges = {{.lower = 0.0}, {}, {.upper = 1.0}};
    Form built = form(shaped);
    expect_close(built.relaxed().x.lower, {0.0, -kInfinity});
    expect_close(built.relaxed().x.upper, {1.0 + 1e-8, 1.0});
    EXPECT_EQ(built.relaxed().x.lower[0], 0.0);
    EXPECT_EQ(built.relaxed().x.upper[1], 1.0);
    const Tolerances tolerances{Lookup(options)};
    std::vector<Real> s{0.5};
    const std::vector<Real> x{1e-12, 1.0 - 1e-12};
    EXPECT_FALSE(built.loosen(x, std::vector<Real>{0.5}, s, tolerances));
    const Form wide = built.spread(0.5, Lookup(options));
    EXPECT_EQ(wide.relaxed().x.lower[0], 0.0);
    EXPECT_EQ(wide.relaxed().x.upper[1], 1.0);
    expect_close(wide.relaxed().x.upper, {1.0 + 5e-7, 1.0});
}

TEST_F(FormTest, Capped)
{
    constexpr Real kEdge = 3e-7;
    Shaped shaped;
    box(shaped);
    shaped.edges = {{.lower = -kEdge}, {}, {.upper = 1.0 + kEdge}};
    Form built = form(shaped);
    const Tolerances tolerances{Lookup(options)};
    EXPECT_EQ(built.relaxed().x.lower[0], relaxed_lower(0.0, {}, tolerances));
    EXPECT_EQ(built.relaxed().x.upper[1], relaxed_upper(1.0, {}, tolerances));
    const Form wide = built.spread(0.5, Lookup(options));
    EXPECT_EQ(wide.relaxed().x.lower[0], -kEdge);
    EXPECT_EQ(wide.relaxed().x.upper[1], 1.0 + kEdge);
    std::vector<Real> s{0.5};
    const std::vector<Real> x{-0.999 * kEdge, 0.5};
    EXPECT_TRUE(built.loosen(x, std::vector<Real>{0.5}, s, tolerances));
    EXPECT_EQ(built.relaxed().x.lower[0], -kEdge);
}

TEST_F(FormTest, Tightened)
{
    Quadratic problem = sample();
    Form built = form(problem);
    const Tolerances tolerances{Lookup(options)};
    std::vector<Real> s{0.0, 1.0};
    ASSERT_TRUE(built.loosen(kInside, std::vector<Real>{3.0 + 1e-6, 0.0, 4.0}, s, tolerances));
    std::vector<Real> x{1.0 + 9e-9, 0.0};
    s = {-1.0 - 9e-9, 1.0};
    const std::vector<Real> net{-1e6, 0.0};
    const std::vector<Real> rows{1e6, 0.0};
    const std::vector<Real> lambda{-1e6, 0.0, 0.0};
    const Pressure pressure{.x = net, .s = rows, .lambda = lambda, .absorbed = 1e-4};
    const Relaxed before = built.relaxed();
    EXPECT_TRUE(built.tighten(x, s, pressure));
    const Relaxed &relaxed = built.relaxed();
    EXPECT_DOUBLE_EQ(relaxed.x.upper[0], 1.0 + 1e-10);
    EXPECT_EQ(relaxed.x.lower, before.x.lower);
    EXPECT_DOUBLE_EQ(relaxed.s.lower[0], -1.0 - 1e-10);
    EXPECT_EQ(relaxed.s.upper, before.s.upper);
    EXPECT_DOUBLE_EQ(relaxed.targets[0], 3.0 + 1e-10);
    EXPECT_LT(x[0], 1.0);
    EXPECT_GT(s[0], -1.0);
    EXPECT_EQ(x[1], 0.0);
    EXPECT_EQ(s[1], 1.0);
    const std::vector<Real> held = x;
    EXPECT_FALSE(built.tighten(x, s, {.x = net, .s = rows, .lambda = lambda, .absorbed = 2e-4}));
    EXPECT_EQ(x, held);
}

TEST_F(FormTest, TightenedNarrow)
{
    Quadratic problem = bounded({{.lower = 1.0, .upper = 1.0 + 1e-9}});
    Form built = form(problem);
    std::vector<Real> x{1.0 + 1e-8};
    const std::vector<Real> net{-1e6};
    EXPECT_TRUE(built.tighten(x, {}, {.x = net, .s = {}, .lambda = {}, .absorbed = 1e-5}));
    EXPECT_GT(x[0], built.relaxed().x.lower[0]);
    EXPECT_LT(x[0], built.relaxed().x.upper[0]);
}

TEST_F(FormTest, TightenedTold)
{
    Shaped shaped;
    box(shaped);
    Form built = form(shaped);
    std::vector<Real> x{0.5, 1.0};
    std::vector<Real> s{0.5};
    const std::vector<Real> net{0.0, -1e6};
    const std::vector<Real> none{0.0};
    EXPECT_TRUE(built.tighten(x, s, {.x = net, .s = none, .lambda = none, .absorbed = 1e-4}));
    EXPECT_EQ(shaped.held.upper[2], built.relaxed().x.upper[1]);
    EXPECT_DOUBLE_EQ(shaped.held.upper[2], 1.0 + 1e-10);
}

TEST_F(FormTest, Reset)
{
    Quadratic problem = sample();
    Form built = form(problem);
    const Form fresh = form(problem);
    std::vector<Real> s{0.0, 1.0};
    const std::vector<Real> x{1.0 + 8e-9, 0.0};
    const std::vector<Real> rows{3.0 + 1e-6, -1.0 - 5e-7, 4.0};
    ASSERT_TRUE(built.loosen(x, rows, s, Tolerances(Lookup(options))));
    ASSERT_NE(built.relaxed().x.upper, fresh.relaxed().x.upper);
    built.reset(Lookup(options));
    EXPECT_EQ(built.relaxed().x.lower, fresh.relaxed().x.lower);
    EXPECT_EQ(built.relaxed().x.upper, fresh.relaxed().x.upper);
    EXPECT_EQ(built.relaxed().targets, fresh.relaxed().targets);
    EXPECT_EQ(built.relaxed().s.lower, fresh.relaxed().s.lower);
    EXPECT_EQ(built.relaxed().s.upper, fresh.relaxed().s.upper);
}

TEST_F(FormTest, Adopted)
{
    Quadratic problem = sample();
    Form outer = form(problem);
    Form inner = form(problem);
    const std::vector<Real> x{1.0 + 8e-9, 0.0};
    std::vector<Real> s{0.0, 1.0};
    const std::vector<Real> rows{3.0 + 1e-6, -1.0 - 5e-7, 4.0};
    ASSERT_TRUE(outer.loosen(x, rows, s, Tolerances(Lookup(options))));
    inner.adopt(outer);
    EXPECT_GT(outer.relaxed().x.upper[0], x[0]);
    EXPECT_EQ(inner.relaxed().x.lower, outer.relaxed().x.lower);
    EXPECT_EQ(inner.relaxed().x.upper, outer.relaxed().x.upper);
    EXPECT_EQ(inner.relaxed().targets, outer.relaxed().targets);
    EXPECT_EQ(inner.relaxed().s.lower, outer.relaxed().s.lower);
    EXPECT_EQ(inner.relaxed().s.upper, outer.relaxed().s.upper);
}

TEST_F(FormTest, Told)
{
    Shaped first;
    Shaped second;
    box(first);
    box(second);
    Form outer = form(first);
    Form inner = form(second);
    std::vector<Real> s{0.5};
    const Tolerances tolerances{Lookup(options)};
    ASSERT_TRUE(outer.loosen(std::vector<Real>{0.0, 1.0 + 8e-9}, s, s, tolerances));
    inner.adopt(outer);
    EXPECT_EQ(copied(second.held.lower), copied(first.held.lower));
    EXPECT_EQ(copied(second.held.upper), copied(first.held.upper));
}

TEST_F(FormTest, Settled)
{
    Quadratic problem = sample();
    Form built = form(problem);
    const Relaxed before = built.relaxed();
    const Tolerances tolerances{Lookup(options)};
    std::vector<Real> s{0.0, 1.0};
    EXPECT_FALSE(built.loosen(kInside, std::vector<Real>{3.0, -1.0, 4.0}, s, tolerances));
    EXPECT_EQ(s, (std::vector<Real>{0.0, 1.0}));
    EXPECT_EQ(built.relaxed().targets, before.targets);
    EXPECT_EQ(built.relaxed().s.lower, before.s.lower);
    EXPECT_EQ(built.relaxed().s.upper, before.s.upper);
    Quadratic rowless = bounded({{.lower = 0.0, .upper = 1.0}});
    EXPECT_FALSE(form(rowless).loosen(std::vector<Real>{0.5}, {}, {}, tolerances));
}

TEST_F(FormTest, Infinite)
{
    Quadratic problem = sample();
    const Form built = form(problem);
    EXPECT_EQ(built.relaxed().x.lower[1], -kInfinity);
    EXPECT_EQ(built.relaxed().x.upper[1], kInfinity);
}

TEST_F(FormTest, Huge)
{
    const std::vector<Bound> bounds{{.lower = -kLargest, .upper = kLargest},
                                    {.lower = -1e300, .upper = 1e300}};
    Quadratic problem = bounded(bounds);
    const Form built = form(problem);
    const auto &relaxed = built.relaxed().x;
    expect_close(relaxed.lower, {-kLargest, -1e300 * (1.0 + 1e-8)});
    expect_close(relaxed.upper, {kLargest, 1e300 * (1.0 + 1e-8)});
    EXPECT_EQ(relaxed.lower[0], -kLargest);
    EXPECT_EQ(relaxed.upper[0], kLargest);
}

TEST_F(FormTest, Tiny)
{
    options.set_double(Option::FeasAbs, 0.0);
    options.set_double(Option::FeasRel, 0.0);
    const Real tiny = kTiniest;
    const std::vector<Bound> bounds{{.lower = 0.0, .upper = tiny}};
    Quadratic problem = bounded(bounds);
    const Form built = form(problem);
    EXPECT_EQ(built.counts().variables, 1);
    EXPECT_EQ(built.relaxed().x.lower, (std::vector<Real>{0.0}));
    EXPECT_EQ(built.relaxed().x.upper, (std::vector<Real>{tiny}));
}

TEST_F(FormTest, Zeros)
{
    const std::vector<Bound> bounds{{.lower = -0.0, .upper = 0.0}, {.lower = 0.0, .upper = 0.0}};
    Quadratic problem = bounded(bounds);
    const Form built = form(problem);
    EXPECT_EQ(built.layout().variables.members, (std::vector<Index>{0}));
}

TEST_F(FormTest, Linear)
{
    Quadratic curved = sample();
    EXPECT_FALSE(form(curved).linear());
    const std::vector<Bound> bounds{{.lower = 0.0, .upper = 1.0}};
    Quadratic flat = bounded(bounds);
    EXPECT_TRUE(form(flat).linear());
}

TEST_F(FormTest, Affine)
{
    Quadratic bent = tables();
    EXPECT_FALSE(form(bent).affine());
    Quadratic flat = concave();
    EXPECT_TRUE(form(flat).affine());
    EXPECT_FALSE(form(flat).linear());
}

TEST_F(FormTest, Shapes)
{
    EXPECT_EQ(refused([](Shaped &) {}), std::nullopt);
    EXPECT_EQ(refused([](Shaped &p) { p.size.variables = -1; }), ErrorKind::Internal);
    EXPECT_EQ(refused([](Shaped &p) { p.size.rows = -1; }), ErrorKind::Internal);
    EXPECT_EQ(refused([](Shaped &p) { p.lower.push_back(0.0); }), ErrorKind::Internal);
    EXPECT_EQ(refused([](Shaped &p) { p.upper.push_back(0.0); }), ErrorKind::Internal);
    EXPECT_EQ(refused([](Shaped &p) { p.own.push_back({}); }), ErrorKind::Internal);
    EXPECT_EQ(refused([](Shaped &p) { p.row_lower.clear(); }), ErrorKind::Internal);
    EXPECT_EQ(refused([](Shaped &p) { p.multipliers = {0.5}; }), std::nullopt);
    EXPECT_EQ(refused([](Shaped &p) { p.multipliers = {0.5, 0.5}; }), ErrorKind::Internal);
    EXPECT_EQ(refused([](Shaped &p) { p.bound_multipliers = {0.5}; }), std::nullopt);
    EXPECT_EQ(refused([](Shaped &p) { p.bound_multipliers = {0.5, 0.5}; }), ErrorKind::Internal);
    EXPECT_EQ(refused([](Shaped &p) { p.columns = Columns(2, {0, 1}, {0}); }), ErrorKind::Internal);
    EXPECT_EQ(refused([](Shaped &p) { p.columns = Columns(0, {0, 0}, {}); }), ErrorKind::Internal);
    EXPECT_EQ(refused([](Shaped &p) { p.columns = Columns(1, {0}, {}); }), ErrorKind::Internal);
    EXPECT_EQ(refused([](Shaped &p) { p.columns = Columns(1, {0, 1, 1}, {0}); }),
              ErrorKind::Internal);
    EXPECT_EQ(refused([](Shaped &p) { p.triangle = Pattern(0, {0}, {}); }), ErrorKind::Internal);
}

TEST_F(FormTest, MultiplierStarts)
{
    Quadratic problem = sample();
    EXPECT_EQ(form(problem).original().multipliers.rows, (std::vector<Real>(3, 0.0)));
    EXPECT_EQ(form(problem).original().multipliers.variables, (std::vector<Real>(3, 0.0)));
    problem.set_multipliers({1.0, -2.0, 0.5}, {-1.5, 0.25, 2.0});
    EXPECT_EQ(form(problem).original().multipliers.rows, (std::vector<Real>{1.0, -2.0, 0.5}));
    EXPECT_EQ(form(problem).original().multipliers.variables, (std::vector<Real>{-1.5, 0.25, 2.0}));
}

TEST_F(FormTest, MultiplierCounts)
{
    Quadratic problem = sample();
    problem.set_multipliers({0.5, 0.5, 0.5});
    EXPECT_NO_THROW(form(problem));
    problem.set_multipliers({0.5, 0.5});
    EXPECT_THROW(form(problem), Error);
    problem.set_multipliers({0.5, 0.5, 0.5, 0.5});
    EXPECT_THROW(form(problem), Error);
}

TEST_F(FormTest, Point)
{
    Shaped shaped;
    shaped.row_lower = {1.0};
    shaped.row_upper = {1.0};
    Form built = form(shaped);
    std::vector<Real> hessian(1);
    built.hessian(std::vector<Real>{0.5}, 1.0, std::vector<Real>{1.0}, hessian, timing);
    EXPECT_EQ(shaped.seen, (std::vector<Real>{0.5}));
}

TEST_F(FormTest, Reweight)
{
    Shaped shaped;
    Form built = form(shaped);
    std::vector<Real> hessian(1);
    built.hessian(std::vector<Real>{0.5}, 1.0, std::vector<Real>{1.0}, hessian, timing);
    Standing standing = kStanding;
    standing.slopes = standing.slopes.first(1);
    EXPECT_FALSE(built.reweight(standing, std::vector<Real>{0.25}));
    expect_same(shaped.standing, standing);
    EXPECT_EQ(shaped.seen, (std::vector<Real>{0.25}));
}

TEST_F(FormTest, Weighted)
{
    Shaped shaped;
    const Form built = form(shaped);
    EXPECT_FALSE(built.weighted());
    shaped.active = true;
    EXPECT_TRUE(built.weighted());
}

TEST_F(FormTest, Slopes)
{
    Shaped shaped;
    shaped.size = {.variables = 3, .rows = 1};
    shaped.lower = {0.0, 2.0, 0.0};
    shaped.upper = {1.0, 2.0, 1.0};
    shaped.own = std::vector<Band>(3);
    shaped.columns = Columns(1, {0, 0, 0, 0}, {});
    shaped.triangle = Pattern(3, {0, 1, 2, 3}, {0, 1, 2});
    shaped.steepness = 7.0;
    Form built = form(shaped);
    const std::vector<Real> x{0.25, 0.75};
    Values values = built.values();
    built.evaluate(x, values, timing);
    const std::array slopes{-3.0, 0.5};
    built.reweight({.slopes = slopes}, x);
    EXPECT_EQ(shaped.seen, (std::vector<Real>{0.25, 2.0, 0.75}));
    EXPECT_EQ(shaped.slopes, (std::vector<Real>{-3.0, 0.0, 0.5}));
}

TEST_F(FormTest, Followed)
{
    Shaped shaped;
    box(shaped);
    const Form built = form(shaped);
    const std::vector<Real> &lower = built.relaxed().x.lower;
    const std::vector<Real> &upper = built.relaxed().x.upper;
    EXPECT_EQ(copied(shaped.held.lower), (std::vector<Real>{lower[0], 2.0, lower[1]}));
    EXPECT_EQ(copied(shaped.held.upper), (std::vector<Real>{upper[0], 2.0, upper[1]}));
    EXPECT_EQ(shaped.held.own.size(), shaped.own.size());
}

TEST_F(FormTest, Slices)
{
    Shaped shaped;
    cone(shaped);
    const Form built = form(shaped);
    const auto slices = built.slices();
    ASSERT_EQ(slices.size(), 4U);
    EXPECT_EQ(slices[0].kind, ConeKind::SecondOrder);
    expect_slice(slices[0], {1, 3, 0}, {-2.0, 1.0, 1.0}, {1.5, 0.0, 0.0});
    EXPECT_EQ(slices[1].kind, ConeKind::Exponential);
    expect_slice(slices[1], {1, 1, 2}, {1.0, 3.0, 1.0}, {0.0, -1.0, 0.0});
    EXPECT_EQ(slices[2].kind, ConeKind::Power);
    EXPECT_EQ(slices[2].parameters, (std::vector<Real>{0.25, 0.75}));
    expect_slice(slices[2], {0, 1, 3}, {0.5, 1.0, 1.0}, {0.0, 0.0, 0.0});
    expect_slice(slices[3], {}, {}, {});
}

TEST_F(FormTest, Selected)
{
    Shaped shaped;
    cone(shaped);
    const Form built = form(shaped);
    std::mt19937 generator(kSeed);
    for (int draw = 0; draw < kDraws; ++draw)
    {
        const std::vector<Real> x = drawn(generator, 2);
        const std::vector<Real> s = drawn(generator, 2);
        const std::vector<Real> first = selected(built.slices()[0].selection, x, s);
        const std::vector<Real> second = selected(built.slices()[1].selection, x, s);
        expect_close(first, {-2.0 * (x[1] - 1.5), s[1], x[0]});
        expect_close(second, {x[1], 3.0 * (x[1] + 1.0), s[0]});
    }
}

TEST_F(FormTest, Coneless)
{
    Shaped shaped;
    EXPECT_TRUE(form(shaped).slices().empty());
}

TEST_F(FormTest, Members)
{
    constexpr auto kVariable = Carrier::Variable;
    constexpr auto kRow = Carrier::Row;
    EXPECT_EQ(refused([](Shaped &p) { p.conics = {single(kVariable, 0)}; }), std::nullopt);
    EXPECT_EQ(refused([](Shaped &p) { p.conics = {single(kRow, 0)}; }), std::nullopt);
    EXPECT_EQ(refused([](Shaped &p) { p.conics = {single(kVariable, 1)}; }), ErrorKind::Internal);
    EXPECT_EQ(refused([](Shaped &p) { p.conics = {single(kVariable, -1)}; }), ErrorKind::Internal);
    EXPECT_EQ(refused([](Shaped &p) { p.conics = {single(kRow, 1)}; }), ErrorKind::Internal);
    EXPECT_EQ(refused([](Shaped &p) { p.conics = {single(kRow, 0, 0.0)}; }), ErrorKind::Internal);
    EXPECT_EQ(refused([](Shaped &p) { p.conics = {single(kRow, 0, kNan)}; }), ErrorKind::Internal);
    EXPECT_EQ(refused([](Shaped &p) { p.conics = {single(kRow, 0, kInfinity)}; }),
              ErrorKind::Internal);
    EXPECT_EQ(refused([](Shaped &p) { p.conics = {single(kRow, 0, 1.0, kNan)}; }),
              ErrorKind::Internal);
    EXPECT_EQ(refused([](Shaped &p) { p.conics = {single(kRow, 0, 1.0, -kInfinity)}; }),
              ErrorKind::Internal);
}

TEST_F(FormTest, Pinned)
{
    const Conic variable = single(Carrier::Variable, 0);
    const Conic row = single(Carrier::Row, 0);
    const auto pins_variable = [&](Shaped &p)
    {
        p.conics = {variable};
        p.upper = {0.0};
    };
    const auto pins_row = [&](Shaped &p)
    {
        p.conics = {row};
        p.row_upper = {0.0};
    };
    EXPECT_EQ(refused(pins_variable), ErrorKind::Internal);
    EXPECT_EQ(refused(pins_row), ErrorKind::Internal);
}

TEST_F(FormTest, Dimension)
{
    Conic exponential = single(Carrier::Variable, 0);
    exponential.kind = ConeKind::Exponential;
    EXPECT_EQ(refused([&](Shaped &p) { p.conics = {exponential}; }), ErrorKind::Internal);
    exponential.members.resize(3, exponential.members.front());
    EXPECT_EQ(refused([&](Shaped &p) { p.conics = {exponential}; }), std::nullopt);
}
