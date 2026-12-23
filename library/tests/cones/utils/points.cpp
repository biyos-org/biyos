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
    case ConeKind::Rotated:
    case ConeKind::Exponential:
    case ConeKind::DualExponential:
    case ConeKind::Power:
    case ConeKind::DualPower:
    case ConeKind::Semidefinite:
        break;
    }
    return {};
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
