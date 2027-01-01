#include "relax/quadratic.hpp"

#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "entries.hpp"
#include "environment.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/forms/terms.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"
#include "quadratics.hpp"
#include "random.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <random>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Curvature;
using biyos::Deadline;
using biyos::Env;
using biyos::Error;
using biyos::ErrorKind;
using biyos::Index;
using biyos::kInfinity;
using biyos::Offset;
using biyos::QuadraticTerm;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::linalg::Hints;
using biyos::linalg::LinearSolver;
using biyos::linalg::Matrix;
using biyos::linalg::Part;
using biyos::linalg::Pattern;
using biyos::linalg::Report;
using biyos::linalg::Tile;
using biyos::test::assemble;
using biyos::test::Engine;
using biyos::test::Entry;
using biyos::test::Integers;
using biyos::test::quadratic_of;
using biyos::test::singular_gram;

using Capabilities = LinearSolver::Capabilities;
using Terms = std::vector<QuadraticTerm>;

constexpr std::array kSizes{3000, 10000};
constexpr std::array kSlopes{0.1, 1.3, 7.1};
constexpr int kDraws = 500;
constexpr int kLargestGram = 31;
constexpr int kBelow = 4;
constexpr int kGap = 40;
constexpr Index kClique = 20;
constexpr std::size_t kSize = 2;
constexpr Real kNotNumber = std::numeric_limits<Real>::quiet_NaN();

const Terms kBowl{{.row = 0, .column = 0, .coefficient = 1.0},
                  {.row = 0, .column = 1, .coefficient = 0.5},
                  {.row = 1, .column = 1, .coefficient = 1.0}};

Capabilities inertia()
{
    Capabilities capabilities{};
    capabilities.inertia = true;
    capabilities.certified = true;
    return capabilities;
}

struct Outcome
{
    Report::Claim claim = Report::Claim::Exact;
    Index perturbed = 0;
    Index delayed = 0;
    Offset stored = 0;
    Offset growth = 0;
    int growths = 0;
    int definite = 2;
};

class Positive : public LinearSolver
{
  public:
    Positive(Capabilities offered, Outcome outcome) : offered_(offered), outcome_(outcome) {}

    Capabilities capabilities() const noexcept override { return offered_; }

    std::span<const Real> scale() const noexcept { return scale_; }

    std::span<const Real> values() const noexcept { return values_; }

  private:
    void do_analyse(const Pattern &pattern, const Hints &hints, Report &report, Timing) override
    {
        if (offered_.quasidefinite && hints.signs.empty())
        {
            throw Error(ErrorKind::InvalidArgument, "positive", "needs the expected signs");
        }
        size_ = pattern.size();
        scale_.assign(hints.scale.begin(), hints.scale.end());
        report.statistics.stored = outcome_.stored;
    }

    void do_factor(std::span<const Real> values, Report &report, Timing, const Deadline *) override
    {
        values_.assign(values.begin(), values.end());
        const Index negative = outcome_.definite-- > 0 ? 0 : 1;
        report.inertia = {.positive = size_ - negative, .negative = negative, .zero = 0};
        report.rank = size_;
        report.perturbed = outcome_.perturbed;
        report.delayed = outcome_.delayed;
        report.statistics.stored += outcome_.growths-- > 0 ? outcome_.growth : 0;
        report.claim = outcome_.claim;
    }

    void do_solve(Part, Tile<Real>, Timing) override {}

    bool do_improve() override { return false; }

    Capabilities offered_;
    Outcome outcome_;
    Index size_ = 0;
    std::vector<Real> scale_;
    std::vector<Real> values_;
};

Curvature curvature(const Terms &terms, Positive &solver)
{
    Env env;
    TimingTree tree;
    return biyos::relax::quadratic_curvature(terms, solver, {env.stream(), tree});
}

Curvature curvature(Capabilities offered, Outcome outcome = {})
{
    Positive solver(offered, outcome);
    return curvature(kBowl, solver);
}

Real stepped_down(Real value, int steps)
{
    for (int k = 0; k < steps; ++k)
    {
        value = std::nextafter(value, 0.0);
    }
    return value;
}

Terms arrow(Index n, Real slope, Real corner)
{
    Terms terms;
    for (Index j = 0; j < n; ++j)
    {
        terms.push_back({.row = j, .column = j, .coefficient = 0.5});
        terms.push_back({.row = j, .column = n, .coefficient = slope});
    }
    terms.push_back({.row = n, .column = n, .coefficient = corner / 2.0});
    return terms;
}

