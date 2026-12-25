#include "simplex/basis/factor.hpp"

#include "bases.hpp"
#include "basis.hpp"
#include "bounds.hpp"
#include "core/basis/status.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "draws.hpp"
#include "refusal.hpp"
#include "setting.hpp"
#include "simplex/basis/basis.hpp"
#include "simplex/form/form.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{

using biyos::ErrorKind;
using biyos::identical;
using biyos::Index;
using biyos::Offset;
using biyos::Real;
using biyos::to_index;
using biyos::to_offset;
using biyos::to_size;
using biyos::Tolerances;
using biyos::basis::Status;
using biyos::linalg::Deficiency;
using biyos::linalg::lu::Counts;
using biyos::linalg::lu::Factors;
using biyos::linalg::lu::indices_of;
using biyos::simplex::Basis;
using biyos::simplex::Exchange;
using biyos::simplex::Factor;
using biyos::simplex::Matrix;
using biyos::simplex::Next;
using biyos::test::basis_with;
using biyos::test::below;
using biyos::test::Column;
using biyos::test::dense_column;
using biyos::test::Engine;
using biyos::test::expect_solves;
using biyos::test::failure;
using biyos::test::largest;
using biyos::test::matrix_of;
using biyos::test::multiplier_violations;
using biyos::test::random_matrix;
using biyos::test::Setting;
using biyos::test::slack_basis;
using biyos::test::Term;
using biyos::test::unit_vector;
using biyos::test::view_of;

constexpr Real kThreshold = 0.1;
constexpr Real kRatio = 0.1;
constexpr Index kExtras = 3;
constexpr Index kDense = 6;
constexpr Index kSize = 40;
constexpr std::uint64_t kSeeds = 4;
constexpr Offset kVisits = 5;

struct Choice
{
    Exchange exchange;
    Real pivot;
};

struct Meter
{
    Offset total = 0;
    Offset passes = 0;

    void add(Offset work)
    {
        total += work;
        ++passes;
    }
    bool rises(Offset next) const { return (total + next) * passes > total * (passes + 1); }
    bool above(const Meter &other) const { return total * other.passes > other.total * passes; }
};

Offset pass_of(const Factor &factor)
{
    const Counts counts = factor.lu().counts();
    return counts.lower + counts.etas + counts.upper;
}

Offset built_of(const Factor &factor, const Matrix &columns, const Basis &basis)
{
    const Factors &factors = factor.lu().factors();
    Offset work = 0;
    for (Index k = 0; k < to_index(factors.pivots.size()); ++k)
    {
        const std::size_t lower = indices_of(factors.lower, k).size();
        const std::size_t upper = indices_of(factors.upper, k).size();
        work += to_offset(lower * upper + lower + upper + 1);
    }
    for (const Index j : basis.header())
    {
        work += j < columns.pattern.width() ? to_offset(columns.pattern.column(j).size()) : 0;
    }
    return kVisits * work;
}

Index leaving(const std::vector<Real> &x, Engine &engine)
{
    const Real floor = kRatio * std::abs(x[to_size(largest(x))]);
    std::vector<Index> candidates;
    for (std::size_t p = 0; p < x.size(); ++p)
    {
        if (std::abs(x[p]) >= floor)
        {
            candidates.push_back(to_index(p));
        }
    }
    return candidates[to_size(below(engine, to_index(candidates.size())))];
}

Index entering(const Basis &basis, Engine &engine)
{
    Index j = below(engine, to_index(basis.statuses().size()));
    while (basis.statuses()[to_size(j)] == Status::Basic)
    {
        j = below(engine, to_index(basis.statuses().size()));
    }
    return j;
}

class Sequence
{
  public:
    Sequence(Setting &setting, Matrix columns, Real u)
        : setting_(setting), columns_(std::move(columns)), basis_(slack_basis(columns_)),
          factor_(columns_, setting.tolerances, u)
    {
        refactor();
    }

