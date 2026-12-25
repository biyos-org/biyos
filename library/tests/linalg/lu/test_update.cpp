#include "basis.hpp"
#include "bounds.hpp"
#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "draws.hpp"
#include "growth.hpp"
#include "linalg/lu/lu.hpp"
#include "refusal.hpp"
#include "state.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Env;
using biyos::ErrorKind;
using biyos::identical;
using biyos::Index;
using biyos::Lookup;
using biyos::Offset;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_index;
using biyos::to_offset;
using biyos::to_size;
using biyos::Tolerances;
using biyos::linalg::Deficiency;
using biyos::linalg::Lu;
using biyos::linalg::lu::Counts;
using biyos::linalg::lu::Factors;
using biyos::linalg::lu::indices_of;
using biyos::linalg::lu::Link;
using biyos::linalg::lu::Update;
using biyos::linalg::lu::Updates;
using biyos::linalg::lu::Upper;
using biyos::test::agreement_of;
using biyos::test::Basis;
using biyos::test::basis_of;
using biyos::test::below;
using biyos::test::Column;
using biyos::test::Draw;
using biyos::test::Engine;
using biyos::test::failure;
using biyos::test::Growth;
using biyos::test::growth_of;
using biyos::test::linked;
using biyos::test::random_basis;
using biyos::test::random_vector;
using biyos::test::refusal;
using biyos::test::repaired;
using biyos::test::residual_violations;
using biyos::test::same;
using biyos::test::shuffled;
using biyos::test::Solved;
using biyos::test::Term;
using biyos::test::transposed_agreement_of;
using biyos::test::transposed_growth_of;
using biyos::test::transposed_violations;

constexpr std::uint64_t kSeeds = 4;
constexpr Index kSizes[] = {1, 5, 20, 50};
constexpr Index kExtras = 3;
constexpr Index kDense = 6;
constexpr Index kWide = 20;
constexpr Index kTall = 1000;
constexpr Index kTallSteps = 200;
constexpr Index kTallChecks = 25;
constexpr Real kThreshold = 0.1;
constexpr Real kStore = 1.0;
constexpr Real kRoomy = 100.0;
constexpr Real kTight = 0.05;
constexpr Real kRatio = 0.1;
constexpr Real kShift = 0x1p-20;

struct Entering
{
    std::vector<Index> rows;
    std::vector<Real> values;

    biyos::linalg::lu::Column column() const
    {
        return biyos::linalg::lu::Column{.rows = rows, .values = values};
    }
};

struct Tally
{
    Index done = 0;
    Index unstable = 0;
    Index full = 0;
};

struct Snapshot
{
    Factors factors;
    Updates updates;
    Counts counts;
    std::vector<Real> x;
    std::vector<Real> y;
};

struct Answers
{
    std::vector<Real> b;
    std::vector<Real> x;
    std::vector<Real> y;
};

struct Violations
{
    Index direct;
    Index transposed;
};

class LuUpdateTest : public testing::Test
{
  protected:
    const Deficiency &factored(Lu &lu, const Basis &basis)
    {
        return lu.factor(basis.source(), basis.chosen, kThreshold, timing_);
    }
    void refactor(Lu &lu, Basis &basis);
    Update step(Lu &lu, Basis &basis, Engine &engine);
    Tally sequence(std::uint64_t seed, Index size);

    Env env_;
    TimingTree tree_;
    Timing timing_{env_.stream(), tree_};
    Tolerances tolerances_{Lookup(env_.options())};
};

Entering column_of(const Basis &basis, Index j)
{
    const Index width = basis.columns.width();
    if (j >= width)
    {
        return Entering{.rows = {j - width}, .values = {biyos::linalg::value_of(basis.logical)}};
    }
    const std::span<const Index> rows = basis.columns.column(j);
    const std::size_t first = to_size(basis.columns.starts()[to_size(j)]);
    Entering result;
    for (std::size_t k = 0; k < rows.size(); ++k)
    {
        result.rows.push_back(rows[k]);
        result.values.push_back(basis.values[first + k]);
    }
    return result;
}

