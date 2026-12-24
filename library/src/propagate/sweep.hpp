#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/forms/terms.hpp"
#include "expr/graph/graph.hpp"
#include "model/model.hpp"
#include "propagate/rows.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace biyos::propagate
{

struct Bounds
{
    std::span<Real> lower;
    std::span<Real> upper;
};

struct Proof
{
    Family family;
    Index index;
};

struct Step
{
    Index moved = 0;
    Index rows = 0;
    std::optional<Proof> proof;
};

class Sweep
{
  public:
    Sweep(const Model &model, const Rows &rows, const Tolerances &tolerances);

    std::optional<Proof> start(const Bounds &box);
    Step run();
    void finish(const Bounds &box) const;

  private:
    struct Ends
    {
        std::vector<Real> lower;
        std::vector<Real> upper;
    };

    std::optional<Proof> load_columns(const Bounds &box);
    std::optional<Proof> load_sides();
    std::size_t gather(const Row &row);
    void scatter(const Row &row);
    void narrow(Index position, Step &step);
    void narrow_square(const QuadraticTerm &term, Interval square);
    void narrow_product(const QuadraticTerm &term, Interval product);
    void drain();
    void push(Offset node);
    std::optional<Proof> commit(Step &step);
    void requeue(Index column);
    bool tighten_lower(Index column, Real end);
    bool tighten_upper(Index column, Real end);

    const Model &model_;
    const Rows &rows_;
    const Tolerances &tolerances_;
    const Graph &graph_;
    std::vector<Band> bands_;
    std::vector<Interval> sides_;
    std::vector<Interval> columns_;
    std::vector<Interval> nodes_;
    std::vector<Interval> narrowing_;
    std::vector<Interval> values_;
    std::vector<Interval> suffixes_;
    std::vector<Real> weights_;
    std::vector<Interval> saved_;
    std::vector<Offset> heap_;
    std::vector<std::uint8_t> held_;
    std::vector<std::uint8_t> queued_;
    std::vector<std::uint8_t> next_;
    Ends bounds_;
    Ends marks_;
};

}