Terms joined(Real link)
{
    Terms terms;
    for (Index j = 0; j < 3 * kClique; ++j)
    {
        const Index end = j < kClique ? 2 * kClique : 3 * kClique;
        for (Index i = j; i < end; ++i)
        {
            terms.push_back({.row = j, .column = i, .coefficient = i == j ? 0.5 : 0.0});
        }
    }
    terms[1].coefficient = 1.0 - 0x1p-21;
    terms[to_size(kClique)].coefficient = link;
    return terms;
}

Matrix hessian_of(const Terms &terms, Index size)
{
    std::vector<Entry> entries;
    for (const QuadraticTerm &term : terms)
    {
        const Real value = term.row == term.column ? 2.0 * term.coefficient : term.coefficient;
        entries.push_back({.row = term.column, .column = term.row, .value = value});
    }
    return assemble(size, std::move(entries));
}

Terms times(Terms terms, Real factor)
{
    for (QuadraticTerm &term : terms)
    {
        term.coefficient *= factor;
    }
    return terms;
}

class ShiftTest : public testing::Test
{
  protected:
    Curvature verdict(const Terms &terms)
    {
        const auto solver = env_->registry().select<LinearSolver>(biyos::Lookup(env_->options()));
        return biyos::relax::quadratic_curvature(terms, *solver, timing_);
    }

    bool outgrows(const Matrix &hessian)
    {
        const auto solver = env_->registry().select<LinearSolver>(biyos::Lookup(env_->options()));
        const std::vector<Real> unit(to_size(hessian.pattern().size()), 1.0);
        const Report &analysed = solver->analyse(hessian.pattern(), {.scale = unit}, timing_);
        const Offset planned = analysed.statistics.stored;
        const Report &factored = solver->factor(hessian.values(), timing_);
        return factored.delayed > 0 && factored.statistics.stored > planned;
    }

    std::unique_ptr<Env> env_ = biyos::test::linalg_env();
    TimingTree tree_;
    Timing timing_{env_->stream(), tree_};
    Engine random_{20261222};
};

TEST(QuadraticTest, Exact)
{
    EXPECT_EQ(curvature(inertia()), Curvature::Convex);
}

TEST(QuadraticTest, Perturbed)
{
    const Outcome perturbed{.claim = Report::Claim::Perturbed, .perturbed = 1};
    EXPECT_EQ(curvature(inertia(), perturbed), Curvature::Unknown);
}

TEST(QuadraticTest, Delayed)
{
    EXPECT_EQ(curvature(inertia(), {.delayed = 1}), Curvature::Convex);
}

TEST(QuadraticTest, Grown)
{
    Positive solver(inertia(), {.stored = 10, .growth = 1000, .growths = 1});
    EXPECT_EQ(curvature(kBowl, solver), Curvature::Convex);
    EXPECT_LE(solver.values().front(), 0.5 - std::ldexp(1010.0, -53));
}

TEST(QuadraticTest, Turned)
{
    EXPECT_EQ(curvature(inertia(), {.stored = 10, .growth = 1000, .growths = 1, .definite = 1}),
              Curvature::Unknown);
}

TEST(QuadraticTest, Unsettled)
{
    EXPECT_EQ(curvature(inertia(), {.stored = 10, .growth = 1000, .growths = 2}),
              Curvature::Unknown);
}

TEST(QuadraticTest, Signs)
{
    Capabilities offered = inertia();
    offered.quasidefinite = true;
    EXPECT_EQ(curvature(offered), Curvature::Unknown);
}

TEST(QuadraticTest, Blind)
{
    Capabilities offered = inertia();
    offered.inertia = false;
    EXPECT_EQ(curvature(offered), Curvature::Unknown);
}

TEST(QuadraticTest, Uncertified)
{
    Capabilities offered = inertia();
    offered.certified = false;
    EXPECT_EQ(curvature(offered), Curvature::Unknown);
}

TEST(QuadraticTest, Unscaled)
{
    Positive solver(inertia(), {});
    EXPECT_EQ(curvature(kBowl, solver), Curvature::Convex);
    ASSERT_EQ(solver.scale().size(), kSize);
    for (const Real scale : solver.scale())
    {
        EXPECT_DOUBLE_EQ(scale, 1.0);
    }
}

