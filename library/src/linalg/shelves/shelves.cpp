#include "linalg/shelves/shelves.hpp"

#include "core/env/fault.hpp"
#include "core/env/pool.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/kernel/tiled.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/numeric/notices.hpp"
#include "linalg/numeric/pass.hpp"
#include "linalg/numeric/split.hpp"
#include "linalg/numeric/stack.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/numeric/tally.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/shelves/layout.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/utils/saturated.hpp"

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
using numeric::State;

const Outcome kSkipped{.state = State::Fitted, .need = {}, .peak = 0, .growth = {}, .tally = {}};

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

bool halted(const Outcome &outcome) noexcept
{
    return outcome.state == State::Halted;
}

bool spent_in(const Outcome &outcome) noexcept
{
    return outcome.state == State::Spent;
}

bool fell_short(const Outcome &outcome) noexcept
{
    return outcome.state == State::Short;
}

bool refused(const Outcome &outcome) noexcept
{
    return outcome.tally.claim == Report::Claim::None;
}

}

Shelves::Shelves(const Threads &threads) : threads_(threads) {}

void Shelves::analyse(const symbolic::Tree &tree, const Pivoting &pivoting)
{
    split_ = numeric::Split(tree.nodes, tree.flops, threads_.grain);
    budgets_ = numeric::budgets_of(tree, split_);
    bases_ = bases_of(tree, split_);
    held_.assign(budgets_.size(), numeric::Stack{});
    outcomes_.assign(budgets_.size(), kSkipped);
    lanes_.clear();
    const std::size_t tasks = to_size(split_.tasks());
    const std::size_t lanes = (std::max)((std::min)(threads_.count, tasks), std::size_t{1});
    dedicated_ = lanes == tasks;
    top_lanes_ = 1;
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
    if (!ready_)
    {
        reserve();
    }
    Fault fault;
    Runner runner{.shelves = *this, .job = job, .fault = fault};
    threads_.pool.run(threads_.count, to_size(split_.tasks()), runner);
    fault.raise();
    const std::size_t top = to_size(split_.top());
    outcomes_[top] = kSkipped;
    if (!unfinished())
    {
        Tiled tiled(job.kernel, threads_.pool, threads_.count, top_lanes_);
        outcomes_[top] = pass(job, split_.top(), lanes_[kTopLane], tiled, left_of(job.quota));
        top_lanes_ = tiled.widest();
    }
    return std::ranges::any_of(outcomes_, halted) || spent() ||
           std::ranges::none_of(outcomes_, fell_short);
}

void Shelves::eliminate(const Job &job, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "fronts");
    while (!run(job))
    {
        announce(timing.stream, grow());
    }
}

Room Shelves::grow()
{
    for (std::size_t shelf = 0; shelf < outcomes_.size(); ++shelf)
    {
        const Outcome &outcome = outcomes_[shelf];
        if (fell_short(outcome))
        {
            budgets_[shelf].grow(outcome.need);
        }
    }
    reserve();
    return reserved();
}

Room Shelves::reserved() const noexcept
{
    Room room{};
    for (std::size_t shelf = 0; shelf < budgets_.size(); ++shelf)
    {
        const Room &budget = budgets_[shelf].room();
        room.values += budget.values;
        room.rows += budget.rows;
        room.front = (std::max)(room.front, budget.front);
        Offset &kept = in_place(to_index(shelf)) ? room.stack : room.held;
        kept += held_[shelf].capacity();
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

symbolic::Load Shelves::growth() const noexcept
{
    symbolic::Load growth;
    for (const Outcome &outcome : outcomes_)
    {
        growth.add(outcome.growth);
    }
    return growth;
}

bool Shelves::spent() const noexcept
{
    return std::ranges::any_of(outcomes_, spent_in);
}

bool Shelves::interrupted() const noexcept
{
    return std::ranges::any_of(outcomes_, halted);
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
        shelves.outcomes_[task] = shelves.pass(job, shelf, lane, job.kernel, job.quota);
    }
    catch (...)
    {
        fault.keep(task);
    }
}

Outcome Shelves::pass(const Job &job, Index shelf, Lane &lane, Kernel &kernel, numeric::Quota quota)
{
    const numeric::Plan plan{.tree = job.tree,
                             .children = job.children,
                             .entries = job.entries,
                             .split = split_,
                             .deadline = job.deadline,
                             .quota = quota};
    const std::size_t at = to_size(shelf);
    const numeric::Tools tools{.kernel = kernel,
                               .pivoting = *lane.pivoting,
                               .store = store_,
                               .stack = in_place(shelf) ? held_[at] : lane.stack,
                               .held = held_,
                               .scratch = lane.scratch};
    return numeric::Pass(plan, job.input, tools, shelf).run(budgets_[at].room());
}

numeric::Quota Shelves::left_of(const numeric::Quota &quota) const noexcept
{
    const Offset used = growth().total(quota.sides);
    return {.growth = symbolic::saturated_difference(quota.growth, used), .sides = quota.sides};
}

Shelves::Lane &Shelves::lane_of(std::size_t task, std::size_t worker) noexcept
{
    return lanes_[dedicated_ ? task : worker];
}

bool Shelves::unfinished() const noexcept
{
    const auto tasks = std::span(outcomes_).first(to_size(split_.tasks()));
    return std::ranges::any_of(tasks, fell_short) || std::ranges::any_of(tasks, refused);
}

bool Shelves::task(Index shelf) const noexcept
{
    return shelf < split_.tasks();
}

bool Shelves::in_place(Index shelf) const noexcept
{
    return task(shelf) && layout_.in_place(budgets_[to_size(shelf)].room());
}

void Shelves::reserve()
{
    ready_ = false;
    std::vector<Room> rooms;
    for (const numeric::Budget &budget : budgets_)
    {
        rooms.push_back(budget.room());
    }
    const std::size_t tasks = to_size(split_.tasks());
    const Offset top = rooms[to_size(split_.top())].stack;
    layout_ = layout_of(std::span(rooms).first(tasks), top, lanes_.size());
    std::vector<numeric::Shelf> shelves;
    for (std::size_t shelf = 0; shelf < rooms.size(); ++shelf)
    {
        const Room &room = rooms[shelf];
        shelves.push_back({.room = room, .base = bases_[shelf]});
        held_[shelf].reserve(task(to_index(shelf)) ? layout_.kept(room) : room.held);
    }
    store_.reserve(shelves, size_, nodes_);
    for (std::size_t lane = 0; lane < lanes_.size(); ++lane)
    {
        lanes_[lane].stack.reserve(layout_.lane(lane));
        lanes_[lane].scratch.reserve(front(), size_);
        lanes_[lane].pivoting->prepare(front());
    }
    ready_ = true;
}

}
