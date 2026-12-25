#include "backward.hpp"
#include "basis.hpp"
#include "bounds.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "dense.hpp"
#include "draws.hpp"
#include "entering.hpp"
#include "linalg/lu/lu.hpp"
#include "linalg/vector/norm.hpp"
#include "state.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <span>
#include <string_view>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Lookup;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_index;
using biyos::to_size;
using biyos::Tolerances;
using biyos::linalg::Deficiency;
using biyos::linalg::infinity_norm;
using biyos::linalg::Logical;
using biyos::linalg::Lu;
using biyos::linalg::lu::Etas;
using biyos::linalg::lu::Factors;
using biyos::linalg::lu::indices_of;
using biyos::linalg::lu::Update;
using biyos::linalg::lu::Updates;
using biyos::linalg::lu::values_of;
using biyos::test::Accuracy;
using biyos::test::accuracy_of;
using biyos::test::Basis;
using biyos::test::basis_of;
using biyos::test::below;
using biyos::test::Column;
using biyos::test::Dense;
using biyos::test::dense_of;
using biyos::test::Draw;
using biyos::test::dyadic;
using biyos::test::Engine;
using biyos::test::gamma;
using biyos::test::random_basis;
using biyos::test::random_vector;
using biyos::test::repaired;
using biyos::test::replace_at;
using biyos::test::same;
using biyos::test::Term;
using biyos::test::zeros;

constexpr Real kThreshold = 0.1;
constexpr Real kStore = 100.0;
constexpr Real kHalfDigits = 0x1p-26;

constexpr Index kDependentSize = 10;
constexpr Real kDependent[][kDependentSize] = {
    {0.0030533922662928335,
     -0.0007048396883539632,
     0.00090579663469247289,
     -0.0011185804577763636,
     -0.0026282356713437038,
     9.5722929927772877e-05,
     0.0010483295734564125,
     0.0066094892240798541,
     -0.0071875022483693886,
     -0.0064224268438340375},
    {-0.434857523025443,
     0.81409233324697228,
     -0.24547366494187361,
     -0.34965020793626944,
     0.88343115859769328,
     0.90330036029324323,
     0.99935181767140069,
     -0.68149255057519542,
     0.45888859682354943,
     -0.22294067307198973},
    {0.32515516889048568,
     -0.50767442989247669,
     1.0217020399634107,
     -1.721870419459989,
     -0.78472653677781956,
     -1.5335096481666191,
     -1.1978379770288572,
     -0.81555951493402623,
     -1.1261225041985639,
     -0.90517232850665774},
    {6.5454938044673354e-06,
     -3.7943937800259445e-06,
     3.1654833955230234e-06,
     6.1041509811033252e-06,
     7.6165024136729745e-06,
     -1.6094505659947967e-06,
     -3.8303287063123173e-06,
     2.0918820492243052e-06,
     7.7094858918059876e-06,
     -8.1675748377899392e-06},
    {-0.24205153544887092,
     0.89011195526064646,
     -0.3748236860786045,
     0.060168366742796797,
     -0.40282656123591187,
     0.84845379466992443,
     0.67048297789847999,
     0.4819105974313842,
     0.072472167283635258,
     -0.4830897958371323},
    {0.80019276325686661,
     -0.92457146917809985,
     -0.026303029430681635,
     -0.27286479082912185,
     0.61393061167565777,
     0.88743189505341746,
     0.65240893668977895,
     -0.85595509148570992,
     -0.4630036624851317,
     0.58411099520595533},
    {0.66204520440264125,
     -0.075273551885201462,
     0.3507456709805723,
     0.30694340620217453,
     0.86762021628348651,
     0.8164607783317257,
     -0.095187016716367534,
     0.85196219386088234,
     0.8524448514377323,
     -0.68394062432761249},
    {0.16563097671153568,
     -0.25454205463459229,
     0.51175681661639782,
     -0.86205379018777084,
     -0.39499150406025346,
     -0.76665910115338176,
     -0.59787065894097213,
     -0.40117026824293328,
     -0.57024875434765132,
     -0.45900859109716291},
    {-0.25191892072695143,
     0.91072570391534513,
     0.92213258664810893,
     0.85018702000788093,
     -0.36462798682284892,
     -0.41474533413649706,
     -0.17595753155402682,
     0.6959933061712209,
     0.12117342760432259,
     0.79880367646797512},
};

