#include "linalg/sparse/norms.hpp"

#include "core/env/env.hpp"
#include "core/env/pool.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/clock.hpp"
#include "core/timing/timer.hpp"
#include "linalg/bricks.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/scale/ruiz.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"
#include "random.hpp"
#include "scalings.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Lookup;
using biyos::Offset;
using biyos::Option;
using biyos::Pool;
using biyos::Real;
using biyos::SystemClock;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_offset;
using biyos::to_size;
using biyos::linalg::LinearSolver;
using biyos::linalg::Matrix;
using biyos::linalg::Norms;
using biyos::linalg::Pairing;
using biyos::linalg::Pattern;
using biyos::linalg::Ruiz;
using biyos::test::Engine;
using biyos::test::same;
using biyos::test::scaled;
using biyos::test::selected;
using biyos::test::small;
using biyos::test::unit;

constexpr std::size_t kLimit = 4;
constexpr Index kFull = 1600;
constexpr Index kLong = 7600;
constexpr Index kNarrow = 120;
constexpr Index kThin = 1 << 16;

Real spread(Engine &engine)
{
    const Real size = std::pow(10.0, 12.0 * unit(engine) - 6.0);
    return unit(engine) < 0.5 ? -size : size;
}

Matrix banded(Index size, Index width, std::uint64_t seed)
{
    Engine engine(seed);
    std::vector<Offset> starts{0};
    std::vector<Index> rows;
    std::vector<Real> values;
    for (Index j = 0; j < size; ++j)
    {
        for (Index i = j; i < (std::min)(size, j + width); ++i)
        {
            rows.push_back(i);
            values.push_back(spread(engine));
        }
        starts.push_back(to_offset(rows.size()));
    }
    return {Pattern(size, std::move(starts), std::move(rows)), std::move(values)};
}

Matrix full(std::uint64_t seed)
{
    return banded(kFull, kFull, seed);
}

Matrix dominant()
{
    const Matrix matrix = banded(kLong, kNarrow, 1);
    std::vector<Real> values(matrix.values().size(), 1.0);
    for (const Offset start : matrix.pattern().starts().first(to_size(kLong)))
    {
        values[to_size(start)] = 2.0 * kNarrow;
    }
    return {matrix.pattern(), std::move(values)};
}

std::vector<Real> factors(Index size)
{
    Engine engine(7);
    std::vector<Real> scale;
    for (Index i = 0; i < size; ++i)
    {
        scale.push_back(std::abs(spread(engine)));
    }
    return scale;
}

Real entry(const Matrix &full, Index i, Index j)
{
    const Index row = (std::max)(i, j);
    const Index column = (std::min)(i, j);
    const Offset start = full.pattern().starts()[to_size(column)];
    return full.values()[to_size(start + row - column)];
}

Real product_of(Real left, Real value, Real right, Pairing pairing)
{
    return pairing == Pairing::Chained ? left * std::abs(value) * right
                                       : std::abs(left * right * value);
}

std::vector<Real> expected(const Matrix &full, std::span<const Real> scale, Pairing pairing)
{
    std::vector<Real> largest(scale.size(), 0.0);
    for (Index i = 0; i < full.pattern().size(); ++i)
    {
        for (Index j = 0; j < full.pattern().size(); ++j)
        {
            const Real row = scale[to_size((std::max)(i, j))];
            const Real column = scale[to_size((std::min)(i, j))];
            const Real size = product_of(row, entry(full, i, j), column, pairing);
            largest[to_size(i)] = (std::max)(largest[to_size(i)], size);
        }
    }
    return largest;
}

std::size_t workers(const Matrix &matrix, std::size_t threads)
{
    Pool pool(kLimit);
    Norms norms(pool, threads);
    norms.prepare(matrix.pattern().size(), matrix.pattern().entries());
    const std::vector<Real> scale = factors(matrix.pattern().size());
    std::vector<Real> largest(scale.size());
    norms.measure(matrix.pattern(), matrix.values(), scale, Pairing::Chained, largest);
    return pool.workers();
}

