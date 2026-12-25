#include "adapted.hpp"
#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "expr/forms/terms.hpp"
#include "linalg/sparse/columns.hpp"
#include "lines.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "presolve/engine.hpp"
#include "presolve/reduction.hpp"
#include "random.hpp"
#include "simplex/form/form.hpp"
#include "simplex/form/scale.hpp"
#include "solver/bricks.hpp"
#include "solver/lp/form.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/presolved.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Band;
using biyos::Constraint;
using biyos::Env;
using biyos::Error;
using biyos::ErrorKind;
using biyos::Evaluation;
using biyos::Family;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::Tolerances;
using biyos::simplex::Form;
using biyos::simplex::Kind;
using biyos::solver::lp::build;
using biyos::solver::nlp::Presolved;
using biyos::solver::nlp::Problem;
using biyos::test::add_objective;
using biyos::test::continuous;
using biyos::test::Engine;
using biyos::test::pick;
using biyos::test::unit;

using Reals = std::vector<Real>;
using Words = std::vector<std::uint64_t>;
using Indices = std::vector<Index>;

constexpr Index kRemoved = 1;
const Reals kPoint{0.75, 2.0, -0.5, 1.25, 3.5};

Words bits(std::span<const Real> values)
{
    Words words;
    for (const Real value : values)
    {
        words.push_back(std::bit_cast<std::uint64_t>(value));
    }
    return words;
}

Indices indices(std::span<const Index> values)
{
    return {values.begin(), values.end()};
}

std::vector<Offset> offsets(std::span<const Offset> values)
{
    return {values.begin(), values.end()};
}

std::vector<Kind> kinds(const Form &form)
{
    std::vector<Kind> result;
    for (std::size_t k = 0; k < form.bounds.lower.size(); ++k)
    {
        result.push_back(biyos::simplex::kind_of(form.bounds.lower[k], form.bounds.upper[k]));
    }
    return result;
}

Model mixed(ObjectiveSense sense)
{
    Model model;
    model.add_variables(std::array{continuous(-kInfinity, kInfinity),
                                   continuous(2.0, 2.0),
                                   continuous(-1.0, 3.0),
                                   continuous(0.0, kInfinity),
                                   continuous(-kInfinity, 5.0)});
    model.add_functions(std::array{7.0, 1.0, 0.5, -1.0, 0.0},
                        std::array<Offset, 6>{0, 3, 5, 7, 9, 11},
                        {{.variable = 0, .coefficient = 1.0},
                         {.variable = 2, .coefficient = 2.0},
                         {.variable = 4, .coefficient = -3.0},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 1.0},
                         {.variable = 2, .coefficient = 1.0},
                         {.variable = 3, .coefficient = -1.0},
                         {.variable = 3, .coefficient = 2.0},
                         {.variable = 4, .coefficient = 1.0},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 4, .coefficient = -1.0}});
    model.add_constraints(std::array{Constraint{.function = 1, .lower = -2.0, .upper = 4.0},
                                     Constraint{.function = 2, .lower = 1.0, .upper = 1.0},
                                     Constraint{.function = 3, .lower = 0.0, .upper = kInfinity},
                                     Constraint{.function = 4, .lower = -kInfinity, .upper = 6.0}});
    add_objective(model, 0, sense);
    model.set_tolerances(Family::Variable,
                         std::array<Index, 1>{2},
                         std::array{2e-3},
                         std::array{3e-4});
    model.set_tolerances(Family::Constraint,
                         std::array<Index, 1>{3},
                         std::array{1e-3},
                         std::array{1e-4});
    return model;
}

constexpr std::size_t kSeeds = 60;
constexpr std::size_t kVariables = 4;
constexpr std::size_t kRows = 3;
constexpr int kCoefficientSpread = 300;
constexpr int kBoundSpread = 30;
constexpr int kConstantSpread = 40;
constexpr Real kMargin = 1e-3;

struct Range
{
    Real lower;
    Real upper;
};

struct Shift
{
    Real constant;
    Real gap;
};

constexpr std::array kShifts{
    Shift{.constant = -1e3, .gap = 1e-4},
    Shift{.constant = -1e6, .gap = 0.5},
    Shift{.constant = -1e9, .gap = 0.5},
};