std::vector<Real> dense_of(Index size, const Entering &a)
{
    std::vector<Real> x(to_size(size), 0.0);
    for (std::size_t k = 0; k < a.rows.size(); ++k)
    {
        x[to_size(a.rows[k])] = a.values[k];
    }
    return x;
}

Real pivot_of(Lu &lu, Index position, const Entering &a)
{
    std::vector<Real> y(lu.factors().pivots.size(), 0.0);
    y[to_size(position)] = 1.0;
    lu.solve_transposed(y);
    Real pivot = 0.0;
    for (std::size_t k = 0; k < a.rows.size(); ++k)
    {
        pivot += a.values[k] * y[to_size(a.rows[k])];
    }
    return pivot;
}

Index leaving(Lu &lu, const Entering &a, Engine &engine)
{
    std::vector<Real> x = dense_of(to_index(lu.factors().pivots.size()), a);
    lu.solve(x);
    Real largest = 0.0;
    for (const Real value : x)
    {
        largest = (std::max)(largest, std::abs(value));
    }
    std::vector<Index> candidates;
    for (std::size_t p = 0; p < x.size(); ++p)
    {
        if (std::abs(x[p]) >= kRatio * largest)
        {
            candidates.push_back(to_index(p));
        }
    }
    return candidates[to_size(below(engine, to_index(candidates.size())))];
}

Basis slack_basis(Engine &engine, Index size, Index extras)
{
    Basis basis = random_basis(engine, Draw{.size = size, .extras = extras, .spread = 0});
    const std::vector<Index> rows = shuffled(engine, size);
    for (std::size_t t = 0; t < rows.size(); ++t)
    {
        basis.chosen[t] = size + rows[t];
    }
    return basis;
}

Basis structural_basis(Engine &engine, Index size)
{
    return random_basis(engine, Draw{.size = size, .extras = kDense, .spread = 0});
}

std::vector<Real> solved(Lu &lu, std::span<const Real> b)
{
    std::vector<Real> x(b.begin(), b.end());
    lu.solve(x);
    return x;
}

std::vector<Real> solved_transposed(Lu &lu, std::span<const Real> c)
{
    std::vector<Real> y(c.begin(), c.end());
    lu.solve_transposed(y);
    return y;
}

Answers answers_of(Lu &lu, const Basis &basis)
{
    Engine engine(basis.chosen.size());
    const std::vector<Real> b = random_vector(engine, basis.columns.height());
    return Answers{.b = b, .x = solved(lu, b), .y = solved_transposed(lu, b)};
}

void expect_residuals(const Lu &lu, const Basis &basis, const Answers &answers)
{
    const Solved direct{.rhs = answers.b, .solution = answers.x};
    EXPECT_EQ(residual_violations(basis, direct, growth_of(lu, answers.x)), 0);
    const Solved transposed{.rhs = answers.b, .solution = answers.y};
    EXPECT_EQ(transposed_violations(basis, transposed, transposed_growth_of(lu, answers.y)), 0);
}

Violations violations_of(const Lu &lu, const Basis &basis, const Answers &answers)
{
    const Solved direct{.rhs = answers.b, .solution = answers.x};
    const Solved transposed{.rhs = answers.b, .solution = answers.y};
    const Growth growth = transposed_growth_of(lu, answers.y);
    return Violations{
        .direct = agreement_of(basis, direct, growth_of(lu, answers.x)).violations,
        .transposed = transposed_agreement_of(basis, transposed, growth).violations,
    };
}

void expect_solves(Lu &lu, const Basis &basis)
{
    const Answers answers = answers_of(lu, basis);
    expect_residuals(lu, basis, answers);
    const Violations violations = violations_of(lu, basis, answers);
    EXPECT_EQ(violations.direct, 0);
    EXPECT_EQ(violations.transposed, 0);
}

