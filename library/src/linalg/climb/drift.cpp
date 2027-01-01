#include "linalg/climb/drift.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/residual/symmetric.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/vector/norm.hpp"

#include <cstddef>
#include <cstdint>
#include <numbers>
#include <random>
#include <span>
#include <utility>

namespace biyos::linalg
{

namespace
{

Real between(std::mt19937_64 &engine, Real largest) noexcept
{
    const auto bits = static_cast<std::int64_t>(engine() >> 11);
    return largest * (0x1p-52 * static_cast<Real>(bits) - 1.0);
}

}

void Drift::prepare(Index size, int seed)
{
    engine_.seed(static_cast<std::uint64_t>(seed));
    probe_.assign(to_size(size), 0.0);
    error_.assign(to_size(size), 0.0);
    scaled_.assign(to_size(size), 0.0);
    trial_ = Block(size, 1);
}

Tile<Real> Drift::pose(const Symmetric &matrix, std::span<const Real> scale)
{
    for (Real &value : probe_)
    {
        value = between(engine_, std::numbers::sqrt3);
    }
    apply(matrix, scale, probe_);
    return tile_of(trial_);
}

Tile<Real> Drift::repose(const Symmetric &matrix, std::span<const Real> scale)
{
    std::swap(probe_, error_);
    apply(matrix, scale, probe_);
    return tile_of(trial_);
}

Real Drift::measure(std::span<const Real> scale)
{
    const std::span<const Real> found = trial_.column(0);
    for (std::size_t i = 0; i < error_.size(); ++i)
    {
        error_[i] = found[i] / scale[i] - probe_[i];
    }
    return two_norm(error_);
}

Real Drift::strain(const Symmetric &matrix, std::span<const Real> scale, Real largest)
{
    apply(matrix, scale, error_);
    const std::span<Real> product = trial_.column(0);
    for (std::size_t i = 0; i < product.size(); ++i)
    {
        product[i] *= scale[i];
    }
    return infinity_norm(product) / (largest * one_norm(error_));
}

void Drift::apply(const Symmetric &matrix, std::span<const Real> scale, std::span<const Real> x)
{
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        scaled_[i] = scale[i] * x[i];
    }
    matrix.apply(scaled_, trial_.column(0));
}

}
