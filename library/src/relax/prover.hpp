#pragma once

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "expr/analysis/curvature/curvature.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "linalg/factor/factor.hpp"
#include "model/model.hpp"
#include "relax/components.hpp"

#include <memory>
#include <optional>
#include <vector>

namespace biyos::relax
{

struct Sides
{
    bool lower;
    bool upper;
};

class Prover
{
  public:
    Prover(const Model &model,
           const Registry &registry,
           const Lookup &lookup,
           Timing timing,
           const Deadline *deadline = nullptr);

    Curvature curvature(Index function);
    Sides sides(Index constraint);
    bool objective();

  private:
    Curvature prove(Index function);

    const Model &model_;
    Shapes shapes_;
    std::unique_ptr<linalg::LinearSolver> solver_;
    Components components_;
    std::vector<bool> covered_;
    std::vector<std::optional<Curvature>> found_;
};

}