constexpr Real kSmall = 0x1p-20;
constexpr Real kTiny = 1e-6;
constexpr int kShift = 30;
constexpr std::size_t kSeeds = 64;
constexpr Index kSize = 10;
constexpr Index kExtras = 3;
constexpr Index kColumns = 40;
constexpr Index kSteps = 40;
constexpr int kExponents = 56;

struct Exchange
{
    Index position;
    Update update;
};

struct Case
{
    std::string_view name;
    std::vector<Column> columns;
    std::vector<Exchange> exchanges;
};

class LuGrowthTest : public testing::Test
{
  protected:
    void refactor(Lu &lu, const Basis &basis)
    {
        ASSERT_TRUE(lu.factor(basis.source(), basis.chosen, kThreshold, timing_).rejected.empty());
    }
    void expect_updates(const Case &example);
    Index sequence(std::uint64_t seed);

    Env env_;
    TimingTree tree_;
    Timing timing_{env_.stream(), tree_};
    Tolerances tolerances_{Lookup(env_.options())};
};

Column full_column(std::span<const Real> values)
{
    Column column;
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        column.push_back(Term{.row = to_index(i), .value = values[i]});
    }
    return column;
}

Basis dependent_basis()
{
    std::vector<Column> columns;
    for (const auto &values : kDependent)
    {
        columns.push_back(full_column(values));
    }
    const Index width = to_index(columns.size());
    Basis basis = basis_of(kDependentSize, columns, {0, width + 3, 1, 2, 3, 4, 5, 6, 7, 8});
    basis.logical = Logical::Negated;
    return basis;
}

void expect_accurate(Lu &lu, const Basis &basis)
{
    const Accuracy accuracy = accuracy_of(lu, basis);
    EXPECT_LE(accuracy.solved, kHalfDigits);
    EXPECT_LE(accuracy.refined, gamma(basis.columns.height() + 1));
}

Basis basis_of(const Case &example)
{
    const Index size = to_index(example.columns.size() - example.exchanges.size());
    std::vector<Index> chosen(to_size(size));
    std::iota(chosen.begin(), chosen.end(), 0);
    return basis_of(size, example.columns, chosen);
}

std::vector<Case> cases()
{
    return {
        Case{
            .name = "row at the limit",
            .columns = {{{0, 1.0}}, {{0, 1.0}, {1, kHalfDigits}}, {{1, 1.0}, {2, 1.0}}, {{0, 1.0}}},
            .exchanges = {{0, Update::Done}}},
        Case{.name = "row above the limit",
             .columns = {{{0, 1.0}},
                         {{0, 1.0}, {1, kHalfDigits}},
                         {{0, kSmall}, {1, 1.0}, {2, 1.0}},
                         {{0, 1.0}}},
             .exchanges = {{0, Update::Unstable}}},
        Case{.name = "diagonal at the limit",
             .columns = {{{0, 1.0}}, {{0, 1.0}, {1, kHalfDigits}}, {{1, 1.0}}},
             .exchanges = {{0, Update::Done}}},
        Case{.name = "diagonal above the limit",
             .columns = {{{0, 1.0}}, {{0, 1.0}, {1, kHalfDigits}}, {{0, kSmall}, {1, 1.0}}},
             .exchanges = {{0, Update::Unstable}}},
        Case{.name = "spike at the limit",
             .columns =
                 {{{0, 1.0}}, {{0, 1.0 - kHalfDigits}, {1, kHalfDigits}}, {{0, 1.0}}, {{1, 1.0}}},
             .exchanges = {{0, Update::Done}, {0, Update::Done}}},
        Case{.name = "spike above the limit",
             .columns = {{{0, 1.0}}, {{0, 1.0}, {1, kHalfDigits}}, {{0, 1.0}}, {{1, 1.0}}},
             .exchanges = {{0, Update::Done}, {0, Update::Unstable}}},
        Case{.name = "large multiplier",
             .columns = {{{0, 1.0}}, {{0, 1.0}, {1, 0x1p-10}}, {{0, 1.0}}},
             .exchanges = {{0, Update::Done}}},
        Case{.name = "compounded",
             .columns = {{{0, 1.0}},
                         {{0, 1.0}, {1, kTiny}},
                         {{2, 1.0}},
                         {{0, 0.3}},
                         {{1, 1.0}, {2, kTiny}},
                         {{0, 0.3}, {1, 0.7}, {2, 0.9}}},
             .exchanges = {{0, Update::Done}, {2, Update::Done}, {1, Update::Unstable}}},
    };
}

