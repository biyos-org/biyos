#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/evaluation/gradient/gradient.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "solver/ranges.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace biyos::solver::nlp
{

struct Part
{
    Index function;
    Real weight;
    Real side;
};

struct Enclosed
{
    Real least;
    std::span<const Interval> slopes;
};

class Enclosures
{
  public:
    Enclosures(const Model &model, const Tolerances &tolerances);

    void place(const ipm::Bounds &box, std::span<const Real> x);
    std::optional<Enclosed> of(std::span<const Part> parts);

  private:
    struct Leaf
    {
        Offset node;
        Index column;
    };

    bool holds(const ipm::Bounds &box, std::span<const Real> x) const noexcept;
    bool defined(Index function) const noexcept;
    Interval total(std::span<const Part> parts) const;
    bool sweep(std::span<const Part> parts);
    void differentiate(const Part &part) noexcept;
    bool descend();
    void add(Index column, Interval slope) noexcept;

    const Model &model_;
    Tolerances tolerances_;
    Ranges ranges_;
    std::vector<Interval> proof_;
    std::vector<Leaf> leaves_;
    std::vector<bool> defined_;
    std::vector<Seed> seeds_;
    std::vector<Interval> adjoints_;
    std::vector<Interval> workspace_;
    std::vector<Interval> slopes_;
    bool inside_ = false;
    bool pinned_ = false;
};

}
