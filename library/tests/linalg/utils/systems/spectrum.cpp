#include "spectrum.hpp"

#include "core/numbers.hpp"
#include "linalg/sparse/block.hpp"
#include "systems.hpp"

#include <algorithm>
#include <cmath>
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

}
