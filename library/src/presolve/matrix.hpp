#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "model/model.hpp"

#include <span>
#include <vector>

namespace biyos::presolve
{

inline constexpr Index kNone = -1;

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

struct Range
{
    Real lower;
    Real upper;
};

struct Origin
{
    Index row;
    Real reach;
};

struct Origins
{
    Origin lower;
    Origin upper;
};

inline constexpr Origins kGiven{.lower = {.row = kNone, .reach = 0.0},
                                .upper = {.row = kNone, .reach = 0.0}};

struct Limits
{
    Bounds bounds;
    Band own;
    Range box;
    Range edges;
    Origins origins;
};

struct Row : Limits
{
    Real constant;
    Index live;
    bool affine;
    bool kept;
};

struct Column : Limits
{
    Range extent;
    bool booked;
};

bool derived(const Limits &limits) noexcept;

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
    Index n_tightened() const noexcept;
    Index n_pinned() const noexcept;
    const Row &row(Index i) const noexcept;
    const Column &column(Index j) const noexcept;
    std::span<const Entry> row_entries(Index i) const noexcept;
    std::span<const Entry> column_entries(Index j) const noexcept;

    void book(Index j) noexcept;
    void remove(Index i) noexcept;
    void restore(const Model &model);
    void tighten_column(Index j,
                        const Bounds &bounds,
                        const Origins &origins,
                        Range edges) noexcept;
    void narrow_column(Index j, Band band, Range edges) noexcept;
    void confine(Index j, Range extent) noexcept;
    void tighten_row(Index i, const Bounds &bounds, const Origins &origins, Range edges) noexcept;
    void narrow_row(Index i, Band band, Range edges) noexcept;

  private:
    void tighten(Limits &limits,
                 const Bounds &bounds,
                 const Origins &origins,
                 Range edges) noexcept;

    Lines across_;
    Lines down_;
    std::vector<Column> columns_;
    std::vector<Row> rows_;
    Index removed_ = 0;
    Index booked_ = 0;
    Index tightened_ = 0;
    Index pinned_ = 0;
};

}