    void refactor()
    {
        const Deficiency deficiency = factor_.refactor(basis_, setting_.timing);
        EXPECT_TRUE(deficiency.rejected.empty());
        meter_ = Meter{};
        meter_.total = built_of(factor_, columns_, basis_);
    }

    std::vector<Real> solved(std::vector<Real> x)
    {
        meter_.add(pass_of(factor_));
        EXPECT_EQ(factor_.solve(x), Next::Continue);
        return x;
    }

    Choice choice(Index j, Index position)
    {
        const std::vector<Real> x = solved(dense_column(columns_, j));
        return Choice{.exchange = {.position = position, .entering = j, .leaving = Status::Lower},
                      .pivot = x[to_size(position)]};
    }

    Choice draw(Engine &engine)
    {
        const Index j = entering(basis_, engine);
        const std::vector<Real> x = solved(dense_column(columns_, j));
        const Index position = leaving(x, engine);
        return Choice{.exchange = {.position = position, .entering = j, .leaving = Status::Lower},
                      .pivot = x[to_size(position)]};
    }

    Next replace(const Choice &choice)
    {
        meter_.add(pass_of(factor_));
        const Next next = factor_.replace(choice.exchange, choice.pivot);
        if (next == Next::Continue || next == Next::Refactor)
        {
            basis_.exchange(choice.exchange);
        }
        return next;
    }

    Index updates() const { return to_index(factor_.lu().updates().etas.steps.size()); }
    const Meter &meter() const { return meter_; }
    const Basis &basis() const { return basis_; }
    const Matrix &columns() const { return columns_; }
    Factor &factor() { return factor_; }

  private:
    Setting &setting_;
    Matrix columns_;
    Basis basis_;
    Factor factor_;
    Meter meter_;
};

Matrix dense_matrix(Index size)
{
    std::vector<Column> columns;
    for (Index j = 0; j < size; ++j)
    {
        Column column;
        for (Index i = 0; i < size; ++i)
        {
            column.push_back(Term{.row = i, .value = i == j ? 2.0 * size : 1.0});
        }
        columns.push_back(std::move(column));
    }
    return matrix_of(size, columns);
}

Matrix poor_matrix()
{
    return matrix_of(7,
                     {
                         {{0, 1.0}},
                         {{0, 1.0}, {1, 0x1p-26}},
                         {{0, 0x1p-20}, {1, 1.0}, {2, 1.0}},
                         {{3, 1.0}, {4, 3.0}, {5, 3.0}, {6, 3.0}},
                         {{3, 1.0}, {4, 3.0}, {5, -3.0}, {6, 2.0}},
                         {{4, 1.0}, {5, 2.0}, {6, 4.0}},
                         {{4, 2.0}, {5, -1.0}, {6, 3.0}},
                         {{0, 1.0}},
                     });
}

template <typename Action> std::string refused(Action action)
{
    return failure(action, ErrorKind::Internal);
}

class FactorTest : public testing::Test
{
  protected:
    Setting setting_;
};

}

static_assert(std::is_constructible_v<Factor, Matrix &, const Tolerances &, Real>);
static_assert(!std::is_constructible_v<Factor, Matrix, const Tolerances &, Real>);
static_assert(!std::is_constructible_v<Factor, const Matrix, const Tolerances &, Real>);

TEST_F(FactorTest, Slack)
{
    Engine engine(1);
    Sequence sequence(setting_, random_matrix(engine, kSize, kExtras), kThreshold);
    const Factors &factors = sequence.factor().lu().factors();
    EXPECT_TRUE(factors.lower.indices.empty());
    EXPECT_TRUE(factors.upper.indices.empty());
    for (Index i = 0; i < kSize; ++i)
    {
        const std::vector<Real> x = sequence.solved(unit_vector(kSize, i));
        const std::vector<Real> expected = dense_column(sequence.columns(), kSize + i);
        for (std::size_t p = 0; p < x.size(); ++p)
        {
            EXPECT_DOUBLE_EQ(x[p], expected[p]);
        }
    }
    EXPECT_EQ(sequence.factor().tally().refactors, 1);
    EXPECT_EQ(sequence.factor().tally().nonzeros, kSize);
}

