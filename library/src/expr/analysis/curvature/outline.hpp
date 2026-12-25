#pragma once

#include "core/numbers.hpp"
#include "expr/analysis/curvature/bends.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/curvature/waves.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/node.hpp"

#include <cstdint>
#include <optional>

namespace biyos
{

class Outline
{
  public:
    explicit Outline(const Bend &shape) noexcept : bend_(&shape) {}

    explicit Outline(const Wave &shape) noexcept : wave_(&shape) {}

    Domain domain() const noexcept;
    bool defined(Interval box) const noexcept;
    std::optional<Interval> period() const noexcept;
    Arcs arcs(Interval box) const noexcept;
    Arc arc(std::int64_t position) const noexcept;
    Profile profile(Interval box) const noexcept;

  private:
    const Bend *bend_ = nullptr;
    const Wave *wave_ = nullptr;
};

Outline outline_of(Operator op, Real constant) noexcept;

}
