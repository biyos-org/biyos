#pragma once

#include "core/numbers.hpp"
#include "expr/analysis/curvature/outline.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/node.hpp"

#include <cstdint>

namespace biyos::relax
{

struct Patch
{
    Interval box;
    Interval image;
};

class View
{
  public:
    View(Operator op, Real constant) noexcept;

    View mirror() const noexcept;
    View negation() const noexcept;
    bool is_mirrored() const noexcept;
    bool is_negated() const noexcept;

    Patch over(Interval box) const noexcept;
    Patch at(Real point) const noexcept;
    Interval slope(const Patch &patch) const noexcept;

    Arcs arcs(Interval box) const noexcept;
    Arc arc(std::int64_t position) const noexcept;
    Curvature curvature(Interval box) const noexcept;
    bool is_curved(Interval box) const noexcept;

  private:
    Curvature turned(Curvature curvature) const noexcept;

    Operator op_;
    Real constant_;
    Outline outline_;
    bool mirrored_ = false;
    bool negated_ = false;
};

}