Index row_for(Lu &lu, Index position)
{
    std::vector<Real> y(lu.factors().pivots.size(), 0.0);
    y[to_size(position)] = 1.0;
    lu.solve_transposed(y);
    const auto largest = std::ranges::max_element(y, {}, [](Real v) { return std::abs(v); });
    return to_index(static_cast<std::size_t>(largest - y.begin()));
}

Update replace_at(Lu &lu, Basis &basis, Index position, Index entering)
{
    const Entering a = column_of(basis, entering);
    const Update update = lu.replace(position, a.column(), pivot_of(lu, position, a));
    if (update == Update::Done)
    {
        basis.chosen[to_size(position)] = entering;
    }
    return update;
}

Index logical_for(Lu &lu, const Basis &basis, Index position)
{
    return basis.columns.width() + row_for(lu, position);
}

std::vector<Column> columns_of(const Basis &basis)
{
    std::vector<Column> columns;
    for (Index j = 0; j < basis.columns.width(); ++j)
    {
        const Entering a = column_of(basis, j);
        Column column;
        for (std::size_t k = 0; k < a.rows.size(); ++k)
        {
            column.push_back(Term{.row = a.rows[k], .value = a.values[k]});
        }
        columns.push_back(std::move(column));
    }
    return columns;
}

Basis with_column(const Basis &basis, const Column &extra)
{
    const Index width = basis.columns.width();
    std::vector<Column> columns = columns_of(basis);
    columns.push_back(extra);
    std::vector<Index> chosen = basis.chosen;
    for (Index &j : chosen)
    {
        j += j >= width ? 1 : 0;
    }
    return basis_of(basis.columns.height(), columns, std::move(chosen));
}

Column ones(Index size)
{
    Column column;
    for (Index i = 0; i < size; ++i)
    {
        column.push_back(Term{.row = i, .value = 1.0});
    }
    return column;
}

Snapshot snapshot_of(Lu &lu)
{
    const Index size = to_index(lu.factors().pivots.size());
    Engine engine(to_size(size));
    const std::vector<Real> b = random_vector(engine, size);
    const Counts counts = lu.counts();
    return Snapshot{.factors = lu.factors(),
                    .updates = lu.updates(),
                    .counts = counts,
                    .x = solved(lu, b),
                    .y = solved_transposed(lu, b)};
}

void expect_unchanged(Lu &lu, const Snapshot &before)
{
    const Snapshot after = snapshot_of(lu);
    EXPECT_TRUE(same(before.factors, after.factors));
    EXPECT_TRUE(same(before.updates, after.updates));
    EXPECT_EQ(before.counts.lower, after.counts.lower);
    EXPECT_EQ(before.counts.etas, after.counts.etas);
    EXPECT_EQ(before.counts.upper, after.counts.upper);
    EXPECT_TRUE(same(before.x, after.x));
    EXPECT_TRUE(same(before.y, after.y));
}

void count(Tally &tally, Update update)
{
    switch (update)
    {
    case Update::Done:
        ++tally.done;
        return;
    case Update::Unstable:
        ++tally.unstable;
        return;
    case Update::Full:
        ++tally.full;
        return;
    }
}

Counts recount(const Lu &lu)
{
    const Factors &factors = lu.factors();
    const Updates &updates = lu.updates();
    Counts counts{.lower = 0, .etas = 0, .upper = to_offset(factors.pivots.size()), .touched = 0};
    for (std::size_t k = 0; k < factors.pivots.size(); ++k)
    {
        counts.lower += to_offset(indices_of(factors.lower, to_index(k)).size());
        counts.upper += updates.upper.rows.length(to_index(k));
    }
    for (std::size_t e = 0; e < updates.etas.steps.size(); ++e)
    {
        counts.etas += to_offset(indices_of(updates.etas.file, to_index(e)).size());
    }
    return counts;
}

void LuUpdateTest::refactor(Lu &lu, Basis &basis)
{
    const Deficiency &deficiency = factored(lu, basis);
    if (!deficiency.rejected.empty())
    {
        basis = repaired(basis, deficiency);
        lu.complete();
    }
}

