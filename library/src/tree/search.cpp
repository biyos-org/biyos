#include "tree/search.hpp"

#include "core/env/status.hpp"
#include "core/numeric/limits.hpp"
#include "core/stopping/global.hpp"
#include "tree/events.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace biyos::tree
{

using stopping::Incumbent;
using stopping::Report;

namespace
{

Entry entry_of(Index slot, const Node &node, Real bound) noexcept
{
    return {.id = node.id,
            .parent = node.parent,
            .depth = node.depth,
            .bound = bound,
            .estimate = node.estimate,
            .slot = slot};
}

Bounds bounds_of(const Node &node) noexcept
{
    return {.pruning = node.bound, .proven = node.proven};
}

bool finite(const std::optional<Candidate> &candidate) noexcept
{
    return candidate && std::isfinite(candidate->objective);
}

}

bool better(const Candidate &one, const Candidate &other) noexcept
{
    if (one.objective < other.objective)
    {
        return true;
    }
    return !(other.objective < one.objective) && one.converged && !other.converged;
}

Bounds merged(const Node &node, const Evaluation &evaluation) noexcept
{
    const Real bound = evaluation.bound;
    const bool proved = evaluation.proved;
    const Bounds held{.pruning = node.bound, .proven = (std::max)(node.proven, evaluation.exact)};
    switch (evaluation.outcome)
    {
    case Outcome::Bounded:
        return {.pruning = (std::max)(held.pruning, bound),
                .proven = proved ? (std::max)(held.proven, bound) : held.proven,
                .refuted = proved && bound >= kInfinity};
    case Outcome::Infeasible:
        return proved ? Bounds{.pruning = kInfinity, .proven = kInfinity, .refuted = true} : held;
    case Outcome::Unresolved:
        return held;
    }
    return held;
}

Search::Search(const Registry &registry, const Lookup &lookup, std::optional<Box> box)
    : policy_(registry, lookup, stopping::global_preset()), gap_(lookup),
      selector_(registry.select<NodeSelector>(lookup)), store_(box ? std::move(*box) : Box({}, {})),
      rooted_(box.has_value()), tree_{.incumbent = std::nullopt,
                                      .bound = -kInfinity,
                                      .proven = -kInfinity,
                                      .nodes = 0,
                                      .open = 0,
                                      .undecided = false},
      closed_{.pruning = kInfinity, .proven = kInfinity, .refuted = true}
{
}

Result Search::run(Explorer &explorer, const Deadline &deadline, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "tree", "search");
    if (rooted_)
    {
        selector_->start(explorer.depths(store_.box()));
        open(store_.root(-kInfinity, -kInfinity, -kInfinity));
    }
    for (;;)
    {
        refresh();
        if (finished(decided(deadline, timing)))
        {
            return ended();
        }
        visit(explorer, selected(timing), timing.stream);
    }
}

const Report &Search::decided(const Deadline &deadline, Timing timing)
{
    stopping::Record record;
    record.tree = tree_;
    record.deadline = &deadline;
    return policy_.decide(record, timing);
}

bool Search::finished(const Report &report) const noexcept
{
    return stopping::converged(report) || stopping::limit_of(report) || tree_.open == 0;
}

Result Search::ended()
{
    tree_.bound = (std::max)(tree_.bound, tree_.proven);
    stopping::Record record;
    record.tree = tree_;
    const Report &report = policy_.recheck(record);
    return {.report = report, .tree = tree_, .source = source_, .claimed = claimed(report)};
}

std::optional<Ending> Search::claimed(const Report &report) const
{
    const std::optional<Incumbent> &lowest = tree_.incumbent;
    if (!held_ || !lowest || lowest->claim != Claim::None ||
        !gap_.closes(held_->objective, lowest->objective))
    {
        return std::nullopt;
    }
    const Incumbent incumbent{.objective = held_->objective, .claim = Claim::Local};
    stopping::Record record;
    record.tree = tree_;
    record.tree->incumbent = incumbent;
    record.tree->open = 0;
    Ending ending{.report = report, .incumbent = incumbent, .source = held_->source};
    policy_.recheck(record, ending.report);
    return ending;
}

Index Search::selected(Timing timing) const
{
    const Timer timer(timing.stream, timing.tree, "tree", "select");
    return *selector_->next(incumbent());
}

