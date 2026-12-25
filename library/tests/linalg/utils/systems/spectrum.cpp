#include "spectrum.hpp"

#include "core/numbers.hpp"
#include "draws.hpp"
#include "linalg/sparse/block.hpp"
#include "systems.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

namespace biyos::test
{

namespace
{

using linalg::Block;

constexpr int kSweeps = 64;
constexpr Real kSettled = 0x1p-50;
constexpr Real kCutoff = 0x1p-30;
constexpr std::array<Index, 4> kHadamard{64, 16, 4, 1};

Real off_squares(const Block &a)
{
    Real sum = 0.0;
    for (Index j = 0; j < a.columns(); ++j)
    {
        for (Index i = 0; i < a.rows(); ++i)
        {
            sum += i == j ? 0.0 : a.at(i, j) * a.at(i, j);
        }
    }
    return sum;
}

Real diagonal_squares(const Block &a)
{
    Real sum = 0.0;
    for (Index j = 0; j < a.columns(); ++j)
    {
        sum += a.at(j, j) * a.at(j, j);
    }
    return sum;
}

void turn(Block &a, Index p, Index q, Real c, Real s)
{
    for (Index k = 0; k < a.rows(); ++k)
    {
        const Real kp = a.at(k, p);
        const Real kq = a.at(k, q);
        a.at(k, p) = c * kp - s * kq;
        a.at(k, q) = s * kp + c * kq;
    }
    for (Index k = 0; k < a.columns(); ++k)
    {
        const Real pk = a.at(p, k);
        const Real qk = a.at(q, k);
        a.at(p, k) = c * pk - s * qk;
        a.at(q, k) = s * pk + c * qk;
    }
}

void rotate(Block &a, Index p, Index q)
{
    const Real pq = a.at(p, q);
    if (std::fpclassify(pq) == FP_ZERO)
    {
        return;
    }
    const Real theta = (a.at(q, q) - a.at(p, p)) / (2.0 * pq);
    const Real t = std::copysign(1.0, theta) / (std::abs(theta) + std::hypot(theta, 1.0));
    const Real c = 1.0 / std::hypot(t, 1.0);
    turn(a, p, q, c, t * c);
}

void sweep(Block &a)
{
    for (Index p = 0; p < a.rows(); ++p)
    {
        for (Index q = p + 1; q < a.rows(); ++q)
        {
            rotate(a, p, q);
        }
    }
}

Index hadamard_size(Index rest)
{
    return *std::ranges::find_if(kHadamard, [rest](Index size) { return size <= rest; });
}

Real hadamard(Index i, Index j, Index size)
{
    const int parity = std::popcount(static_cast<std::uint32_t>(i & j)) % 2;
    return (parity == 0 ? 1.0 : -1.0) / std::sqrt(static_cast<Real>(size));
}

void rotate_block(std::span<const Real> values, Index start, Index size, Block &a)
{
    for (Index j = 0; j < size; ++j)
    {
        for (Index i = 0; i < size; ++i)
        {
            Real sum = 0.0;
            for (Index k = 0; k < size; ++k)
            {
                const Real value = values[to_size(start + k)];
                sum += hadamard(i, k, size) * value * hadamard(j, k, size);
            }
            a.at(start + i, start + j) = sum;
        }
    }
}

Block rotated(std::span<const Real> values)
{
    const Index n = to_index(values.size());
    Block a(n, n);
    Index start = 0;
    while (start < n)
    {
        const Index size = hadamard_size(n - start);
        rotate_block(values, start, size, a);
        start += size;
    }
    return a;
}

}

Real largest(std::span<const Real> values)
{
    Real most = 0.0;
    for (const Real value : values)
    {
        most = (std::max)(most, std::abs(value));
    }
    return most;
}

bool all_missing(std::span<const Real> values)
{
    return std::ranges::all_of(values, [](Real value) { return std::isnan(value); });
}

std::vector<Real> eigenvalues(const Block &dense)
{
    Block a = dense;
    for (int round = 0; round < kSweeps; ++round)
    {
        if (off_squares(a) <= kSettled * kSettled * diagonal_squares(a))
        {
            break;
        }
        sweep(a);
    }
    std::vector<Real> values;
    for (Index j = 0; j < a.rows(); ++j)
    {
        values.push_back(a.at(j, j));
    }
    return values;
}

Inertia inertia_of(std::span<const Real> eigenvalues)
{
    const Real scale = largest(eigenvalues);
    Inertia inertia{.positive = 0, .negative = 0, .zero = 0};
    for (const Real value : eigenvalues)
    {
        if (std::abs(value) <= kCutoff * scale)
        {
            ++inertia.zero;
        }
        else if (value > 0.0)
        {
            ++inertia.positive;
        }
        else
        {
            ++inertia.negative;
        }
    }
    return inertia;
}

Block with_spectrum(std::span<const Real> values, std::uint64_t seed)
{
    Engine engine(seed);
    const Block a = rotated(values);
    const Index n = a.rows();
    const std::vector<Index> order = shuffled(engine, n);
    std::vector<Real> signs(to_size(n));
    for (Real &sign : signs)
    {
        sign = signed_draw(engine, 1.0);
    }
    Block b(n, n);
    for (Index j = 0; j < n; ++j)
    {
        for (Index i = 0; i < n; ++i)
        {
            const Real sign = signs[to_size(i)] * signs[to_size(j)];
            b.at(i, j) = sign * a.at(order[to_size(i)], order[to_size(j)]);
        }
    }
    return b;
}

Block scaled(const Block &a, Real factor)
{
    Block b = a;
    for (Real &value : b.values())
    {
        value *= factor;
    }
    return b;
}

}
