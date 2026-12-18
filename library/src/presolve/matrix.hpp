#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "model/model.hpp"

#include <span>
#include <vector>

namespace biyos::presolve
{

struct Entry
{
    Index index;
    Real coefficient;
};

struct Bounds
{
    Real lower;
    Real upper;
    Band band;
};

struct Row
{
    Real constant;
    Bounds bounds;
    Index live;
    bool affine;
    bool kept;
};

struct Column
{
    Bounds bounds;
    bool booked;
};

struct Lines
{
    std::vector<Offset> starts;
    std::vector<Entry> entries;
};

class Matrix
{
  public:
    explicit Matrix(const Model &model);

    Index n_rows() const noexcept;
    Index n_columns() const noexcept;
    Offset n_entries() const noexcept;
    Index n_removed() const noexcept;
    Index n_booked() const noexcept;
    const Row &row(Index i) const noexcept;
    const Column &column(Index j) const noexcept;
    std::span<const Entry> row_entries(Index i) const noexcept;
    std::span<const Entry> column_entries(Index j) const noexcept;

    void book(Index j) noexcept;
    void remove(Index i) noexcept;
    void restore(const Model &model);

  private:
    Lines across_;
    Lines down_;
    std::vector<Column> columns_;
    std::vector<Row> rows_;
    Index removed_ = 0;
    Index booked_ = 0;
};

}
