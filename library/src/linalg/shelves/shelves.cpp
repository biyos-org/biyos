#include "linalg/shelves/shelves.hpp"

#include "core/env/fault.hpp"
#include "core/env/pool.hpp"
#include "core/numbers.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/kernel/tiled.hpp"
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
#include <span>
#include <vector>

namespace biyos::linalg
{

namespace
{

using numeric::Outcome;
using numeric::Room;

constexpr std::size_t kTopLane = 0;

const Outcome kSkipped{.fits = true, .need = {}, .node = 0, .peak = 0, .tally = {}};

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

Shelves::Shelves(const Threads &threads) noexcept : threads_(threads) {}

void Shelves::analyse(const symbolic::Tree &tree, const Pivoting &pivoting)
{
    split_ = numeric::Split(tree.nodes, threads_.grain);
    budgets_ = numeric::budgets_of(tree, split_);
    bases_ = bases_of(tree, split_);
    held_.assign(budgets_.size(), numeric::Stack{});
    outcomes_.assign(budgets_.size(), kSkipped);
    lanes_.clear();
    const std::size_t tasks = to_size(split_.tasks());
    const std::size_t lanes = (std::max)((std::min)(threads_.count, tasks), std::size_t{1});
    task_lanes_ = lanes == tasks;
    for (std::size_t lane = 0; lane < lanes; ++lane)
    {
        lanes_.push_back({.pivoting = pivoting.fresh(), .scratch = {}, .stack = {}});
    }
    size_ = tree.permutation.size();
    nodes_ = to_index(tree.nodes.size());
    reserve();
}

bool Shelves::run(const Job &job)
{
    Fault fault;
    Runner runner{.shelves = *this, .job = job, .fault = fault};
    threads_.pool.run(threads_.count, to_size(split_.tasks()), runner);
    fault.raise();
    Tiled tiled(job.kernel, threads_.pool, threads_.count);
    const Index top = split_.top();
    outcomes_[to_size(top)] = stopped() ? kSkipped : pass(job, top, lanes_[kTopLane], tiled);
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
    return reserved();
}

Room Shelves::reserved() const noexcept
{
    Room room{};
    for (const numeric::Budget &budget : budgets_)
    {
        room.values += budget.room().values;
        room.rows += budget.room().rows;
        room.front = (std::max)(room.front, budget.room().front);
    }
    for (const numeric::Stack &held : held_)
    {
        room.held += held.capacity();
    }
    for (const Lane &lane : lanes_)
    {
        room.stack += lane.stack.capacity();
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
    for (const Outcome &outcome : outcomes_)
    {
        peak += outcome.peak;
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

void Shelves::Runner::operator()(std::size_t task, std::size_t worker) const noexcept
{
    try
    {
        const Index shelf = to_index(task);
        Lane &lane = shelves.lane_of(task, worker);
        shelves.outcomes_[task] = shelves.pass(job, shelf, lane, job.kernel);
    }
    catch (...)
    {
        fault.keep(task);
    }
}

Outcome Shelves::pass(const Job &job, Index shelf, Lane &lane, Kernel &kernel)
{
    const numeric::Plan plan{.tree = job.tree,
                             .children = job.children,
                             .entries = job.entries,
                             .split = split_};
    const numeric::Tools tools{.kernel = kernel,
                               .pivoting = *lane.pivoting,
                               .store = store_,
                               .stack = lane.stack,
                               .held = held_,
                               .scratch = lane.scratch};
    return numeric::Pass(plan, job.input, tools, shelf).run(budgets_[to_size(shelf)].room());
}

Shelves::Lane &Shelves::lane_of(std::size_t task, std::size_t worker) noexcept
{
    return lanes_[task_lanes_ ? task : worker];
}

bool Shelves::stopped() const noexcept
{
    const auto tasks = std::span(outcomes_).first(to_size(split_.tasks()));
    return !std::ranges::all_of(tasks, &Outcome::fits) || std::ranges::any_of(tasks, refused);
}

Offset Shelves::stack_of(std::size_t lane) const noexcept
{
    const std::size_t shelves = lane == kTopLane ? budgets_.size() : to_size(split_.tasks());
    Offset most = 0;
    for (std::size_t shelf = 0; shelf < shelves; ++shelf)
    {
        most = (std::max)(most, budgets_[shelf].room().stack);
    }
    return most;
}

void Shelves::reserve()
{
    std::vector<numeric::Shelf> shelves;
    for (std::size_t shelf = 0; shelf < budgets_.size(); ++shelf)
    {
        shelves.push_back({.room = budgets_[shelf].room(), .base = bases_[shelf]});
        held_[shelf].reserve(budgets_[shelf].room().held);
    }
    store_.reserve(shelves, size_, nodes_);
    for (std::size_t lane = 0; lane < lanes_.size(); ++lane)
    {
        lanes_[lane].stack.reserve(stack_of(lane));
        lanes_[lane].scratch.reserve(front());
        lanes_[lane].pivoting->prepare(front());
    }
}

}