void Search::visit(Explorer &explorer, Index slot, Stream stream)
{
    const Node node = store_.node(slot);
    retire(slot, node);
    if (prunes(node.bound))
    {
        close(slot, bounds_of(node));
        return;
    }
    store_.move(slot);
    const Evaluation evaluation = explorer.evaluate(node, store_.box(), incumbent());
    const Bounds bounds = merged(node, evaluation);
    ++tree_.nodes;
    if (offer(evaluation.candidate, node.id))
    {
        explorer.accept(node);
    }
    if (hold(evaluation.claimed, node.id))
    {
        explorer.hold(node);
    }
    const std::optional<std::uint64_t> parent =
        node.parent < 0 ? std::nullopt : std::optional(store_.node(node.parent).id);
    const Index split = settle(explorer, slot, evaluation.outcome, bounds);
    refresh();
    announce(stream,
             Visit{.node = node,
                   .parent = parent,
                   .bounds = bounds,
                   .evaluation = evaluation,
                   .split = split,
                   .tree = tree_});
}

Index Search::settle(Explorer &explorer, Index slot, Outcome outcome, const Bounds &bounds)
{
    const bool infeasible = outcome == Outcome::Infeasible || bounds.refuted;
    if (infeasible || prunes(bounds.pruning))
    {
        close(slot, bounds);
        return 0;
    }
    return branch(explorer, slot, bounds);
}

Index Search::branch(Explorer &explorer, Index slot, const Bounds &bounds)
{
    const std::span<const Branch> branches =
        explorer.split(store_.node(slot), store_.box(), bounds);
    if (branches.empty())
    {
        tree_.undecided = true;
        close(slot, bounds);
        return 0;
    }
    children_.clear();
    for (const Branch &branch : branches)
    {
        children_.push_back({.changes = branch.changes,
                             .bound = bounds.pruning,
                             .proven = bounds.proven,
                             .estimate = branch.estimate});
    }
    for (const Index child : store_.add(slot, children_))
    {
        open(child);
    }
    store_.close(slot);
    return static_cast<Index>(branches.size());
}

bool Search::offer(const std::optional<Candidate> &candidate, std::uint64_t id)
{
    if (!finite(candidate))
    {
        return false;
    }
    if (tree_.incumbent)
    {
        const Incumbent &held = *tree_.incumbent;
        const bool converged = held.claim != Claim::None;
        if (!better(*candidate, {.objective = held.objective, .converged = converged}))
        {
            return false;
        }
    }
    const Claim claim = candidate->converged ? Claim::Local : Claim::None;
    tree_.incumbent = Incumbent{.objective = candidate->objective, .claim = claim};
    source_ = id;
    return true;
}

bool Search::hold(const std::optional<Candidate> &claimed, std::uint64_t id)
{
    if (!finite(claimed) || (held_ && !(claimed->objective < held_->objective)))
    {
        return false;
    }
    held_ = Held{.objective = claimed->objective, .source = id};
    return true;
}

bool Search::prunes(Real bound) const noexcept
{
    return tree_.incumbent && gap_.closes(tree_.incumbent->objective, bound);
}

void Search::open(Index slot)
{
    const Node &node = store_.node(slot);
    const Entry entry = entry_of(slot, node, node.bound);
    selector_->open(entry);
    open_.open(entry);
    proven_.open(entry_of(slot, node, node.proven));
    ++tree_.open;
}

void Search::retire(Index slot, const Node &node)
{
    const Entry entry = entry_of(slot, node, node.bound);
    selector_->close(entry);
    open_.close(entry);
    proven_.close(entry_of(slot, node, node.proven));
    --tree_.open;
}

void Search::close(Index slot, const Bounds &bounds)
{
    closed_.pruning = (std::min)(closed_.pruning, bounds.pruning);
    closed_.proven = (std::min)(closed_.proven, bounds.proven);
    closed_.refuted = closed_.refuted && bounds.refuted;
    store_.close(slot);
}

void Search::refresh()
{
    const Real found = incumbent();
    tree_.bound = (std::min)(closed_.pruning, found);
    tree_.proven = (std::min)(closed_.proven, found);
    tree_.refuted = closed_.refuted;
    if (const std::optional<Index> slot = open_.next(found))
    {
        tree_.bound = (std::min)(tree_.bound, store_.node(*slot).bound);
    }
    if (const std::optional<Index> slot = proven_.next(found))
    {
        tree_.proven = (std::min)(tree_.proven, store_.node(*slot).proven);
    }
}

Real Search::incumbent() const noexcept
{
    return tree_.incumbent ? tree_.incumbent->objective : kInfinity;
}

}