TEST(QuadraticTest, Squares)
{
    Positive solver(inertia(), {.claim = Report::Claim::Perturbed, .perturbed = 1});
    Terms bowl{{.row = 0, .column = 0, .coefficient = 0x1p-70},
               {.row = 1, .column = 1, .coefficient = 1.0},
               {.row = 2, .column = 2, .coefficient = 1e300}};
    EXPECT_EQ(curvature(bowl, solver), Curvature::Convex);
    EXPECT_EQ(curvature(times(bowl, -1.0), solver), Curvature::Concave);
    for (const Real last : {-1.0, 0.0, kInfinity, kNotNumber})
    {
        bowl.back().coefficient = last;
        EXPECT_EQ(curvature(bowl, solver), Curvature::Unknown) << last;
    }
    EXPECT_TRUE(solver.values().empty());
}

TEST(QuadraticTest, AnySolver)
{
    const Terms bowl{{.row = 0, .column = 0, .coefficient = 1.0},
                     {.row = 1, .column = 1, .coefficient = 0x1p-70}};
    const Terms saddle{bowl.front(), {.row = 1, .column = 1, .coefficient = -0x1p-70}};
    for (const bool signs : {false, true})
    {
        Capabilities offered{};
        offered.quasidefinite = signs;
        Positive solver(offered, {});
        EXPECT_EQ(curvature(bowl, solver), Curvature::Convex);
        EXPECT_EQ(curvature(times(bowl, -1.0), solver), Curvature::Concave);
        EXPECT_EQ(curvature(saddle, solver), Curvature::Unknown);
        EXPECT_TRUE(solver.values().empty());
    }
}

TEST(QuadraticTest, Diagonal)
{
    for (const Real coefficient : {0x1p-41, 0.3, 0.5, 0.75, 1.0, 1.5, 0x1p40})
    {
        Positive solver(inertia(), {});
        const Terms bowl{{.row = 0, .column = 0, .coefficient = coefficient},
                         {.row = 0, .column = 1, .coefficient = 0x1p-41},
                         {.row = 1, .column = 1, .coefficient = 1.0}};
        EXPECT_EQ(curvature(bowl, solver), Curvature::Convex);
        EXPECT_LT(solver.values().front(), 1.0) << coefficient;
    }
}

TEST(QuadraticTest, Shift)
{
    const auto size = static_cast<Offset>(kSize);
    for (const Offset stored : {Offset{0}, Offset{1000}})
    {
        Positive solver(inertia(), {.stored = stored});
        EXPECT_EQ(curvature(kBowl, solver), Curvature::Convex);
        const Real least = std::ldexp(static_cast<Real>(stored + size), -53);
        EXPECT_LE(solver.values().front(), 0.5 - least) << stored;
    }
}

TEST(QuadraticTest, Unbounded)
{
    EXPECT_EQ(curvature(inertia(), {.stored = Offset{1} << 52}), Curvature::Unknown);
}

TEST_F(ShiftTest, Arrow)
{
    for (const Index n : kSizes)
    {
        for (const Real slope : kSlopes)
        {
            const Real reach = static_cast<Real>(n) * (slope * slope);
            const Terms below = arrow(n, slope, stepped_down(reach, kBelow));
            for (const Terms &terms : {below, times(below, 0x1p40)})
            {
                EXPECT_EQ(verdict(terms), Curvature::Unknown) << n << " " << slope;
                EXPECT_EQ(verdict(times(terms, -1.0)), Curvature::Unknown) << n << " " << slope;
            }
        }
    }
}

TEST_F(ShiftTest, Uneven)
{
    const Terms bowl{{.row = 0, .column = 0, .coefficient = 0x1p-70},
                     {.row = 0, .column = 1, .coefficient = 0x1p-35},
                     {.row = 1, .column = 1, .coefficient = 1.0}};
    EXPECT_EQ(verdict(bowl), Curvature::Convex);
    EXPECT_EQ(verdict(times(bowl, -1.0)), Curvature::Concave);
}

