#pragma once

#include "branch/rule.hpp"
#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/convergence/optgap.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "solver/result.hpp"
#include "solver/search/candidate.hpp"
#include "solver/search/node.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"
#include "tree/store.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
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

    tree::Depths depths(const tree::Box &box) const override;
    tree::Evaluation evaluate(const tree::Node &node,
                              const tree::Box &box,
                              Real incumbent) override;
    void accept(const tree::Node &node) override;
    void hold(const tree::Node &node) override;
    std::span<const tree::Branch> split(const tree::Node &node,
                                        const tree::Box &box,
                                        const tree::Bounds &bounds) override;

    void replace_incumbent();

    std::span<const Real> incumbent() const noexcept;
    const Point &best() const noexcept;
    const Point &claimed() const noexcept;

  private:
    struct Found
    {
        std::string_view brick;
        Real objective = kInfinity;
        Point point;
    };

    bool proved(Real proven, Real incumbent) const noexcept;
    bool closed(const tree::Node &node,
                const NodeResult &solved,
                Real candidate,
                Real incumbent) const;
    void attempt(const tree::Node &node, const tree::Box &box, tree::Evaluation &evaluation);
    void weigh(std::string_view brick,
               const std::optional<tree::Candidate> &candidate,
               tree::Evaluation &evaluation);
    void keep(Found &found, std::string_view brick, Real objective) const;
    void announce(const Found &found) const;
    std::optional<tree::Candidate> repair(const tree::Box &box);
    std::optional<std::span<const Real>> point() const noexcept;
    void check(const tree::Node &node) const;

    NodeSolve &solve_;
    std::unique_ptr<branch::BranchingRule> rule_;
    Tolerances tolerances_;
    stopping::OptimalityGap gap_;
    const Deadline &deadline_;
    Timing timing_;
    std::optional<std::uint64_t> evaluated_;
    std::vector<Real> point_;
    bool pointed_ = false;
    Real value_ = -kInfinity;
    Pins pins_;
    bool leaf_ = false;
    Found found_;
    Found passed_;
    Found best_;
    Found held_;
};

}