Update LuUpdateTest::step(Lu &lu, Basis &basis, Engine &engine)
{
    const Index entering = below(engine, basis.columns.width());
    const Entering a = column_of(basis, entering);
    const Index position = leaving(lu, a, engine);
    const Update update = lu.replace(position, a.column(), pivot_of(lu, position, a));
    basis.chosen[to_size(position)] = entering;
    if (update != Update::Done)
    {
        refactor(lu, basis);
    }
    return update;
}

Tally LuUpdateTest::sequence(std::uint64_t seed, Index size)
{
    Engine engine(seed);
    Basis basis = slack_basis(engine, size, kExtras);
    Lu lu(tolerances_, kStore);
    refactor(lu, basis);
    Tally tally;
    for (Index s = 0; s < 2 * size; ++s)
    {
        count(tally, step(lu, basis, engine));
        expect_residuals(lu, basis, answers_of(lu, basis));
        EXPECT_TRUE(linked(lu.updates().upper));
    }
    expect_solves(lu, basis);
    return tally;
}

}

TEST_F(LuUpdateTest, Sequence)
{
    for (std::uint64_t seed = 0; seed < kSeeds; ++seed)
    {
        for (const Index size : kSizes)
        {
            SCOPED_TRACE("seed " + std::to_string(seed) + " size " + std::to_string(size));
            const Tally tally = sequence(seed, size);
            EXPECT_GT(tally.done, 0);
        }
    }
}

TEST_F(LuUpdateTest, Perturbed)
{
    Engine engine(15);
    Basis basis = structural_basis(engine, kWide);
    Lu lu(tolerances_, kStore);
    refactor(lu, basis);
    EXPECT_EQ(replace_at(lu, basis, 6, logical_for(lu, basis, 6)), Update::Done);
    Answers answers = answers_of(lu, basis);
    answers.x[3] *= 1.0 + kShift;
    answers.y[3] *= 1.0 + kShift;
    const Violations violations = violations_of(lu, basis, answers);
    EXPECT_GT(violations.direct, 0);
    EXPECT_GT(violations.transposed, 0);
}

TEST_F(LuUpdateTest, Tall)
{
    Engine engine(1);
    Basis basis = slack_basis(engine, kTall, kExtras);
    Lu lu(tolerances_, kStore);
    refactor(lu, basis);
    Tally tally;
    for (Index s = 0; s < kTallSteps; ++s)
    {
        count(tally, step(lu, basis, engine));
        if ((s + 1) % kTallChecks == 0)
        {
            expect_residuals(lu, basis, answers_of(lu, basis));
        }
    }
    EXPECT_GT(tally.done, 0);
    EXPECT_TRUE(linked(lu.updates().upper));
}

TEST_F(LuUpdateTest, Twice)
{
    Engine engine(2);
    Basis basis = structural_basis(engine, kWide);
    Lu lu(tolerances_, kStore);
    refactor(lu, basis);
    const Index position = 3;
    for (Index k = 0; k < 2; ++k)
    {
        const Index entering = logical_for(lu, basis, position);
        EXPECT_EQ(replace_at(lu, basis, position, entering), Update::Done);
        expect_solves(lu, basis);
    }
    EXPECT_EQ(lu.updates().etas.steps.size(), 2U);
    EXPECT_TRUE(linked(lu.updates().upper));
}

TEST_F(LuUpdateTest, Last)
{
    Engine engine(3);
    Basis basis = structural_basis(engine, kWide);
    Lu lu(tolerances_, kStore);
    refactor(lu, basis);
    const Index step = lu.updates().upper.order.back();
    const Index position = lu.factors().positions[to_size(step)];
    EXPECT_EQ(replace_at(lu, basis, position, logical_for(lu, basis, position)), Update::Done);
    EXPECT_EQ(lu.counts().etas, 0);
    EXPECT_EQ(lu.updates().etas.steps.size(), 1U);
    EXPECT_EQ(lu.updates().upper.order.back(), step);
    expect_solves(lu, basis);
}

