#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/pivot/pivot.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::numeric
{

struct Panel
{
    Offset values;
    Offset rows;
    Index front;
    Index summed;
    Index count;
    Index position;

    Index contribution() const noexcept { return front - count; }
};

class Store
{
  public:
    void reserve(const Room &room, Index size, Index nodes);
    void clear() noexcept;

    Offset values() const noexcept;
    Offset rows() const noexcept;
    Index position() const noexcept;
    Index nodes() const noexcept;

    std::span<Index> open(Index node, Index front, Index summed);
    void keep(Index node, const Elimination &elimination, Tile<const Real> front);

    const Panel &panel(Index node) const noexcept;
    std::span<const Index> rows(Index node) const noexcept;
    Tile<const Real> factor(Index node) const;
    Diagonal diagonal() const noexcept;
    std::span<const Index> order() const noexcept;

  private:
    void permute(Panel &panel, std::span<const Index> permutation);
    void copy(Panel &panel, Tile<const Real> front);
    void place(const Panel &panel, const Diagonal &d);

    std::vector<Panel> panels_;
    std::vector<Index> rows_;
    std::vector<Real> values_;
    std::vector<Real> main_;
    std::vector<Real> below_;
    std::vector<Index> sizes_;
    std::vector<Index> order_;
    std::vector<Index> permuted_;
    Offset used_values_ = 0;
    Offset used_rows_ = 0;
    Index position_ = 0;
    Index pivots_ = 0;
};

}
