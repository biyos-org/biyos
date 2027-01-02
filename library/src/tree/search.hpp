#pragma once

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/convergence/optgap.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "tree/domain.hpp"
#include "tree/select/best.hpp"
#include "tree/select/select.hpp"
#include "tree/store.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace biyos::tree
{

enum class Outcome
{
    Bounded,
    Infeasible,
    Unresolved,
};

struct Candidate
{
    Real objective;
    bool converged;
};

bool better(const Candidate &one, const Candidate &other) noexcept;

struct Evaluation
{
    Outcome outcome;
    Real bound;
    bool proved;
    Real exact = -kInfinity;
    std::optional<Candidate> candidate;
    std::optional<Candidate> claimed = std::nullopt;
};

struct Bounds
{
    Real pruning;
    Real proven;
    bool refuted = false;
};

Bounds merged(const Node &node, const Evaluation &evaluation) noexcept;

class Explorer
{
  public:
    virtual ~Explorer() = default;

    virtual Depths depths(const Box &box) const = 0;
    virtual Evaluation evaluate(const Node &node, const Box &box, Real incumbent) = 0;
    virtual void accept(const Node &node) = 0;
    virtual void hold(const Node &node) = 0;
    virtual std::span<const Branch> split(const Node &node,
                                          const Box &box,
                                          const Bounds &bounds) = 0;
};

struct Ending
{
    stopping::Report report;
    stopping::Incumbent incumbent;
    std::uint64_t source;
};

struct Result
{
    stopping::Report report;
    stopping::Tree tree;
    std::optional<std::uint64_t> source;
    std::optional<Ending> claimed = std::nullopt;
};

class Search
{
  public:
    Search(const Registry &registry, const Lookup &lookup, std::optional<Box> box);

    Result run(Explorer &explorer, const Deadline &deadline, Timing timing);

  private:
    struct Held
    {
        Real objective;
        std::uint64_t source;
    };

    const stopping::Report &decided(const Deadline &deadline, Timing timing);
    bool finished(const stopping::Report &report) const noexcept;
    Result ended();
    Index selected(Timing timing) const;
    void visit(Explorer &explorer, Index slot, Stream stream);
    Index settle(Explorer &explorer, Index slot, Outcome outcome, const Bounds &bounds);
    Index branch(Explorer &explorer, Index slot, const Bounds &bounds);
    bool offer(const std::optional<Candidate> &candidate, std::uint64_t id);
    bool hold(const std::optional<Candidate> &claimed, std::uint64_t id);
    std::optional<Ending> claimed(const stopping::Report &report) const;
    bool prunes(Real bound) const noexcept;
    void open(Index slot);
    void retire(Index slot, const Node &node);
    void close(Index slot, const Bounds &bounds);
    void refresh();
    Real incumbent() const noexcept;

    stopping::Policy policy_;
    stopping::OptimalityGap gap_;
    std::unique_ptr<NodeSelector> selector_;
    Best open_;
    Best proven_;
    Store store_;
    bool rooted_;
    std::vector<Child> children_;
    stopping::Tree tree_;
    Bounds closed_;
    std::optional<std::uint64_t> source_;
    std::optional<Held> held_;
};

}