TEST_F(LuUpdateTest, FullSpike)
{
    Engine engine(4);
    Basis basis = with_column(structural_basis(engine, kWide), ones(kWide));
    Lu lu(tolerances_, kStore);
    refactor(lu, basis);
    const Entering a = column_of(basis, kWide);
    const Index position = leaving(lu, a, engine);
    EXPECT_EQ(replace_at(lu, basis, position, kWide), Update::Done);
    EXPECT_EQ(lu.updates().upper.columns.length(position), kWide - 1);
    expect_solves(lu, basis);
    EXPECT_TRUE(linked(lu.updates().upper));
}

TEST_F(LuUpdateTest, Restore)
{
    Tally tally;
    for (Index position = 0; position < kWide; ++position)
    {
        SCOPED_TRACE("position " + std::to_string(position));
        Engine engine(5);
        Basis basis = structural_basis(engine, kWide);
        const Basis original = basis;
        Lu lu(tolerances_, kStore);
        refactor(lu, basis);
        const Index kept = basis.chosen[to_size(position)];
        if (replace_at(lu, basis, position, logical_for(lu, basis, position)) != Update::Done)
        {
            continue;
        }
        const Snapshot before = snapshot_of(lu);
        const Update update = replace_at(lu, basis, position, kept);
        count(tally, update);
        if (update == Update::Done)
        {
            EXPECT_EQ(basis.chosen, original.chosen);
            expect_solves(lu, basis);
        }
        else
        {
            expect_unchanged(lu, before);
        }
    }
    EXPECT_GT(tally.done, 0);
    EXPECT_EQ(tally.full, 0);
}

TEST_F(LuUpdateTest, Itself)
{
    Engine engine(6);
    Basis basis = structural_basis(engine, kWide);
    Lu lu(tolerances_, kStore);
    refactor(lu, basis);
    const Index position = 11;
    EXPECT_EQ(replace_at(lu, basis, position, basis.chosen[to_size(position)]), Update::Done);
    expect_solves(lu, basis);
}

TEST_F(LuUpdateTest, NearSingular)
{
    Engine engine(7);
    Basis basis = structural_basis(engine, kWide);
    Lu lu(tolerances_, kStore);
    refactor(lu, basis);
    EXPECT_EQ(replace_at(lu, basis, 2, logical_for(lu, basis, 2)), Update::Done);
    const Entering copy = column_of(basis, basis.chosen[1]);
    const Snapshot before = snapshot_of(lu);
    EXPECT_EQ(lu.replace(0, copy.column(), pivot_of(lu, 0, copy)), Update::Unstable);
    expect_unchanged(lu, before);
    EXPECT_EQ(replace_at(lu, basis, 0, logical_for(lu, basis, 0)), Update::Done);
    expect_solves(lu, basis);
}

TEST_F(LuUpdateTest, Overflowed)
{
    const std::vector<Column> columns{
        {Term{.row = 0, .value = 1.0}, Term{.row = 1, .value = -1.0}},
        {Term{.row = 0, .value = 1.0}, Term{.row = 1, .value = 1.0}},
        {Term{.row = 2, .value = 1.0}},
    };
    const Basis basis = basis_of(3, columns, {0, 1, 2});
    Lu lu(tolerances_, kStore);
    factored(lu, basis);
    const Snapshot before = snapshot_of(lu);
    const Entering a{.rows = {0, 1, 2}, .values = {1e308, -1e308, 1e308}};
    EXPECT_EQ(lu.replace(2, a.column(), 1e308), Update::Unstable);
    expect_unchanged(lu, before);
    expect_solves(lu, basis);
}

