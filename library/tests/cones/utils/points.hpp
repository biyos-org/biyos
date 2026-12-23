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

inline constexpr std::array kShapes{
    Shape{.kind = ConeKind::Nonnegative, .dimension = 1},
    Shape{.kind = ConeKind::Nonnegative, .dimension = 4},
};

inline constexpr int kDraws = 20;

Tolerances tolerances();
Reals interior_of(const Shape &shape, Engine &engine);
Reals drawn(Index dimension, Engine &engine);
Real dot(std::span<const Real> a, std::span<const Real> b);
Real magnitude(std::span<const Real> a, std::span<const Real> b);
Reals moved(std::span<const Real> u, std::span<const Real> du, Real alpha);
Reals product(std::span<const Real> h, std::span<const Real> v);

}