TEST_F(FactorTest, Sequence)
{
    for (std::uint64_t seed = 0; seed < kSeeds; ++seed)
    {
        SCOPED_TRACE("seed " + std::to_string(seed));
        Engine engine(seed);
        Sequence sequence(setting_, random_matrix(engine, kSize, kExtras), kThreshold);
        for (Index s = 0; s < 4 * kSize; ++s)
        {
            if (sequence.replace(sequence.draw(engine)) != Next::Continue)
            {
                sequence.refactor();
            }
            expect_solves(sequence.factor().lu(), view_of(sequence.columns(), sequence.basis()));
        }
        EXPECT_GT(sequence.factor().tally().refactors, 2);
    }
}

TEST_F(FactorTest, Amortised)
{
    Index triggers = 0;
    for (std::uint64_t seed = 0; seed < kSeeds; ++seed)
    {
        SCOPED_TRACE("seed " + std::to_string(seed));
        Engine engine(seed);
        Sequence sequence(setting_, random_matrix(engine, kSize, kExtras), kThreshold);
        Meter last{.total = 1, .passes = 0};
        for (Index s = 0; s < 4 * kSize; ++s)
        {
            const Index before = sequence.updates();
            const Next next = sequence.replace(sequence.draw(engine));
            ASSERT_EQ(sequence.updates(), before + 1);
            EXPECT_FALSE(sequence.meter().above(last));
            const bool rises = sequence.meter().rises(pass_of(sequence.factor()));
            EXPECT_EQ(next, rises ? Next::Refactor : Next::Continue);
            last = sequence.meter();
            if (next != Next::Continue)
            {
                ++triggers;
                sequence.refactor();
                last = Meter{.total = 1, .passes = 0};
            }
        }
    }
    EXPECT_GT(triggers, 0);
}

TEST_F(FactorTest, Solves)
{
    Engine engine(2);
    Sequence idle(setting_, random_matrix(engine, kSize, kDense), kThreshold);
    Engine again(2);
    Sequence busy(setting_, random_matrix(again, kSize, kDense), kThreshold);
    Index idle_updates = 0;
    Index busy_updates = 0;
    while (idle.replace(idle.draw(engine)) == Next::Continue)
    {
        ++idle_updates;
    }
    const std::vector<Real> b(to_size(kSize), 1.0);
    while (busy.replace(busy.draw(again)) == Next::Continue)
    {
        ++busy_updates;
        for (Index k = 0; k < kDense; ++k)
        {
            busy.solved(b);
        }
    }
    EXPECT_LT(busy_updates, idle_updates);
}

TEST_F(FactorTest, Full)
{
    Sequence sequence(setting_, dense_matrix(kSize), kThreshold);
    Factor &factor = sequence.factor();
    const Exchange first{.position = 0, .entering = 0, .leaving = Status::Lower};
    EXPECT_EQ(sequence.replace({.exchange = first, .pivot = -2.0 * kSize}), Next::Continue);
    const Exchange second{.position = 1, .entering = 1, .leaving = Status::Lower};
    const Real pivot = -2.0 * kSize + 1.0 / (2.0 * kSize);
    EXPECT_EQ(sequence.replace({.exchange = second, .pivot = pivot}), Next::Refactor);
    EXPECT_EQ(sequence.updates(), 1);
    std::vector<Real> x(to_size(kSize), 1.0);
    refused([&] { std::ignore = factor.solve(x); });
    sequence.refactor();
    EXPECT_EQ(sequence.updates(), 0);
    expect_solves(factor.lu(), view_of(sequence.columns(), sequence.basis()));
}