TEST_F(LuUpdateTest, Nonfinite)
{
    const std::vector<Column> columns{
        {Term{.row = 0, .value = 1.0}},
        {Term{.row = 0, .value = 2.0}, Term{.row = 1, .value = 1.0}},
        {Term{.row = 0, .value = -2.0}, Term{.row = 2, .value = 1.0}},
        {Term{.row = 3, .value = 1.0}},
    };
    const Basis basis = basis_of(4, columns, {0, 1, 2, 3});
    Lu lu(tolerances_, kStore);
    factored(lu, basis);
    const Entering unit{.rows = {0}, .values = {1.0}};
    ASSERT_EQ(lu.replace(0, unit.column(), 1.0), Update::Done);
    const Snapshot before = snapshot_of(lu);
    const std::vector<Entering> lost{
        Entering{.rows = {1, 3}, .values = {1e308, 1e300}},
        Entering{.rows = {1, 2, 3}, .values = {1e308, 1e308, 1e300}},
    };
    for (const Entering &a : lost)
    {
        EXPECT_EQ(lu.replace(3, a.column(), 1e300), Update::Unstable);
        expect_unchanged(lu, before);
    }
    const Entering finite{.rows = {1, 3}, .values = {8e307, 1e300}};
    EXPECT_EQ(lu.replace(3, finite.column(), 1e300), Update::Done);
}

TEST_F(LuUpdateTest, Floor)
{
    const Basis basis = basis_of(2, {}, {0, 1});
    Lu lu(tolerances_, kStore);
    factored(lu, basis);
    const Snapshot before = snapshot_of(lu);
    const Entering tiny{.rows = {0, 1}, .values = {1.0, 1e-15}};
    EXPECT_EQ(lu.replace(1, tiny.column(), 1e-15), Update::Unstable);
    expect_unchanged(lu, before);
    const Entering small{.rows = {0, 1}, .values = {1.0, 1e-3}};
    EXPECT_EQ(lu.replace(1, small.column(), 1e-3), Update::Done);
}

TEST_F(LuUpdateTest, Zeros)
{
    const Basis basis = basis_of(3, {}, {0, 1, 2});
    Lu lu(tolerances_, kStore);
    factored(lu, basis);
    const Offset room = lu.updates().room;
    const Entering unit{.rows = {1}, .values = {1.0}};
    EXPECT_EQ(lu.replace(1, unit.column(), 1.0), Update::Done);
    EXPECT_EQ(lu.counts().upper, 3);
    EXPECT_EQ(lu.updates().room, room - 1);
}

TEST_F(LuUpdateTest, TransposedNoise)
{
    const std::vector<Column> columns{
        {Term{.row = 0, .value = 1.0}},
        {Term{.row = 0, .value = 1.0}, Term{.row = 1, .value = 3.0}},
        {Term{.row = 1, .value = 1.0}, Term{.row = 2, .value = 1.0}},
    };
    const std::vector<Real> c{5.0, 5.0, 0.0};
    const std::vector<Real> expected{5.0, 0.0, 0.0};
    const std::vector<std::vector<Index>> orders{{0}, {1, 0}};
    for (const std::vector<Index> &order : orders)
    {
        Basis basis = basis_of(3, columns, {0, 1, 2});
        Lu lu(tolerances_, kRoomy);
        factored(lu, basis);
        for (const Index position : order)
        {
            ASSERT_EQ(replace_at(lu, basis, position, position), Update::Done);
        }
        EXPECT_EQ(solved_transposed(lu, c), expected);
    }
}

TEST_F(LuUpdateTest, Room)
{
    const Basis basis = basis_of(2, {}, {0, 1});
    Lu lu(tolerances_, kStore);
    factored(lu, basis);
    Upper upper;
    load(upper, lu.factors(), 2, 0);
    insert(upper, 0, 1, 1.0);
    const std::string expected = "internal error: LU update: ran out of room for U";
    EXPECT_EQ(failure([&] { insert(upper, 1, 0, 1.0); }, ErrorKind::Internal), expected);
    EXPECT_EQ(failure([&] { reserve_column(upper, 0, 3); }, ErrorKind::Internal), expected);
}

