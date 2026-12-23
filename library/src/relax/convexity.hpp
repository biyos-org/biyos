#pragma once

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "model/model.hpp"

#include <vector>

namespace biyos::relax
{

struct Sides
{
    bool lower;
    bool upper;
};

class Convexity
{
  public:
    Convexity(const Model &model, const Registry &registry, const Lookup &lookup, Timing timing);

    Curvature curvature(Index function) const noexcept;
    Sides sides(Index constraint) const noexcept;
    bool objective() const noexcept;
    bool convex() const noexcept;

  private:
    std::vector<Curvature> curvatures_;
    std::vector<Sides> sides_;
    bool objective_ = false;
    bool convex_ = false;
};

}
