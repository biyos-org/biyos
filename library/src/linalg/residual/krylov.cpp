#include "linalg/residual/krylov.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/judge.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/vector/axpy.hpp"
#include "linalg/vector/norm.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <span>

namespace biyos::linalg
{

namespace
{

constexpr int kPasses = 2;
constexpr Index kRestart = 30;

void divide(std::span<Real> values, std::span<const Real> units) noexcept
{
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        values[i] /= units[i];
    }
}

void multiply(std::span<Real> values, std::span<const Real> units) noexcept
{
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        values[i] *= units[i];
    }
}

}

void Krylov::reserve(Index size, Index steps)
{
    const Index columns = (std::min)({size, steps, kRestart});
    work_ = Block(size, 1);
    basis_ = Block(size, columns);
    directions_ = Block(size, columns);
    triangle_ = Block(columns, columns);
    rotations_.assign(to_size(columns), {});
    weights_.assign(to_size(columns) + 1, 0.0);
    magnitude_.assign(to_size(size), 0.0);
    residual_.assign(to_size(size), 0.0);
}

Index Krylov::width() const noexcept
{
    return basis_.columns();
}

Index Krylov::run(const System &system, Index steps, std::span<Real> x, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "krylov");
    const Index cap = (std::min)(steps, width());
    Real rest = begin(system);
    Real rounding = 0.0;
    Index used = 0;
    bool accepted = system.judge.accepts(residual_);
    while (used < cap && rest > rounding && !accepted)
    {
        append(used, rest);
        rounding = expand(system, used, timing);
        rest = orthogonalise(used);
        const Real pivot = reduce(used, rest);
        if (!(pivot > rounding))
        {
            break;
        }
        rotate(used, pivot, rest);
        advance(used, system.judge.units());
        accepted = system.judge.accepts(residual_);
        used += 1;
    }
    combine(used, x);
    return used;
}

Real Krylov::begin(const System &system)
{
    const std::span<Real> work = work_.column(0);
    std::ranges::copy(system.residual, residual_.begin());
    std::ranges::copy(system.residual, work.begin());
    divide(work, system.judge.units());
    weights_.front() = two_norm(work);
    return weights_.front();
}

void Krylov::append(Index step, Real norm)
{
    const std::span<const Real> work = work_.column(0);
    const std::span<Real> basis = basis_.column(step);
    for (std::size_t i = 0; i < basis.size(); ++i)
    {
        basis[i] = work[i] / norm;
    }
}

Real Krylov::expand(const System &system, Index step, Timing timing)
{
    const std::span<Real> work = work_.column(0);
    const std::span<Real> direction = directions_.column(step);
    const std::span<const Real> units = system.judge.units();
    std::ranges::copy(basis_.column(step), work.begin());
    multiply(work, units);
    system.inverse.solve(work_, timing);
    std::ranges::copy(work, direction.begin());
    system.a.apply(direction, {.values = work, .magnitudes = magnitude_});
    divide(work, units);
    divide(magnitude_, units);
    return Tolerances::rounding(two_norm(magnitude_), 0.0, work_.rows());
}

Real Krylov::orthogonalise(Index step)
{
    const std::span<Real> work = work_.column(0);
    const std::span<Real> shares = triangle_.column(step);
    std::ranges::fill(shares, 0.0);
    for (int pass = 0; pass < kPasses; ++pass)
    {
        for (Index j = 0; j <= step; ++j)
        {
            const std::span<const Real> basis = basis_.column(j);
            const Real share = std::inner_product(basis.begin(), basis.end(), work.begin(), 0.0);
            shares[to_size(j)] += share;
            axpy(-share, basis, work);
        }
    }
    return two_norm(work);
}

Real Krylov::reduce(Index step, Real rest)
{
    const std::span<Real> column = triangle_.column(step);
    for (Index j = 0; j < step; ++j)
    {
        const Rotation &rotation = rotations_[to_size(j)];
        Real &upper = column[to_size(j)];
        Real &lower = column[to_size(j) + 1];
        const Real turned = rotation.cosine * upper + rotation.sine * lower;
        lower = rotation.cosine * lower - rotation.sine * upper;
        upper = turned;
    }
    return std::hypot(column[to_size(step)], rest);
}

void Krylov::rotate(Index step, Real pivot, Real rest)
{
    Real &diagonal = triangle_.at(step, step);
    const Rotation rotation{.cosine = diagonal / pivot, .sine = rest / pivot};
    Real &weight = weights_[to_size(step)];
    weights_[to_size(step) + 1] = -rotation.sine * weight;
    weight *= rotation.cosine;
    diagonal = pivot;
    rotations_[to_size(step)] = rotation;
}

void Krylov::advance(Index step, std::span<const Real> units)
{
    const std::span<const Real> work = work_.column(0);
    const Real sine = rotations_[to_size(step)].sine;
    const Real kept = sine * sine;
    const Real length = weights_[to_size(step)] / triangle_.at(step, step);
    for (std::size_t i = 0; i < residual_.size(); ++i)
    {
        residual_[i] = kept * residual_[i] - length * work[i] * units[i];
    }
}

void Krylov::combine(Index steps, std::span<Real> x)
{
    for (Index j = steps - 1; j >= 0; --j)
    {
        const std::span<const Real> column = triangle_.column(j);
        const Real length = weights_[to_size(j)] / column[to_size(j)];
        axpy(length, directions_.column(j), x);
        axpy(-length, column.first(to_size(j)), std::span(weights_).first(to_size(j)));
    }
}

}