TEST_F(LuUpdateTest, Disagreeing)
{
    Engine engine(8);
    Basis basis = structural_basis(engine, kWide);
    Lu lu(tolerances_, kStore);
    refactor(lu, basis);
    EXPECT_EQ(replace_at(lu, basis, 4, logical_for(lu, basis, 4)), Update::Done);
    const Index position = 9;
    const Entering a = column_of(basis, logical_for(lu, basis, position));
    const Real pivot = pivot_of(lu, position, a);
    const Snapshot before = snapshot_of(lu);
    for (const Real wrong : {2.0 * pivot, -pivot, 0.0, pivot * (1.0 + 0x1p-24)})
    {
        EXPECT_EQ(lu.replace(position, a.column(), wrong), Update::Unstable);
        expect_unchanged(lu, before);
    }
}

TEST_F(LuUpdateTest, Rounded)
{
    Engine engine(8);
    Basis basis = structural_basis(engine, kWide);
    Lu lu(tolerances_, kStore);
    refactor(lu, basis);
    const Index position = 9;
    const Entering a = column_of(basis, logical_for(lu, basis, position));
    const Real rounded = pivot_of(lu, position, a) * (1.0 + 0x1p-40);
    EXPECT_EQ(lu.replace(position, a.column(), rounded), Update::Done);
}

TEST_F(LuUpdateTest, Empty)
{
    Engine engine(9);
    Basis basis = structural_basis(engine, kWide);
    Lu lu(tolerances_, kStore);
    refactor(lu, basis);
    const Snapshot before = snapshot_of(lu);
    EXPECT_EQ(lu.replace(5, Entering{}.column(), 0.0), Update::Unstable);
    expect_unchanged(lu, before);
}

TEST_F(LuUpdateTest, One)
{
    const Basis single = basis_of(1, {{Term{.row = 0, .value = 2.0}}}, {0});
    Lu lu(tolerances_, kStore);
    factored(lu, single);
    const Entering a{.rows = {0}, .values = {4.0}};
    EXPECT_EQ(lu.replace(0, a.column(), 2.0), Update::Done);
    const std::vector<Real> b{8.0};
    EXPECT_TRUE(identical(solved(lu, b)[0], 2.0));
    EXPECT_TRUE(identical(solved_transposed(lu, b)[0], 2.0));
    EXPECT_EQ(lu.replace(0, Entering{}.column(), 0.0), Update::Unstable);
}

TEST_F(LuUpdateTest, Store)
{
    Engine engine(10);
    Basis basis = structural_basis(engine, kWide);
    Lu tight(tolerances_, kTight);
    Lu twin(tolerances_, kRoomy);
    refactor(tight, basis);
    refactor(twin, basis);
    const Counts counts = tight.counts();
    const Real wanted = std::ceil(kTight * static_cast<Real>(counts.lower + counts.upper));
    EXPECT_EQ(tight.updates().room, static_cast<Offset>(wanted));
    bool full = false;
    for (Index s = 0; s < kWide && !full; ++s)
    {
        const Index position = below(engine, kWide);
        const Entering a = column_of(basis, logical_for(twin, basis, position));
        const Real pivot = pivot_of(twin, position, a);
        const Offset etas = twin.counts().etas;
        ASSERT_EQ(twin.replace(position, a.column(), pivot), Update::Done);
        const Offset spike = twin.updates().upper.columns.length(position);
        const Offset consumed = 1 + twin.counts().etas - etas + spike;
        const Offset room = tight.updates().room;
        const Snapshot before = snapshot_of(tight);
        full = consumed > room;
        EXPECT_EQ(tight.replace(position, a.column(), pivot), full ? Update::Full : Update::Done);
        EXPECT_EQ(tight.updates().room, full ? room : room - consumed);
        if (full)
        {
            expect_unchanged(tight, before);
        }
    }
    EXPECT_TRUE(full);
}

TEST_F(LuUpdateTest, NoStore)
{
    Engine engine(11);
    Basis basis = structural_basis(engine, kWide);
    Lu lu(tolerances_, 0.0);
    refactor(lu, basis);
    EXPECT_EQ(lu.updates().room, 0);
    const Snapshot before = snapshot_of(lu);
    const Entering a = column_of(basis, logical_for(lu, basis, 0));
    EXPECT_EQ(lu.replace(0, a.column(), pivot_of(lu, 0, a)), Update::Full);
    expect_unchanged(lu, before);
}

