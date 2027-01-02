#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"

#include <cstdint>

namespace biyos::test
{

using linalg::Inertia;

constexpr int kSpread = 24;
constexpr int kMild = 3;

struct System
{
    linalg::Matrix matrix;
    linalg::Block dense;
    Inertia inertia;
};

struct Sizes
{
    Index primal;
    Index dual;
    Index links;
};

constexpr Sizes kSizes{.primal = 30, .dual = 12, .links = 3};

System quasidefinite(std::uint64_t seed, const Sizes &sizes);
System indefinite(std::uint64_t seed, const Sizes &sizes);
System singular(std::uint64_t seed, const Sizes &sizes, Index copies);
System weak(std::uint64_t seed, const Sizes &sizes);
System badly_scaled(const System &system, std::uint64_t seed, int spread);
System dependent();

}
