#pragma once

#include "branch/rule.hpp"
#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "solver/search/node.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"
#include "tree/store.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace biyos::solver::search
{

class Explorer final : public tree::Explorer
{
  public:
    Explorer(NodeSolve &solve,
             const Registry &registry,
             const Lookup &lookup,
             const Deadline &deadline,
             Timing timing);

    tree::Evaluation evaluate(const tree::Node &node,
                              const tree::Box &box,
                              Real incumbent) override;
    void accept(const tree::Node &node) override;
    std::span<const tree::Branch> split(const tree::Node &node,
                                        const tree::Box &box,
                                        const tree::Bounds &bounds) override;

    std::span<const Real> incumbent() const noexcept;

  private:
    std::optional<tree::Candidate> attempt();
    void check(const tree::Node &node) const;

    NodeSolve &solve_;
    std::unique_ptr<branch::BranchingRule> rule_;
    Tolerances tolerances_;
    const Deadline &deadline_;
    Timing timing_;
    std::optional<std::uint64_t> evaluated_;
    std::optional<std::span<const Real>> point_;
    std::vector<Real> found_;
    std::vector<Real> incumbent_;
};

}