TEST_F(FactorTest, Stale)
{
    const Matrix columns = poor_matrix();
    const Exchange exchange{.position = 0, .entering = 7, .leaving = Status::Lower};
    for (const Real u : {kThreshold, 1.0})
    {
        SCOPED_TRACE("threshold " + std::to_string(u));
        Basis basis = basis_with(7, 15, {0, 1, 2, 3, 4, 5, 6});
        Factor factor(columns, setting_.tolerances, u);
        ASSERT_TRUE(factor.refactor(basis, setting_.timing).rejected.empty());
        EXPECT_EQ(factor.replace(exchange, 1.0), Next::Refactor);
        EXPECT_TRUE(factor.lu().updates().etas.steps.empty());
        std::vector<Real> x(7, 1.0);
        refused([&] { std::ignore = factor.solve(x); });
        basis.exchange(exchange);
        ASSERT_TRUE(factor.refactor(basis, setting_.timing).rejected.empty());
        EXPECT_EQ(multiplier_violations(factor.lu().factors(), 1.0) > 0, u < 1.0);
        expect_solves(factor.lu(), view_of(columns, basis));
    }
}

TEST_F(FactorTest, Unstable)
{
    Engine engine(3);
    Sequence sequence(setting_, random_matrix(engine, kSize, kDense), kThreshold);
    for (Index s = 0; s < 2 * kSize; ++s)
    {
        if (sequence.replace(sequence.draw(engine)) != Next::Continue)
        {
            sequence.refactor();
        }
    }
    sequence.refactor();
    Factor &factor = sequence.factor();
    EXPECT_GT(multiplier_violations(factor.lu().factors(), 1.0), 0);
    Choice wrong = sequence.draw(engine);
    wrong.pivot *= 2.0;
    EXPECT_EQ(sequence.replace(wrong), Next::Repeat);
    std::vector<Real> x(to_size(kSize), 1.0);
    refused([&] { std::ignore = factor.solve(x); });
    refused([&] { std::ignore = factor.solve_transposed(x); });
    refused([&] { std::ignore = factor.replace(wrong.exchange, wrong.pivot); });
    sequence.refactor();
    EXPECT_EQ(multiplier_violations(factor.lu().factors(), 1.0), 0);
    EXPECT_EQ(sequence.replace(wrong), Next::Reject);
    expect_solves(factor.lu(), view_of(sequence.columns(), sequence.basis()));
    EXPECT_EQ(sequence.replace(sequence.draw(engine)), Next::Continue);
    EXPECT_EQ(sequence.replace(wrong), Next::Repeat);
    sequence.refactor();
    EXPECT_EQ(multiplier_violations(factor.lu().factors(), 1.0), 0);
}

TEST_F(FactorTest, Overflow)
{
    const Real tiny = 0x1p-900;
    Sequence sequence(setting_, matrix_of(1, {{Term{.row = 0, .value = tiny}}}), 1.0);
    EXPECT_EQ(sequence.replace(sequence.choice(0, 0)), Next::Continue);
    sequence.refactor();
    std::vector<Real> x{0x1p900};
    EXPECT_EQ(sequence.factor().solve(x), Next::Reject);
    x = {0x1p900};
    EXPECT_EQ(sequence.factor().solve_transposed(x), Next::Reject);
    x = {tiny};
    EXPECT_EQ(sequence.factor().solve(x), Next::Continue);
    EXPECT_TRUE(identical(x[0], 1.0));
}

TEST_F(FactorTest, OverflowRaised)
{
    const Real tiny = 0x1p-900;
    Sequence sequence(setting_, matrix_of(1, {{Term{.row = 0, .value = tiny}}}), kThreshold);
    EXPECT_EQ(sequence.replace(sequence.choice(0, 0)), Next::Continue);
    std::vector<Real> x{0x1p900};
    EXPECT_EQ(sequence.factor().solve(x), Next::Repeat);
    sequence.refactor();
    x = {0x1p900};
    EXPECT_EQ(sequence.factor().solve(x), Next::Reject);
}

