#pragma once

#include "core/numbers.hpp"
#include "draws.hpp"
#include "linalg/product/absorb.hpp"
#include "linalg/sparse/block.hpp"
#include "tiles/tiles.hpp"

#include <vector>

namespace biyos::test
{

struct Source
{
    linalg::Block l;
    Pivots pivots;
    std::vector<Index> rows;

    linalg::Factored view() const;
};

Source source_of(Engine &engine, const std::vector<Index> &sizes, const std::vector<Index> &rows);
std::vector<linalg::Factored> views_of(const std::vector<Source> &sources);
std::vector<Index> run_of(Index first, Index size);
std::vector<Index> scattered(Engine &engine, Index size, Index bound);
std::vector<Index> mixed(Index pivots);

}
