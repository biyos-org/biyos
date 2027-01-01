#pragma once

#include "core/numbers.hpp"
#include "draws.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"

#include <vector>

namespace biyos::test
{

constexpr Index kMargin = 1;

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
linalg::Block drawn(Engine &engine, linalg::Shape shape, Index margin = kMargin);
linalg::Tile<Real> inside(linalg::Block &block, Index margin = kMargin);
linalg::Tile<const Real> inside(const linalg::Block &block, Index margin = kMargin);
linalg::Block leading(const linalg::Block &block, Index columns);
void expect_same(const linalg::Block &have, const linalg::Block &want);

}
