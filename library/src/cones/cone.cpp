#include "cones/cone.hpp"

#include "cones/exponential.hpp"
#include "cones/kinds.hpp"
#include "cones/nonnegative.hpp"
#include "cones/rotated.hpp"
#include "cones/second.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <span>

namespace biyos::cones
{

namespace
{

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

[[noreturn]] void unsupported()
{
    throw Error(ErrorKind::Unsupported, "cone", "this cone kind has no geometry yet");
}

}

Cone::Cone(Index dimension) noexcept : dimension_(dimension) {}

Index Cone::dimension() const noexcept
{
    return dimension_;
}

Offset Cone::scratch_size() const noexcept
{
    return dimension_;
}

Real Cone::step(std::span<const Real> u,
                std::span<const Real> du,
                Real fraction,
                std::span<Real> scratch) const noexcept
{
    if (!interior(u, scratch))
    {
        return kNan;
    }
    const Real far = distance(u, du, scratch);
    if (std::isinf(far))
    {
        return fraction > 0.0 ? far : 0.0;
    }
    Real share = fraction;
    while (share > 0.0 && share < 1.0 && !admits(u, du, share * far, scratch))
    {
        share = 2.0 * share - 1.0;
    }
    return (std::max)(share, 0.0) * far;
}

bool Cone::admits(std::span<const Real> u,
                  std::span<const Real> du,
                  Real alpha,
                  std::span<Real> scratch) const noexcept
{
    const std::span<Real> trial = scratch.first(u.size());
    for (std::size_t k = 0; k < u.size(); ++k)
    {
        trial[k] = u[k] + alpha * du[k];
    }
    return interior(trial, scratch.subspan(u.size()));
}

std::unique_ptr<Cone> make(ConeKind kind, Index dimension)
{
    switch (kind)
    {
    case ConeKind::Nonnegative:
        return std::make_unique<Nonnegative>(dimension);
    case ConeKind::SecondOrder:
        return std::make_unique<SecondOrder>(dimension);
    case ConeKind::Rotated:
        return std::make_unique<Rotated>(dimension);
    case ConeKind::Exponential:
        return std::make_unique<Exponential>(dimension, kPrimalFrame);
    case ConeKind::DualExponential:
        return std::make_unique<Exponential>(dimension, kDualFrame);
    case ConeKind::Power:
    case ConeKind::DualPower:
    case ConeKind::Semidefinite:
        unsupported();
    }
    return nullptr;
}

ConeKind dual(ConeKind kind) noexcept
{
    switch (kind)
    {
    case ConeKind::Nonnegative:
    case ConeKind::SecondOrder:
    case ConeKind::Rotated:
    case ConeKind::Semidefinite:
        return kind;
    case ConeKind::Exponential:
        return ConeKind::DualExponential;
    case ConeKind::DualExponential:
        return ConeKind::Exponential;
    case ConeKind::Power:
        return ConeKind::DualPower;
    case ConeKind::DualPower:
        return ConeKind::Power;
    }
    return kind;
}

}
