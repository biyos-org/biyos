#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "random.hpp"
#include "simplex/pricing/dse.hpp"
#include "simplex/pricing/pricing.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Offset;
using biyos::Real;
using biyos::Tolerances;
using biyos::simplex::Dse;
using biyos::simplex::Pivot;
using biyos::test::Engine;
using biyos::test::pick;

using Integers = std::vector<std::int64_t>;
using Reals = std::vector<Real>;

constexpr std::size_t kRows = 6;
constexpr int kDraws = 20000;
constexpr int kTaken = 1000;
constexpr std::int64_t kCeiling = std::int64_t{1} << 26;
constexpr std::uint64_t kSeed = 20261224;

struct Basis
{
    Integers columns;
    Integers inverse;
};

Integers negated_identity()
{
    Integers values(kRows * kRows, 0);
    for (std::size_t i = 0; i < kRows; ++i)
    {
        values[i * kRows + i] = -1;
    }
    return values;
}

Integers column_of(const Basis &basis, std::size_t j)
{
    return Integers(basis.columns.begin() + static_cast<std::ptrdiff_t>(j * kRows),
                    basis.columns.begin() + static_cast<std::ptrdiff_t>((j + 1) * kRows));
}

Integers row_of(const Basis &basis, std::size_t i)
{
    return Integers(basis.inverse.begin() + static_cast<std::ptrdiff_t>(i * kRows),
                    basis.inverse.begin() + static_cast<std::ptrdiff_t>((i + 1) * kRows));
}

Integers inverse_times(const Basis &basis, const Integers &x)
{
    Integers y(kRows, 0);
    for (std::size_t i = 0; i < kRows; ++i)
    {
        for (std::size_t k = 0; k < kRows; ++k)
        {
            y[i] += basis.inverse[i * kRows + k] * x[k];
        }
    }
    return y;
}

Integers entering(const Basis &basis, const Integers &alpha)
{
    Integers a(kRows, 0);
    for (std::size_t j = 0; j < kRows; ++j)
    {
        for (std::size_t i = 0; i < kRows; ++i)
        {
            a[i] += basis.columns[j * kRows + i] * alpha[j];
        }
    }
    return a;
}

Integers replaced(const Basis &basis, const Integers &alpha, std::size_t r)
{
    Integers inverse = basis.inverse;
    for (std::size_t i = 0; i < kRows; ++i)
    {
        const std::int64_t factor = i == r ? 1 - alpha[r] : alpha[i] * alpha[r];
        for (std::size_t k = 0; k < kRows; ++k)
        {
            inverse[i * kRows + k] -= factor * basis.inverse[r * kRows + k];
        }
    }
    return inverse;
}

bool bounded(const Integers &values)
{
    for (const std::int64_t value : values)
    {
        if (std::llabs(value) > kCeiling)
        {
            return false;
        }
    }
    return true;
}

std::int64_t squared(const Integers &values)
{
    std::int64_t sum = 0;
    for (const std::int64_t value : values)
    {
        sum += value * value;
    }
    return sum;
}

Reals reals(const Integers &values)
{
    Reals result;
    for (const std::int64_t value : values)
    {
        result.push_back(static_cast<Real>(value));
    }
    return result;
}

Integers drawn(Engine &engine, std::size_t r)
{
    Integers alpha(kRows, 0);
    for (std::size_t i = 0; i < kRows; ++i)
    {
        alpha[i] = static_cast<std::int64_t>(pick(engine, 3)) - 1;
    }
    alpha[r] = pick(engine, 2) == 0 ? 1 : -1;
    return alpha;
}

bool inverts(const Basis &basis)
{
    for (std::size_t i = 0; i < kRows; ++i)
    {
        for (std::size_t j = 0; j < kRows; ++j)
        {
            std::int64_t sum = 0;
            for (std::size_t k = 0; k < kRows; ++k)
            {
                sum += basis.inverse[i * kRows + k] * basis.columns[j * kRows + k];
            }
            if (sum != (i == j ? 1 : 0))
            {
                return false;
            }
        }
    }
    return true;
}