std::unique_ptr<Env> threaded(const std::string &scaling)
{
    auto env = std::make_unique<Env>(std::make_unique<SystemClock>(), kLimit);
    biyos::linalg::add_bricks(env->registry(), env->pool());
    env->options().set_int(Option::Threads, 2);
    env->options().set_string(Option::LinalgScale, scaling);
    return env;
}

}

TEST(NormsTest, Shared)
{
    const std::vector<Real> scale = factors(kFull);
    const Matrix matrix = full(1);
    for (const Pairing pairing : {Pairing::Chained, Pairing::Paired})
    {
        const std::vector<Real> wanted = expected(matrix, scale, pairing);
        for (const std::size_t threads : std::array<std::size_t, 4>{1, 2, 3, kLimit})
        {
            Pool pool(kLimit);
            Norms norms(pool, threads);
            norms.prepare(kFull, matrix.pattern().entries());
            std::vector<Real> largest(scale.size(), 1e300);
            norms.measure(matrix.pattern(), matrix.values(), scale, pairing, largest);
            EXPECT_TRUE(same(largest, wanted));
        }
    }
}

TEST(NormsTest, Cleared)
{
    Pool pool(kLimit);
    Norms norms(pool, kLimit);
    const Matrix matrix = full(1);
    norms.prepare(kFull, matrix.pattern().entries());
    const std::vector<Real> ones(to_size(kFull), 1.0);
    const std::vector<Real> tenths(to_size(kFull), 0.1);
    std::vector<Real> largest(ones.size());
    norms.measure(matrix.pattern(), matrix.values(), ones, Pairing::Chained, largest);
    norms.measure(matrix.pattern(), matrix.values(), tenths, Pairing::Chained, largest);
    EXPECT_TRUE(same(largest, expected(matrix, tenths, Pairing::Chained)));
}

TEST(NormsTest, Workers)
{
    EXPECT_EQ(workers(small(), kLimit), 0U);
    EXPECT_EQ(workers(banded(kThin, 5, 1), kLimit), 0U);
    EXPECT_EQ(workers(banded(kLong, kNarrow, 1), kLimit), 1U);
    EXPECT_EQ(workers(full(1), kLimit), kLimit - 1);
    EXPECT_EQ(workers(full(1), 3), 2U);
    EXPECT_EQ(workers(full(1), 1), 0U);
}

TEST(NormsTest, Scaling)
{
    const Matrix matrix = full(3);
    Pool pool(kLimit);
    Ruiz alone(10, 0.01, Norms(pool, 1));
    const std::vector<Real> serial = scaled(alone, matrix).d;
    EXPECT_EQ(pool.workers(), 0U);
    for (const std::size_t threads : std::array<std::size_t, 3>{2, 3, kLimit})
    {
        Ruiz ruiz(10, 0.01, Norms(pool, threads));
        EXPECT_TRUE(same(scaled(ruiz, matrix).d, serial));
        EXPECT_EQ(pool.workers(), threads - 1);
    }
}

TEST(NormsTest, ScalingOption)
{
    const auto env = threaded("ruiz");
    scaled(*selected(*env), full(1));
    EXPECT_EQ(env->pool().workers(), 1U);
}

TEST(NormsTest, ReferenceOption)
{
    const auto env = threaded("none");
    env->options().set_string(Option::LinalgOrder, "natural");
    const auto solver = env->registry().make<LinearSolver>("multifrontal", Lookup(env->options()));
    const Matrix matrix = dominant();
    TimingTree tree;
    const Timing timing{env->stream(), tree};
    solver->analyse(matrix.pattern(), {}, timing);
    EXPECT_EQ(solver->factor(matrix.values(), timing).inertia.positive, kLong);
    EXPECT_EQ(env->pool().workers(), 1U);
}
