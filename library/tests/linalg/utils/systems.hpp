#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"

#include <cstdint>

namespace biyos::test
{

struct Inertia
{
    Index positive;
    Index negative;
    Index zero;

    bool operator==(const Inertia &) const = default;
};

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

System quasidefinite(std::uint64_t seed, const Sizes &sizes);
System indefinite(std::uint64_t seed, const Sizes &sizes);
System singular(std::uint64_t seed, const Sizes &sizes, Index copies);
System badly_scaled(const System &system, std::uint64_t seed, int spread);

}