Case scaled(Case example)
{
    for (std::size_t j = 0; j < example.columns.size(); ++j)
    {
        for (Term &term : example.columns[j])
        {
            term.value = std::ldexp(term.value, j % 2 == 0 ? kShift : -kShift);
        }
    }
    return example;
}

Column combined(Engine &engine, const std::vector<Column> &columns)
{
    const Index drawn = to_index(columns.size());
    const Column &a = columns[to_size(below(engine, drawn))];
    const Column &b = columns[to_size(below(engine, drawn))];
    const Real scale = dyadic(engine);
    const int exponent = -below(engine, kExponents);
    Column column;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        const Real value = a[i].value + scale * b[i].value;
        const Real shift = std::ldexp(dyadic(engine), exponent);
        column.push_back(Term{.row = a[i].row, .value = value + shift});
    }
    return column;
}

Basis hard_basis(Engine &engine)
{
    std::vector<Column> columns;
    for (Index j = 0; j < kColumns; ++j)
    {
        const bool free = j < 3 || below(engine, 3) == 0;
        columns.push_back(free ? full_column(random_vector(engine, kSize))
                               : combined(engine, columns));
    }
    std::vector<Index> chosen(to_size(kSize));
    std::iota(chosen.begin(), chosen.end(), kColumns);
    return basis_of(kSize, columns, chosen);
}

std::vector<Real> norms_of(const Dense &matrix)
{
    const std::size_t size = to_size(matrix.size);
    std::vector<Real> norms;
    for (std::size_t j = 0; j < size; ++j)
    {
        norms.push_back(infinity_norm(std::span(matrix.entries).subspan(j * size, size)));
    }
    return norms;
}

Dense magnitude_of(const Factors &factors)
{
    const Index size = to_index(factors.pivots.size());
    Dense magnitude = zeros(size);
    for (Index k = 0; k < size; ++k)
    {
        const std::span<const Index> rows = indices_of(factors.lower, k);
        const std::span<const Real> values = values_of(factors.lower, k);
        magnitude.at(factors.rows[to_size(k)], k) = 1.0;
        for (std::size_t q = 0; q < rows.size(); ++q)
        {
            magnitude.at(rows[q], k) = std::abs(values[q]);
        }
    }
    return magnitude;
}

void multiply(Dense &magnitude, const Etas &etas, Index eta)
{
    const Index step = etas.steps[to_size(eta)];
    const std::span<const Index> steps = indices_of(etas.file, eta);
    const std::span<const Real> values = values_of(etas.file, eta);
    for (std::size_t q = 0; q < steps.size(); ++q)
    {
        for (Index i = 0; i < magnitude.size; ++i)
        {
            magnitude.at(i, steps[q]) += magnitude.at(i, step) * std::abs(values[q]);
        }
    }
}

std::vector<Real> reaches_of(const Lu &lu)
{
    Dense magnitude = magnitude_of(lu.factors());
    const Etas &etas = lu.updates().etas;
    for (std::size_t e = 0; e < etas.steps.size(); ++e)
    {
        multiply(magnitude, etas, to_index(e));
    }
    return norms_of(magnitude);
}

