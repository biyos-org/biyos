#pragma once

#include "core/numbers.hpp"
#include "draws.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/sparse/block.hpp"

#include <vector>

namespace biyos::test
{

struct Pivots
{
    std::vector<Real> main;
    std::vector<Real> below;
    std::vector<Index> sizes;

    linalg::Diagonal view() const { return {.main = main, .below = below, .sizes = sizes}; }
};

Pivots pivots_of(Engine &engine, const std::vector<Index> &sizes);
bool ones_only(const std::vector<Index> &sizes);
Index order_of(const std::vector<Index> &sizes);
linalg::Block drawn(Engine &engine, linalg::Shape shape);
linalg::Tile<Real> inside(linalg::Block &block);
linalg::Tile<const Real> inside(const linalg::Block &block);
void expect_same(const linalg::Block &have, const linalg::Block &want);

}
