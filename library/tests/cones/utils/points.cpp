#include "points.hpp"

#include "cones/kinds.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"

#include <cmath>
#include <cstddef>
#include <numeric>
#include <random>
#include <span>

namespace biyos::test
{

namespace
{

using Uniform = std::uniform_real_distribution<Real>;

Reals nonnegative_point(Index dimension, Engine &engine)
{
    Uniform entry(0.5, 3.0);
    Reals u(to_size(dimension));
    for (Real &value : u)
    {
        value = entry(engine);
    }
    return u;
}

Reals second_point(Index dimension, Engine &engine)
{
    Uniform lift(0.2, 2.0);
    Reals u = drawn(dimension, engine);
    const std::span<const Real> z = std::span<const Real>(u).subspan(1);
    u[0] = norm(z) + lift(engine);
    return u;
}

Reals rotated_point(Index dimension, Engine &engine)
{
    Uniform first(0.5, 2.0);
    Uniform lift(0.2, 1.0);
    Reals u = drawn(dimension, engine);
    const std::span<const Real> z = std::span<const Real>(u).subspan(2);
    u[0] = first(engine);
    u[1] = dot(z, z) / (2.0 * u[0]) + lift(engine);
    return u;
}

Spot spot_of(Engine &engine)
{
    Uniform scale(0.5, 2.0);
    Uniform ratio(0.5, 2.5);
    Uniform depth(0.2, 1.0);
    return {.scale = scale(engine), .ratio = ratio(engine), .depth = depth(engine)};
}

}

Tolerances tolerances()
{
    Env env;
    return Tolerances(Lookup(Options(env)));
}

Reals interior_of(const Shape &shape, Engine &engine)
{
    switch (shape.kind)
    {
    case ConeKind::Nonnegative:
        return nonnegative_point(shape.dimension, engine);
    case ConeKind::SecondOrder:
        return second_point(shape.dimension, engine);
    case ConeKind::Rotated:
        return rotated_point(shape.dimension, engine);
    case ConeKind::Exponential:
        return exponential_at(spot_of(engine));
    case ConeKind::DualExponential:
        return dual_exponential_at(spot_of(engine));
    case ConeKind::Power:
    case ConeKind::DualPower:
    case ConeKind::Semidefinite:
        break;
    }
    return {};
}

Reals exponential_at(const Spot &spot)
{
    const Real power = std::log(spot.ratio) - spot.depth;
    return {spot.scale * spot.ratio, spot.scale, spot.scale * power};
}

Reals dual_exponential_at(const Spot &spot)
{
    const Real power = 1.0 + std::log(spot.ratio) - spot.depth;
    return {spot.scale * spot.ratio, -spot.scale * power, -spot.scale};
}

Reals drawn(Index dimension, Engine &engine)
{
    Uniform entry(-1.0, 1.0);
    Reals v(to_size(dimension));
    for (Real &value : v)
    {
        value = entry(engine);
    }
    return v;
}

Real dot(std::span<const Real> a, std::span<const Real> b)
{
    return std::inner_product(a.begin(), a.end(), b.begin(), 0.0);
}

Real magnitude(std::span<const Real> a, std::span<const Real> b)
{
    Real sum = 0.0;
    for (std::size_t k = 0; k < a.size(); ++k)
    {
        sum += std::abs(a[k] * b[k]);
    }
    return sum;
}

Real norm(std::span<const Real> v)
{
    return std::sqrt(dot(v, v));
}

Reals moved(std::span<const Real> u, std::span<const Real> du, Real alpha)
{
    Reals v(u.size());
    for (std::size_t k = 0; k < u.size(); ++k)
    {
        v[k] = u[k] + alpha * du[k];
    }
    return v;
}

Reals product(std::span<const Real> h, std::span<const Real> v)
{
    Reals out(v.size());
    for (std::size_t i = 0; i < v.size(); ++i)
    {
        out[i] = dot(h.subspan(i * v.size(), v.size()), v);
    }
    return out;
}

}
