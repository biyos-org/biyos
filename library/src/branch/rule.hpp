#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "model/model.hpp"
#include "tree/domain.hpp"
#include "tree/store.hpp"

#include <optional>
#include <span>
#include <string_view>

namespace biyos::branch
{

using Split = std::span<const tree::Branch>;

struct Subject
{
    const tree::Node &node;
    const tree::Box &box;
    std::optional<std::span<const Real>> point;
    const Model &model;
    const Tolerances &tolerances;
};

class BranchingRule : public Brick
{
  public:
    static constexpr std::string_view kRole = "branch";
    static constexpr Option kOption = Option::BranchRule;

    Split split(const Subject &subject, Timing timing);

  private:
    virtual Split do_split(const Subject &subject) = 0;
};

}