void expect_bounded(const Lu &lu, const Basis &basis)
{
    const Updates &updates = lu.updates();
    const std::vector<Real> reaches = reaches_of(lu);
    const Real slack = 1.0 + gamma(2 * to_index(updates.etas.steps.size()));
    for (std::size_t k = 0; k < reaches.size(); ++k)
    {
        EXPECT_LE(reaches[k], updates.gains[k] * slack);
    }
    EXPECT_TRUE(same(updates.norms, norms_of(dense_of(basis))));
}

}

void LuGrowthTest::expect_updates(const Case &example)
{
    SCOPED_TRACE(example.name);
    Basis basis = basis_of(example);
    Lu lu(tolerances_, kStore);
    refactor(lu, basis);
    Index entering = basis.columns.height();
    for (const Exchange &exchange : example.exchanges)
    {
        EXPECT_EQ(replace_at(lu, basis, exchange.position, entering++), exchange.update);
        expect_accurate(lu, basis);
    }
}

Index LuGrowthTest::sequence(std::uint64_t seed)
{
    Engine engine(seed);
    Basis basis = hard_basis(engine);
    Lu lu(tolerances_, kStore);
    refactor(lu, basis);
    Index done = 0;
    for (Index step = 0; step < kSteps; ++step)
    {
        const Index entering = below(engine, kColumns);
        const Index position = below(engine, kSize);
        const bool basic = std::ranges::count(basis.chosen, entering) > 0;
        if (!basic && replace_at(lu, basis, position, entering) == Update::Done)
        {
            ++done;
            EXPECT_LE(accuracy_of(lu, basis).solved, kHalfDigits);
        }
    }
    return done;
}

TEST_F(LuGrowthTest, Dependent)
{
    Basis basis = dependent_basis();
    Lu lu(tolerances_, kStore);
    refactor(lu, basis);
    expect_accurate(lu, basis);
    EXPECT_EQ(replace_at(lu, basis, 3, basis.columns.width()), Update::Unstable);
    expect_accurate(lu, basis);
}

TEST_F(LuGrowthTest, Limit)
{
    for (const Case &example : cases())
    {
        expect_updates(example);
    }
}

TEST_F(LuGrowthTest, Scaled)
{
    for (const Case &example : cases())
    {
        expect_updates(scaled(example));
    }
}

TEST_F(LuGrowthTest, Bounds)
{
    Engine engine(1);
    const Draw draw{.size = kSize, .extras = kExtras, .spread = 4};
    Basis basis = random_basis(engine, draw);
    Lu lu(tolerances_, kStore);
    refactor(lu, basis);
    expect_bounded(lu, basis);
    Index done = 0;
    for (Index step = 0; step < kSteps; ++step)
    {
        const Index entering = below(engine, 2 * kSize);
        const Update update = replace_at(lu, basis, below(engine, kSize), entering);
        done += update == Update::Done ? 1 : 0;
        expect_bounded(lu, basis);
    }
    EXPECT_GT(done, kSize);
}

TEST_F(LuGrowthTest, Completed)
{
    const std::vector<Column> columns{{{0, 0x1p20}, {1, 0x1p20}}, {{0, 0x1p40}, {1, 0x1p40}}};
    const Basis basis = basis_of(2, columns, {0, 1});
    Lu lu(tolerances_, kStore);
    const Deficiency deficiency = lu.factor(basis.source(), basis.chosen, kThreshold, timing_);
    ASSERT_EQ(deficiency.rejected.size(), 1);
    lu.complete();
    expect_bounded(lu, repaired(basis, deficiency));
}

TEST_F(LuGrowthTest, Refactored)
{
    Basis basis = basis_of(2, {{{0, 0x1p20}}, {{1, 0x1p40}}}, {0, 1});
    Lu lu(tolerances_, kStore);
    refactor(lu, basis);
    expect_bounded(lu, basis);
    basis.chosen = {2, 3};
    refactor(lu, basis);
    expect_bounded(lu, basis);
}

TEST_F(LuGrowthTest, Exchanges)
{
    Index done = 0;
    for (std::uint64_t seed = 0; seed < kSeeds; ++seed)
    {
        SCOPED_TRACE(seed);
        done += sequence(seed);
    }
    EXPECT_GT(done, to_index(kSeeds) * kSize);
}
