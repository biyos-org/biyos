#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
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
    Index pivot;
    Index pivots;
    Index shelf;

    Index contribution() const noexcept { return front - count; }
};

struct Usage
{
    Offset values;
    Offset rows;
};

struct Shelf
{
    Room room;
    Index base;
};

class Store
{
  public:
    void reserve(std::span<const Shelf> shelves, Index size, Index nodes);
    void clear(Index shelf) noexcept;

    Usage usage(Index shelf) const noexcept;
    Index position() const noexcept;
    Index nodes() const noexcept;

    std::span<Index> open(Index shelf, Index node, Index front, Index summed);
    void keep(Index node, const Elimination &elimination, Tile<const Real> front);
    void join(Index shelf, std::span<const Index> nodes);

    const Panel &panel(Index node) const noexcept;
    std::span<const Index> rows(Index node) const noexcept;
    Tile<const Real> factor(Index node) const;
    Diagonal diagonal(Index node) const noexcept;
    Diagonal diagonal() const noexcept;
    std::span<const Index> order() const noexcept;

  private:
    struct Cursor
    {
        Offset values;
        Offset rows;
        Index position;
        Index pivots;
    };

    struct Region
    {
        Cursor start;
        Cursor at;
        Room room;
        Offset scratch;
    };

    struct Pivots
    {
        std::vector<Real> main;
        std::vector<Real> below;
        std::vector<Index> sizes;
        std::vector<Index> order;

        void reserve(Index size);
    };

    bool joined(const Panel &panel) const noexcept;
    void permute(Panel &panel, std::span<const Index> permutation);
    void copy(Panel &panel, Tile<const Real> front);
    void place(Panel &panel, const Diagonal &d);

    std::vector<Panel> panels_;
    std::vector<Region> regions_{Region{}};
    std::vector<Index> rows_;
    std::vector<Real> values_;
    std::vector<Index> permuted_;
    Pivots final_;
    Pivots side_;
};

}
