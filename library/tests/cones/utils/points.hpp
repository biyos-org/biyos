#pragma once

#include "cones/kinds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"

#include <array>
#include <random>
#include <span>
#include <vector>

namespace biyos::test
{

using Reals = std::vector<Real>;
using Engine = std::mt19937_64;

struct Shape
{
    ConeKind kind;
    Index dimension;
};

struct Spot
{
    Real scale;
    Real ratio;
    Real depth;
};

struct Depth
{
    Shape shape;
    Reals u;
    Real margin;
};

inline constexpr Shape kExponential{.kind = ConeKind::Exponential, .dimension = 3};
inline constexpr Shape kDualExponential{.kind = ConeKind::DualExponential, .dimension = 3};

inline constexpr std::array kShapes{
    Shape{.kind = ConeKind::Nonnegative, .dimension = 1},
    Shape{.kind = ConeKind::Nonnegative, .dimension = 4},
    Shape{.kind = ConeKind::SecondOrder, .dimension = 1},
    Shape{.kind = ConeKind::SecondOrder, .dimension = 2},
    Shape{.kind = ConeKind::SecondOrder, .dimension = 5},
    Shape{.kind = ConeKind::Rotated, .dimension = 2},
    Shape{.kind = ConeKind::Rotated, .dimension = 3},
    Shape{.kind = ConeKind::Rotated, .dimension = 6},
    kExponential,
    kDualExponential,
};

inline constexpr int kDraws = 20;

Tolerances tolerances();
Reals interior_of(const Shape &shape, Engine &engine);
Reals exponential_at(const Spot &spot);
Reals dual_exponential_at(const Spot &spot);
Reals drawn(Index dimension, Engine &engine);
Real dot(std::span<const Real> a, std::span<const Real> b);
Real magnitude(std::span<const Real> a, std::span<const Real> b);
Real norm(std::span<const Real> v);
Reals moved(std::span<const Real> u, std::span<const Real> du, Real alpha);
Reals product(std::span<const Real> h, std::span<const Real> v);

}