Model offset(Real constant, Real lower)
{
    Model model;
    model.add_variables(std::array{continuous(-kInfinity, kInfinity)});
    model.add_functions(std::array{0.0, constant},
                        std::array<Offset, 3>{0, 1, 2},
                        {{.variable = 0, .coefficient = 1.0}, {.variable = 0, .coefficient = 1.0}});
    model.add_constraints(
        std::array{Constraint{.function = 1, .lower = lower, .upper = kInfinity}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Real drawn(Engine &engine, int spread)
{
    const auto width = static_cast<std::size_t>(2 * spread + 1);
    const int exponent = static_cast<int>(pick(engine, width)) - spread;
    const Real sign = pick(engine, 2) == 0 ? 1.0 : -1.0;
    return sign * std::ldexp(1.0 + unit(engine), exponent);
}

Range range_of(Engine &engine)
{
    const Real low = drawn(engine, kBoundSpread);
    const Real high = low + std::abs(drawn(engine, kBoundSpread));
    const std::array ranges{Range{.lower = -kInfinity, .upper = kInfinity},
                            Range{.lower = low, .upper = kInfinity},
                            Range{.lower = -kInfinity, .upper = high},
                            Range{.lower = low, .upper = low},
                            Range{.lower = low, .upper = high}};
    return ranges[pick(engine, ranges.size())];
}

std::vector<biyos::LinearTerm> terms_of(Engine &engine, std::vector<Offset> &starts)
{
    std::vector<biyos::LinearTerm> terms;
    for (std::size_t f = 0; f <= kRows; ++f)
    {
        for (std::size_t j = 0; j < kVariables; ++j)
        {
            if (pick(engine, 3) != 0)
            {
                terms.push_back({.variable = biyos::to_index(j),
                                 .coefficient = drawn(engine, kCoefficientSpread)});
            }
        }
        starts.push_back(biyos::to_offset(terms.size()));
    }
    return terms;
}

Model random_model(Engine &engine)
{
    Model model;
    std::vector<biyos::Variable> variables;
    for (std::size_t j = 0; j < kVariables; ++j)
    {
        const Range range = range_of(engine);
        variables.push_back(continuous(range.lower, range.upper));
    }
    model.add_variables(variables);
    Reals constants{0.0};
    std::vector<Constraint> constraints;
    for (std::size_t i = 0; i < kRows; ++i)
    {
        constants.push_back(pick(engine, 4) == 0 ? 0.0 : drawn(engine, kConstantSpread));
        const Range range = range_of(engine);
        constraints.push_back(
            {.function = biyos::to_index(i + 1), .lower = range.lower, .upper = range.upper});
    }
    std::vector<Offset> starts{0};
    std::vector<biyos::LinearTerm> terms = terms_of(engine, starts);
    model.add_functions(constants, starts, std::move(terms));
    model.add_constraints(constraints);
    add_objective(model, 0, ObjectiveSense::Minimize);
    model.set_tolerances(Family::Variable,
                         std::array<Index, 1>{1},
                         std::array{1e-4},
                         std::array{0.0});
    model.set_tolerances(Family::Constraint,
                         std::array<Index, 1>{2},
                         std::array{0.0},
                         std::array{1e-3});
    return model;
}

bool accepted(const Form &form, std::size_t k, Real value)
{
    const Real lower = form.bounds.lower[k] - form.bounds.allowances.lower[k];
    const Real upper = form.bounds.upper[k] + form.bounds.allowances.upper[k];
    return value >= lower && value <= upper;
}

struct User
{
    Reals lower;
    Reals upper;
    std::vector<Band> own;
};

User user_of(const Problem &problem)
{
    User user;
    for (const biyos::ipm::Bounds bounds : {problem.variable_bounds(), problem.row_bounds()})
    {
        user.lower.insert(user.lower.end(), bounds.lower.begin(), bounds.lower.end());
        user.upper.insert(user.upper.end(), bounds.upper.begin(), bounds.upper.end());
        user.own.insert(user.own.end(), bounds.own.begin(), bounds.own.end());
    }
    return user;
}

class FormTest : public testing::Test
{
  protected:
    void SetUp() override { biyos::solver::add_bricks(env_.registry(), env_.pool()); }

    Problem adapt(const Model &model)
    {
        evaluation_.emplace(model, env_.stream(), env_.pool());
        return biyos::test::adapted(model, *evaluation_, lookup_);
    }

    Real allowed(Real bound) const { return tolerances_.allowance(bound, Band{}); }

    Reals candidates(Real lower, Real upper, Band own) const
    {
        Reals values{0.0};
        for (const Real margin : {-kMargin, kMargin})
        {
            if (biyos::bounded(lower))
            {
                values.push_back(lower - tolerances_.allowance(lower, own) * (1.0 + margin));
            }
            if (biyos::bounded(upper))
            {
                values.push_back(upper + tolerances_.allowance(upper, own) * (1.0 + margin));
            }
        }
        return values;
    }

    ErrorKind refused(Problem &problem)
    {
        try
        {
            build(problem, tolerances_, timing_);
        }
        catch (const Error &error)
        {
            return error.kind();
        }
        ADD_FAILURE() << "the form was built";
        return ErrorKind::InvalidArgument;
    }

    Env env_;
    Lookup lookup_{env_.options()};
    Tolerances tolerances_{lookup_};
    std::optional<Evaluation> evaluation_;
    TimingTree tree_;
    Timing timing_{env_.stream(), tree_};
};

TEST_F(FormTest, Mixed)
{
    const Model model = mixed(ObjectiveSense::Maximize);
    Problem problem = adapt(model);
    const Form form = build(problem, tolerances_, timing_);
    EXPECT_EQ(form.m(), 4);
    EXPECT_EQ(form.n(), 5);
    EXPECT_EQ(offsets(form.columns.pattern.starts()), (std::vector<Offset>{0, 2, 3, 4, 6, 8}));
    EXPECT_EQ(indices(form.columns.pattern.rows()), (Indices{0, 3, 0, 1, 1, 2, 2, 3}));
    EXPECT_EQ(bits(form.columns.values), bits(Reals{1.0, 1.0, 1.0, 1.0, -1.0, 2.0, 1.0, -1.0}));
    EXPECT_EQ(bits(form.objective.costs), bits(Reals{-1.0, 0.0, -2.0, 0.0, 3.0}));
    EXPECT_EQ(bits(std::array{form.objective.constant}), bits(std::array{-7.0}));
    EXPECT_EQ(bits(form.bounds.lower),
              bits(Reals{-kInfinity, 2.0, -1.0, 0.0, -kInfinity, -2.0, 1.0, 0.0, -kInfinity}));
    EXPECT_EQ(bits(form.bounds.upper),
              bits(Reals{kInfinity, 2.0, 3.0, kInfinity, 5.0, 4.0, 1.0, kInfinity, 6.0}));
    EXPECT_EQ(bits(form.constants), bits(Reals{1.0, 0.5, -1.0, 0.0}));
    EXPECT_EQ(bits(form.bounds.allowances.lower),
              bits(Reals{0.0,
                         allowed(2.0),
                         2e-3,
                         allowed(0.0),
                         0.0,
                         allowed(-2.0),
                         allowed(1.0),
                         allowed(0.0),
                         0.0}));
    EXPECT_EQ(bits(form.bounds.allowances.upper),
              bits(Reals{0.0,
                         allowed(2.0),
                         2e-3,
                         0.0,
                         allowed(5.0),
                         allowed(4.0),
                         allowed(1.0),
                         0.0,
                         1e-3}));
    EXPECT_EQ(kinds(form),
              (std::vector<Kind>{Kind::Free,
                                 Kind::Fixed,
                                 Kind::Boxed,
                                 Kind::Lower,
                                 Kind::Upper,
                                 Kind::Boxed,
                                 Kind::Fixed,
                                 Kind::Lower,
                                 Kind::Upper}));
    EXPECT_EQ(form.exponents, std::vector<int>(9, 0));
}

TEST_F(FormTest, Transposed)
{
    const Model model = mixed(ObjectiveSense::Minimize);
    Problem problem = adapt(model);
    const Form form = build(problem, tolerances_, timing_);
    EXPECT_EQ(form.rows.pattern.height(), 5);
    EXPECT_EQ(offsets(form.rows.pattern.starts()), (std::vector<Offset>{0, 2, 4, 6, 8}));
    EXPECT_EQ(indices(form.rows.pattern.rows()), (Indices{0, 1, 2, 3, 3, 4, 0, 4}));
    EXPECT_EQ(bits(form.rows.values), bits(Reals{1.0, 1.0, 1.0, -1.0, 2.0, 1.0, 1.0, -1.0}));
    EXPECT_EQ(bits(form.objective.costs), bits(Reals{1.0, 0.0, 2.0, 0.0, -3.0}));
}

TEST_F(FormTest, Activity)
{
    const Model model = mixed(ObjectiveSense::Minimize);
    Problem problem = adapt(model);
    const Form form = build(problem, tolerances_, timing_);
    Reals activity(4);
    biyos::linalg::multiply(form.columns.pattern, form.columns.values, kPoint, activity);
    for (std::size_t i = 0; i < activity.size(); ++i)
    {
        activity[i] += form.constants[i];
    }
    Reals values(4);
    problem.rows(kPoint, values);
    EXPECT_EQ(bits(activity), bits(values));
}

TEST_F(FormTest, Reduced)
{
    const Model model = mixed(ObjectiveSense::Minimize);
    Problem problem = adapt(model);
    biyos::presolve::Reduction reduction = biyos::test::reduction_of(model);
    reduction.matrix.remove(kRemoved);
    const biyos::presolve::Engine engine(env_.registry(), lookup_, {});
    Presolved presolved(problem, reduction, engine);
    const Form form = build(presolved, tolerances_, timing_);
    EXPECT_EQ(form.m(), 3);
    EXPECT_EQ(form.n(), 5);
    EXPECT_EQ(indices(form.columns.pattern.rows()), (Indices{0, 2, 0, 1, 1, 2}));
    EXPECT_EQ(bits(form.columns.values), bits(Reals{1.0, 1.0, 1.0, 2.0, 1.0, -1.0}));
    EXPECT_EQ(bits(std::span(form.bounds.lower).subspan(5)), bits(Reals{-2.0, 0.0, -kInfinity}));
    EXPECT_EQ(bits(std::span(form.bounds.upper).subspan(5)), bits(Reals{4.0, kInfinity, 6.0}));
    EXPECT_EQ(bits(form.constants), bits(Reals{1.0, -1.0, 0.0}));
    EXPECT_EQ(bits(std::span(form.bounds.allowances.upper).subspan(5)),
              bits(Reals{allowed(4.0), 0.0, 1e-3}));
    EXPECT_EQ(form.rows.pattern.height(), 5);
    EXPECT_EQ(form.exponents.size(), 8);
}

TEST_F(FormTest, Refused)
{
    const Model model = biyos::test::quadratic(ObjectiveSense::Minimize);
    Problem problem = adapt(model);
    EXPECT_EQ(refused(problem), ErrorKind::Internal);
}

TEST_F(FormTest, Constant)
{
    for (const Shift shift : kShifts)
    {
        const Model model = offset(shift.constant, 0.0);
        Problem problem = adapt(model);
        const Form form = build(problem, tolerances_, timing_);
        const Reals point{-shift.constant - shift.gap};
        Reals value(1);
        problem.rows(point, value);
        Reals logical(1);
        biyos::linalg::multiply(form.columns.pattern, form.columns.values, point, logical);
        logical[0] += form.constants[0];
        EXPECT_FALSE(tolerances_.satisfies(value[0], 0.0, kInfinity, Band{}));
        EXPECT_FALSE(accepted(form, 1, logical[0]));
    }
}

TEST_F(FormTest, Absorbed)
{
    const Model model = offset(-1e17, 1.0);
    Problem problem = adapt(model);
    const Form form = build(problem, tolerances_, timing_);
    EXPECT_EQ(bits(form.bounds.lower), bits(Reals{-kInfinity, 1.0}));
    EXPECT_EQ(bits(form.constants), bits(Reals{-1e17}));
    for (const Real value : {1.0 - 2.0 * allowed(1.0), 1.0 - 0.5 * allowed(1.0)})
    {
        EXPECT_EQ(accepted(form, 1, value), tolerances_.satisfies(value, 1.0, kInfinity, Band{}));
    }
    EXPECT_FALSE(accepted(form, 1, 1.0 - 2.0 * allowed(1.0)));
}

TEST_F(FormTest, Accepted)
{
    Engine engine(kSeeds);
    std::size_t moved = 0;
    for (std::size_t seed = 0; seed < kSeeds; ++seed)
    {
        const Model model = random_model(engine);
        Problem problem = adapt(model);
        const User user = user_of(problem);
        Form form = build(problem, tolerances_, timing_);
        biyos::simplex::scale(form, timing_);
        moved += static_cast<std::size_t>(
            std::ranges::count_if(form.exponents, [](int exponent) { return exponent != 0; }));
        for (std::size_t k = 0; k < user.own.size(); ++k)
        {
            const Real lower = user.lower[k];
            const Real upper = user.upper[k];
            for (const Real value : candidates(lower, upper, user.own[k]))
            {
                const Real scaled = std::ldexp(value, form.exponents[k]);
                EXPECT_EQ(accepted(form, k, scaled),
                          tolerances_.satisfies(value, lower, upper, user.own[k]))
                    << "seed " << seed << " variable " << k << " value " << value;
            }
        }
    }
    EXPECT_GT(moved, kSeeds);
}

}
