#pragma once

#include "branch/rule.hpp"
#include "tree/domain.hpp"

#include <array>

namespace biyos::branch
{

class Fractional final : public BranchingRule
{
  private:
    Split do_split(const Subject &subject) override;

    std::array<tree::Change, 2> changes_{};
    std::array<tree::Branch, 2> branches_{};
};

}
