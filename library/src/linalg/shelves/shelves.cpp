#include "linalg/shelves/shelves.hpp"

#include "core/numbers.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/numeric/pass.hpp"
#include "linalg/numeric/split.hpp"
#include "linalg/numeric/stack.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/numeric/tally.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/symbolic/analyse.hpp"

#include <algorithm>
#include <cstddef>
#include <vector>

namespace biyos::linalg
{

namespace
{

using numeric::Outcome;
using numeric::Room;

const Outcome kSkipped{.fits = true, .need = {}, .node = 0, .tally = {}};

std::vector<Index> bases_of(const symbolic::Tree &tree, const numeric::Split &split)
{
    std::vector<Index> bases;
    for (Index task = 0; task < split.tasks(); ++task)
    {
        bases.push_back(tree.nodes[to_size(split.shelf(task).front())].start);
    }
    bases.push_back(0);
    return bases;
}

bool refused(const Outcome &outcome) noexcept
{
    return outcome.tally.claim == Report::Claim::None;
}

}

void Shelves::analyse(const symbolic::Tree &tree,
                      Offset grain,
                      const Pivoting &pivoting,
                      std::size_t lanes)
{
    split_ = numeric::Split(tree.nodes, grain);
    budgets_ = numeric::budgets_of(tree, split_);
    bases_ = bases_of(tree, split_);
    stacks_.assign(budgets_.size(), numeric::Stack{});
    outcomes_.assign(budgets_.size(), kSkipped);
    lanes_.clear();
    for (std::size_t lane = 0; lane < lanes; ++lane)
    {
        lanes_.push_back({.pivoting = pivoting.fresh(), .scratch = {}});
    }
    size_ = tree.permutation.size();
    nodes_ = to_index(tree.nodes.size());
    reserve();
}

bool Shelves::run(const Job &job)
{
    bool stopped = false;
    for (Index task = 0; task < split_.tasks(); ++task)
    {
        outcomes_[to_size(task)] = pass(job, task, lanes_.front());
        stopped = stopped || !outcomes_[to_size(task)].fits || refused(outcomes_[to_size(task)]);
    }
    const Index top = split_.top();
    outcomes_[to_size(top)] = stopped ? kSkipped : pass(job, top, lanes_.front());
    return std::ranges::all_of(outcomes_, &Outcome::fits);
}

Room Shelves::grow()
{
    for (std::size_t shelf = 0; shelf < outcomes_.size(); ++shelf)
    {
        const Outcome &outcome = outcomes_[shelf];
        if (!outcome.fits)
        {
            budgets_[shelf].grow(outcome.need, outcome.node);
        }
    }
    reserve();
    Room room{};
    for (const numeric::Budget &budget : budgets_)
    {
        room.values += budget.room().values;
        room.rows += budget.room().rows;
        room.stack += budget.room().stack;
        room.front = (std::max)(room.front, budget.room().front);
    }
    return room;
}

numeric::Tally Shelves::tally() const noexcept
{
    numeric::Tally tally;
    for (const Outcome &outcome : outcomes_)
    {
        tally.merge(outcome.tally);
    }
    return tally;
}

const numeric::Store &Shelves::store() const noexcept
{
    return store_;
}

Offset Shelves::peak() const noexcept
{
    Offset peak = 0;
    for (const numeric::Stack &stack : stacks_)
    {
        peak += stack.peak();
    }
    return peak;
}

Index Shelves::front() const noexcept
{
    Index front = 0;
    for (const numeric::Budget &budget : budgets_)
    {
        front = (std::max)(front, budget.room().front);
    }
    return front;
}

Outcome Shelves::pass(const Job &job, Index shelf, Lane &lane)
{
    const numeric::Plan plan{.tree = job.tree,
                             .children = job.children,
                             .entries = job.entries,
                             .split = split_};
    const numeric::Tools tools{.kernel = job.kernel,
                               .pivoting = *lane.pivoting,
                               .store = store_,
                               .stacks = stacks_,
                               .scratch = lane.scratch};
    return numeric::Pass(plan, job.input, tools, shelf).run(budgets_[to_size(shelf)].room());
}

void Shelves::reserve()
{
    std::vector<numeric::Shelf> shelves;
    for (std::size_t shelf = 0; shelf < budgets_.size(); ++shelf)
    {
        shelves.push_back({.room = budgets_[shelf].room(), .base = bases_[shelf]});
        stacks_[shelf].reserve(budgets_[shelf].room().stack);
    }
    store_.reserve(shelves, size_, nodes_);
    for (Lane &lane : lanes_)
    {
        lane.scratch.reserve(front());
        lane.pivoting->prepare(front());
    }
}

}