TEST_F(ShiftTest, Repeated)
{
    const Terms saddle{{.row = 0, .column = 0, .coefficient = 1.0},
                       {.row = 0, .column = 1, .coefficient = 5.0},
                       {.row = 1, .column = 1, .coefficient = 1.0}};
    EXPECT_EQ(verdict(saddle), Curvature::Unknown);
    Terms repeated = saddle;
    repeated.push_back({.row = 0, .column = 1, .coefficient = 1e20});
    repeated.push_back({.row = 0, .column = 1, .coefficient = -1e20});
    EXPECT_EQ(verdict(repeated), Curvature::Unknown);
    Terms cancelled = repeated;
    std::swap(cancelled[1], cancelled[3]);
    EXPECT_EQ(verdict(cancelled), Curvature::Unknown);
}

TEST_F(ShiftTest, Swapped)
{
    const Terms bowl{{.row = 0, .column = 0, .coefficient = 1.0},
                     {.row = 1, .column = 0, .coefficient = 0.5},
                     {.row = 1, .column = 1, .coefficient = 1.0}};
    EXPECT_EQ(verdict(bowl), Curvature::Unknown);
}

TEST_F(ShiftTest, Unsorted)
{
    const Terms bowl{{.row = 1, .column = 1, .coefficient = 1.0},
                     {.row = 0, .column = 1, .coefficient = 0.5},
                     {.row = 0, .column = 0, .coefficient = 1.0}};
    EXPECT_EQ(verdict(bowl), Curvature::Convex);
}

TEST_F(ShiftTest, Definite)
{
    for (const Index n : kSizes)
    {
        const Terms bowl = arrow(n, 0.3, 2.0 * static_cast<Real>(n) * 0.09);
        EXPECT_EQ(verdict(bowl), Curvature::Convex) << n;
        EXPECT_EQ(verdict(times(bowl, -1.0)), Curvature::Concave) << n;
    }
}

TEST_F(ShiftTest, Gram)
{
    std::uniform_int_distribution<int> sizes(2, kLargestGram);
    for (int draw = 0; draw < kDraws; ++draw)
    {
        const int size = sizes(random_);
        const Integers gram = singular_gram(random_, size);
        const Real gap = std::ldexp(1.0, -kGap);
        const Terms indefinite = quadratic_of(gram, size, -gap);
        EXPECT_NE(verdict(indefinite), Curvature::Convex) << draw;
        EXPECT_NE(verdict(times(indefinite, -1.0)), Curvature::Concave) << draw;
        EXPECT_NE(verdict(quadratic_of(gram, size, gap)), Curvature::Concave) << draw;
    }
}

TEST_F(ShiftTest, Delayed)
{
    const Terms bowl = joined(0x1p-11);
    EXPECT_TRUE(outgrows(hessian_of(bowl, 3 * kClique)));
    EXPECT_EQ(verdict(bowl), Curvature::Convex);
    EXPECT_EQ(verdict(times(bowl, -1.0)), Curvature::Concave);
    EXPECT_EQ(verdict(joined(0x1p-9)), Curvature::Unknown);
}

TEST_F(ShiftTest, Overflow)
{
    const Terms steep{{.row = 0, .column = 0, .coefficient = 1.7e308}};
    EXPECT_EQ(verdict(steep), Curvature::Unknown);
    EXPECT_EQ(verdict(times(steep, -1.0)), Curvature::Unknown);
}

TEST_F(ShiftTest, Late)
{
    const biyos::Lookup lookup(env_->options());
    const auto solver = env_->registry().select<LinearSolver>(lookup);
    const Deadline deadline(lookup, env_->clock(), env_->interrupt());
    EXPECT_EQ(biyos::relax::quadratic_curvature(kBowl, *solver, timing_, &deadline),
              Curvature::Convex);
    env_->interrupt().request();
    EXPECT_EQ(biyos::relax::quadratic_curvature(kBowl, *solver, timing_, &deadline),
              Curvature::Unknown);
    EXPECT_EQ(biyos::relax::quadratic_curvature({}, *solver, timing_, &deadline),
              Curvature::Affine);
}

TEST_F(ShiftTest, Indefinite)
{
    const Terms saddle{{.row = 0, .column = 0, .coefficient = 1.0},
                       {.row = 1, .column = 1, .coefficient = -1.0}};
    EXPECT_EQ(verdict(saddle), Curvature::Unknown);
    const Terms hollow{{.row = 0, .column = 1, .coefficient = 1.0}};
    EXPECT_EQ(verdict(hollow), Curvature::Unknown);
    const Terms half{{.row = 0, .column = 0, .coefficient = 1.0},
                     {.row = 0, .column = 1, .coefficient = 1.0}};
    EXPECT_EQ(verdict(half), Curvature::Unknown);
}

}