TEST_F(FactorTest, Nonfinite)
{
    Engine engine(6);
    Sequence sequence(setting_, random_matrix(engine, kSize, kExtras), kThreshold);
    Factor &factor = sequence.factor();
    const Real infinite = std::numeric_limits<Real>::infinity();
    const std::string expected =
        "internal error: basis factor: entry 3 of the right-hand side is not finite";
    for (const Real bad : {infinite, -infinite, std::numeric_limits<Real>::quiet_NaN()})
    {
        SCOPED_TRACE(bad);
        std::vector<Real> x(to_size(kSize), 1.0);
        x[3] = bad;
        x[5] = bad;
        EXPECT_EQ(refused([&] { std::ignore = factor.solve(x); }), expected);
        EXPECT_EQ(refused([&] { std::ignore = factor.solve_transposed(x); }), expected);
        EXPECT_TRUE(identical(x[2], 1.0));
        sequence.solved(std::vector<Real>(to_size(kSize), 1.0));
    }
    EXPECT_EQ(factor.lu().counts().touched, 3 * pass_of(factor));
}

TEST_F(FactorTest, Unready)
{
    Engine engine(4);
    const Matrix columns = random_matrix(engine, kSize, kExtras);
    Factor factor(columns, setting_.tolerances, kThreshold);
    std::vector<Real> x(to_size(kSize), 1.0);
    EXPECT_NE(refused([&] { std::ignore = factor.solve(x); }).find("due"), std::string::npos);
    EXPECT_EQ(factor.tally().refactors, 0);
    EXPECT_EQ(factor.tally().nonzeros, 0);
}

TEST_F(FactorTest, OutOfRange)
{
    Engine engine(5);
    Sequence sequence(setting_, random_matrix(engine, kSize, kExtras), kThreshold);
    Factor &factor = sequence.factor();
    const auto replace = [&](Index position, Index entering)
    {
        const Exchange exchange{
            .position = position,
            .entering = entering,
            .leaving = Status::Lower,
        };
        std::ignore = factor.replace(exchange, 1.0);
    };
    const Index last = sequence.basis().logical(kSize - 1);
    for (const Index entering : {-1, last + 1, (std::numeric_limits<Index>::max)()})
    {
        const std::string name = "variable " + std::to_string(entering);
        EXPECT_EQ(refused([&] { replace(0, entering); }),
                  "internal error: basis factor: " + name + " is out of range");
    }
    failure([&] { replace(-1, 0); }, ErrorKind::InvalidArgument);
    failure([&] { replace(kSize, 0); }, ErrorKind::InvalidArgument);
    expect_solves(factor.lu(), view_of(sequence.columns(), sequence.basis()));
}

TEST_F(FactorTest, Statuses)
{
    const Matrix columns = matrix_of(2, {{{0, 1.0}}});
    Factor factor(columns, setting_.tolerances, kThreshold);
    const Basis fitting = basis_with(2, 3, {0, 2});
    ASSERT_TRUE(factor.refactor(fitting, setting_.timing).rejected.empty());
    const std::vector<Basis> misfits{
        basis_with(2, 4, {0, 2}),
        basis_with(2, 2, {0, 1}),
        basis_with(0, 0, {}),
    };
    for (const Basis &misfit : misfits)
    {
        const std::string count = std::to_string(misfit.statuses().size());
        const std::string message =
            refused([&] { std::ignore = factor.refactor(misfit, setting_.timing); });
        EXPECT_EQ(message, "internal error: basis factor: " + count + " statuses for 3 variables");
        expect_solves(factor.lu(), view_of(columns, fitting));
    }
    EXPECT_EQ(factor.tally().refactors, 1);
}

TEST_F(FactorTest, Empty)
{
    const Matrix columns = matrix_of(0, {});
    const Basis basis(0, {});
    Factor factor(columns, setting_.tolerances, kThreshold);
    EXPECT_TRUE(factor.refactor(basis, setting_.timing).rejected.empty());
    std::vector<Real> x;
    EXPECT_EQ(factor.solve(x), Next::Continue);
    EXPECT_EQ(factor.solve_transposed(x), Next::Continue);
}
