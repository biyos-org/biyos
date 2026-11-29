#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/ldl.hpp"
#include "linalg/dense/tile.hpp"

#include <span>

namespace biyos::linalg
{

void pivot_order(const Ldl &ldl, std::span<Index> order);
void forward(const Ldl &ldl, Tile<Real> b, const Timing &timing);
void divide(const Ldl &ldl, Tile<Real> b, const Timing &timing);
void backward(const Ldl &ldl, Tile<Real> b, const Timing &timing);

}
