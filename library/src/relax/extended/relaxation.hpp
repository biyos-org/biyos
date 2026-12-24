#pragma once

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "model/model.hpp"
#include "relax/extended/layout.hpp"
#include "relax/extended/update.hpp"

#include <span>

namespace biyos::relax
{

class Relaxation
{
  public:
    Relaxation(const Model &user, Layout layout);

    const Layout &layout() const noexcept { return layout_; }
    const Model &model() const noexcept { return model_; }

    void update(std::span<const Real> lower, std::span<const Real> upper, Timing timing);

  private:
    Layout layout_;
    Model model_;
    Updater updater_;
};

Relaxation relaxation_of(const Model &user,
                         const Registry &registry,
                         const Lookup &lookup,
                         Timing timing,
                         const Deadline *deadline = nullptr);

}