TEST_F(LuUpdateTest, Counts)
{
    Engine engine(12);
    Basis basis = structural_basis(engine, kWide);
    Lu lu(tolerances_, kStore);
    refactor(lu, basis);
    EXPECT_EQ(lu.counts().touched, 0);
    for (Index s = 0; s < kWide / 2; ++s)
    {
        const Index position = below(engine, kWide);
        replace_at(lu, basis, position, logical_for(lu, basis, position));
        const Counts counts = lu.counts();
        const Counts expected = recount(lu);
        EXPECT_EQ(counts.lower, expected.lower);
        EXPECT_EQ(counts.etas, expected.etas);
        EXPECT_EQ(counts.upper, expected.upper);
        std::vector<Real> x(to_size(kWide), 1.0);
        const Offset touched = counts.lower + counts.etas + counts.upper;
        lu.solve(x);
        EXPECT_EQ(lu.counts().touched, counts.touched + touched);
        lu.solve_transposed(x);
        EXPECT_EQ(lu.counts().touched, counts.touched + 2 * touched);
    }
    refactor(lu, basis);
    EXPECT_EQ(lu.counts().touched, 0);
}

TEST_F(LuUpdateTest, Refused)
{
    Engine engine(13);
    Basis basis = structural_basis(engine, kWide);
    Lu lu(tolerances_, kStore);
    const Entering a = column_of(basis, kWide);
    refusal([&] { lu.replace(0, a.column(), 1.0); });
    refactor(lu, basis);
    const Snapshot before = snapshot_of(lu);
    const Real nan = std::numeric_limits<Real>::quiet_NaN();
    const Real infinity = std::numeric_limits<Real>::infinity();
    for (const Index position : {-1, kWide})
    {
        refusal([&] { lu.replace(position, a.column(), 1.0); });
    }
    for (const Real pivot : {nan, infinity, -infinity})
    {
        refusal([&] { lu.replace(0, a.column(), pivot); });
    }
    const std::vector<Entering> bad{
        Entering{.rows = {-1}, .values = {1.0}},
        Entering{.rows = {kWide}, .values = {1.0}},
        Entering{.rows = {1, 1}, .values = {1.0, 2.0}},
        Entering{.rows = {1, 2}, .values = {1.0}},
        Entering{.rows = {1}, .values = {1.0, 2.0}},
        Entering{.rows = {1}, .values = {nan}},
        Entering{.rows = {1, 2}, .values = {1.0, infinity}},
    };
    for (const Entering &column : bad)
    {
        refusal([&] { lu.replace(0, column.column(), 1.0); });
    }
    expect_unchanged(lu, before);
}

TEST_F(LuUpdateTest, Deficient)
{
    const std::vector<Column> columns{
        {Term{.row = 0, .value = 1.0}},
        {Term{.row = 0, .value = 1.0}},
    };
    const Basis basis = basis_of(2, columns, {0, 1});
    Lu lu(tolerances_, kStore);
    EXPECT_FALSE(factored(lu, basis).rejected.empty());
    const Entering a{.rows = {1}, .values = {1.0}};
    refusal([&] { lu.replace(0, a.column(), 1.0); });
    lu.complete();
    const Index rejected = lu.factors().positions.back();
    EXPECT_EQ(lu.replace(rejected, a.column(), pivot_of(lu, rejected, a)), Update::Done);
}

TEST_F(LuUpdateTest, StoreRefused)
{
    const Real nan = std::numeric_limits<Real>::quiet_NaN();
    const Real infinity = std::numeric_limits<Real>::infinity();
    for (const Real store : {-1.0, nan, infinity})
    {
        refusal([&] { Lu lu(tolerances_, store); });
    }
    Engine engine(14);
    const Basis basis = structural_basis(engine, kWide);
    Lu lu(tolerances_, (std::numeric_limits<Real>::max)());
    refusal([&] { factored(lu, basis); });
    refusal([&] { lu.factors(); });
}