void charge(Reals &magnitudes,
            const Dse &dse,
            const Integers &alpha,
            const Integers &tau,
            std::size_t r,
            std::int64_t exact)
{
    for (std::size_t i = 0; i < kRows; ++i)
    {
        if (i != r && alpha[i] != 0)
        {
            const Real cross = 2.0 * std::abs(static_cast<Real>(tau[i]));
            magnitudes[i] += std::abs(dse.weights()[i]) + cross + static_cast<Real>(exact);
        }
    }
    magnitudes[r] = static_cast<Real>(exact);
}

Real expect_within(const Dse &dse, const Basis &basis, const Reals &magnitudes)
{
    Real drift = 0.0;
    const Real update = Tolerances::compounded(static_cast<Offset>(kRows) + 2);
    const Real conversion = Tolerances::compounded(2);
    for (std::size_t i = 0; i < kRows; ++i)
    {
        const Real exact = static_cast<Real>(squared(row_of(basis, i)));
        const Real bound = update * magnitudes[i] + conversion * exact;
        const Real error = std::abs(dse.weights()[i] - exact);
        EXPECT_LE(error, bound) << "row " << i;
        drift = (std::max)(drift, error);
    }
    return drift;
}

bool pivoted(Basis &basis, Dse &dse, Reals &magnitudes, Engine &engine)
{
    const std::size_t r = pick(engine, kRows);
    const Integers alpha = drawn(engine, r);
    const Integers inverse = replaced(basis, alpha, r);
    const Integers column = entering(basis, alpha);
    if (!bounded(inverse) || !bounded(column))
    {
        return false;
    }
    const Integers rho = row_of(basis, r);
    const Integers tau = inverse_times(basis, rho);
    const Reals values = reals(alpha);
    const Reals rho_values = reals(rho);
    const Reals tau_values = reals(tau);
    charge(magnitudes, dse, alpha, tau, r, squared(rho));
    dse.update(Pivot{
        .position = static_cast<Index>(r),
        .column = values,
        .row = {},
        .rho = rho_values,
        .tau = tau_values,
        .leaving = static_cast<Real>(squared(column_of(basis, r))),
    });
    basis.inverse = inverse;
    std::copy(column.begin(),
              column.end(),
              basis.columns.begin() + static_cast<std::ptrdiff_t>(r * kRows));
    return true;
}

}

TEST(DseTest, Tau)
{
    EXPECT_TRUE(Dse().needs_tau());
}

TEST(DseTest, Drift)
{
    Basis basis{.columns = negated_identity(), .inverse = negated_identity()};
    Dse dse;
    dse.reset(static_cast<Index>(kRows));
    Engine engine(kSeed);
    Reals magnitudes(kRows, 0.0);
    int taken = 0;
    Real drift = 0.0;
    for (int draw = 0; draw < kDraws && taken < kTaken; ++draw)
    {
        if (!pivoted(basis, dse, magnitudes, engine))
        {
            continue;
        }
        drift = (std::max)(drift, expect_within(dse, basis, magnitudes));
        ++taken;
    }
    EXPECT_EQ(taken, kTaken);
    EXPECT_GT(drift, 0.0);
    EXPECT_TRUE(inverts(basis));
}

TEST(DseTest, Floor)
{
    Dse dse;
    dse.reset(2);
    const Reals column{1.0, 1.0};
    const Reals rho{1.0, 0.0};
    const Reals tau{1.0, 10.0};
    dse.update(
        Pivot{.position = 0, .column = column, .row = {}, .rho = rho, .tau = tau, .leaving = 4.0});
    EXPECT_DOUBLE_EQ(dse.weights()[0], 1.0);
    EXPECT_DOUBLE_EQ(dse.weights()[1], 0.25);
}

TEST(DseTest, Restart)
{
    Dse dse;
    dse.reset(3);
    const Reals column{2.0, 1.0, 0.0};
    const Reals rho{1.0, 0.0, 0.0};
    const Reals tau{1.0, -10.0, 0.0};
    dse.update(
        Pivot{.position = 0, .column = column, .row = {}, .rho = rho, .tau = tau, .leaving = 1.0});
    const Real kept = dse.weights()[0];
    ASSERT_NE(kept, 1.0);
    ASSERT_NE(dse.weights()[1], 1.0);
    dse.restart(1);
    EXPECT_EQ(dse.weights()[0], kept);
    EXPECT_EQ(dse.weights()[1], 1.0);
    EXPECT_EQ(dse.weights()[2], 1.0);
}
