#include "near.hpp"

#include "cones/kinds.hpp"
#include "core/numbers.hpp"
#include "points.hpp"

#include <cmath>
#include <numbers>
#include <random>
#include <span>

namespace biyos::test
{

namespace
{

using std::numbers::sqrt2;

Real head_of(std::span<const Real> z, Real gap)
{
    const Real radius = z.empty() ? 1.0 : norm(z);
    return radius * (1.0 + gap);
}

Reals nonnegative_near(const Shape &shape, const Edge &edge, Engine &engine)
{
    Reals u = interior_of(shape, engine);
    u[0] = edge.gap;
    return u;
}

Reals second_near(const Shape &shape, const Edge &edge, Engine &engine)
{
    Reals u = drawn(shape.dimension, engine);
    u[0] = head_of(std::span<const Real>(u).subspan(1), edge.gap);
    return u;
}

Reals rotated_near(const Shape &shape, const Edge &edge, Engine &engine)
{
    std::uniform_real_distribution<Real> spread(0.5, 2.0);
    Reals u = drawn(shape.dimension, engine);
    const Real head = head_of(std::span<const Real>(u).subspan(2), edge.gap);
    const Real tilt = std::sqrt(edge.ratio) * spread(engine);
    u[0] = head * tilt / sqrt2;
    u[1] = head / tilt / sqrt2;
    return u;
}

}

Reals near_point(const Shape &shape, const Edge &edge, Engine &engine)
{
    switch (shape.kind)
    {
    case ConeKind::Nonnegative:
        return nonnegative_near(shape, edge, engine);
    case ConeKind::SecondOrder:
        return second_near(shape, edge, engine);
    case ConeKind::Rotated:
        return rotated_near(shape, edge, engine);
    case ConeKind::Exponential:
    case ConeKind::DualExponential:
    case ConeKind::Power:
    case ConeKind::DualPower:
    case ConeKind::Semidefinite:
        break;
    }
    return {};
}

}
