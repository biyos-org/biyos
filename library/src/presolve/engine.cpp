#include "presolve/engine.hpp"

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/text/name.hpp"
#include "core/timing/timer.hpp"
#include "model/model.hpp"
#include "presolve/duals.hpp"
#include "presolve/matrix.hpp"
#include "presolve/notices.hpp"
#include "presolve/reduce/reduce.hpp"
#include "presolve/reduction.hpp"
#include "presolve/statuses.hpp"
#include "presolve/unmet.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <numeric>
#include <optional>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

namespace biyos::presolve
{

namespace
{

struct Pending
{
    Queue queue;
    std::vector<bool> rows;
    std::vector<bool> columns;
};

constexpr std::array kStages{
    Stage{.brick = "free", .option = Option::PresolveFree, .pass = Pass::Closure},
    Stage{.brick = "fixed", .option = Option::PresolveFixed, .pass = Pass::Closure},
    Stage{.brick = "empty", .option = Option::PresolveEmpty, .pass = Pass::Closure},
    Stage{.brick = "singleton", .option = Option::PresolveSingle, .pass = Pass::Closure},
    Stage{.brick = "duplicate", .option = Option::PresolveDuplicate, .pass = Pass::Final},
};

Queue reserved(std::size_t rows, std::size_t columns)
{
    Queue queue;
    queue.rows.reserve(rows);
    queue.columns.reserve(columns);
    return queue;
}

Queue changes_of(const Matrix &matrix)
{
    return reserved(to_size(matrix.n_entries()), 0);
}

std::vector<Index> every(Index size)
{
    std::vector<Index> indices(to_size(size));
    std::iota(indices.begin(), indices.end(), 0);
    return indices;
}

Pending seeded(const Matrix &matrix)
{
    return {.queue = {.rows = every(matrix.n_rows()), .columns = every(matrix.n_columns())},
            .rows = std::vector<bool>(to_size(matrix.n_rows()), true),
            .columns = std::vector<bool>(to_size(matrix.n_columns()), true)};
}

void enqueue(std::vector<Index> &queue, std::vector<bool> &queued, std::span<const Index> added)
{
    for (const Index index : added)
    {
        if (!queued[to_size(index)])
        {
            queued[to_size(index)] = true;
            queue.push_back(index);
        }
    }
}

void take(Pending &pending, Queue &batch) noexcept
{
    std::swap(pending.queue, batch);
    pending.queue.rows.clear();
    pending.queue.columns.clear();
    for (const Index row : batch.rows)
    {
        pending.rows[to_size(row)] = false;
    }
    for (const Index column : batch.columns)
    {
        pending.columns[to_size(column)] = false;
    }
    std::ranges::sort(batch.rows);
    std::ranges::sort(batch.columns);
}

void spread(const Queue &changes, std::span<Pending> pending, std::size_t fired)
{
    for (std::size_t k = 0; k < pending.size(); ++k)
    {
        if (k != fired)
        {
            enqueue(pending[k].queue.rows, pending[k].rows, changes.rows);
            enqueue(pending[k].queue.columns, pending[k].columns, changes.columns);
        }
    }
}

bool idle(const Pending &pending) noexcept
{
    return pending.queue.rows.empty() && pending.queue.columns.empty();
}

std::vector<Index> kept_rows(const Matrix &matrix)
{
    std::vector<Index> kept;
    kept.reserve(to_size(matrix.n_rows()));
    for (Index i = 0; i < matrix.n_rows(); ++i)
    {
        if (matrix.row(i).kept)
        {
            kept.push_back(i);
        }
    }
    return kept;
}

}

Engine::Engine(const Registry &registry, const Lookup &lookup) : Engine(registry, lookup, kStages)
{
}

Engine::Engine(const Registry &registry, const Lookup &lookup, std::span<const Stage> stages)
    : tolerances_(lookup)
{
    if (!lookup.get_bool(Option::Presolve))
    {
        return;
    }
    for (const Stage &stage : stages)
    {
        if (lookup.get_bool(stage.option))
        {
            list_.push_back({.name = stage.brick,
                             .pass = stage.pass,
                             .brick = registry.make<Presolver>(stage.brick.text(), lookup)});
        }
    }
}

Reduction Engine::reduce(const Model &model, Timing timing)
{
    Reduction reduction{.matrix = Matrix(model), .steps = {}, .conflict = std::nullopt};
    if (model.n_cones() > 0)
    {
        return reduction;
    }
    const Matrix &matrix = reduction.matrix;
    reduction.steps.reserve(to_size(matrix.n_rows()) + to_size(matrix.n_columns()));
    std::vector<Tally> tallies = blank_tallies();
    settle(reduction, tallies, timing);
    if (!reduction.conflict)
    {
        sweep(reduction, tallies, timing);
    }
    if (!reduction.conflict)
    {
        reduction.conflict = unmet(matrix, tolerances_);
    }
    if (!reduction.conflict)
    {
        summarize(timing.stream, tallies);
    }
    return reduction;
}

void Engine::undo(const Reduction &reduction, Box box, Multipliers multipliers) const noexcept
{
    for (const Step &step : std::views::reverse(reduction.steps))
    {
        list_[step.slot].brick->undo(reduction.matrix, step, box, multipliers);
    }
}

void Engine::undo(const Reduction &reduction, Box box, Vertex vertex) const noexcept
{
    for (const Step &step : std::views::reverse(reduction.steps))
    {
        list_[step.slot].brick->undo(reduction.matrix, step, box, vertex);
    }
}

void Engine::forward(const Reduction &reduction, Multipliers multipliers) const noexcept
{
    for (const Step &step : reduction.steps)
    {
        list_[step.slot].brick->forward(reduction.matrix, step, multipliers);
    }
}

void Engine::forward(const Reduction &reduction, Statuses statuses) const noexcept
{
    for (const Step &step : reduction.steps)
    {
        list_[step.slot].brick->forward(reduction.matrix, step, statuses);
    }
}

std::vector<std::size_t> Engine::slots_of(Pass pass) const
{
    std::vector<std::size_t> slots;
    for (std::size_t slot = 0; slot < list_.size(); ++slot)
    {
        if (list_[slot].pass == pass)
        {
            slots.push_back(slot);
        }
    }
    return slots;
}

std::vector<Tally> Engine::blank_tallies() const
{
    std::vector<Tally> tallies;
    tallies.reserve(list_.size());
    for (const Member &member : list_)
    {
        tallies.push_back({.brick = member.name,
                           .removed = 0,
                           .tightened = 0,
                           .pinned = 0,
                           .booked = 0,
                           .batches = 0});
    }
    return tallies;
}

void Engine::settle(Reduction &reduction, std::span<Tally> tallies, Timing timing)
{
    const Matrix &matrix = reduction.matrix;
    const std::vector<std::size_t> slots = slots_of(Pass::Closure);
    std::vector<Pending> pending;
    pending.reserve(slots.size());
    for (std::size_t k = 0; k < slots.size(); ++k)
    {
        pending.push_back(seeded(matrix));
    }
    Queue batch = reserved(to_size(matrix.n_rows()), to_size(matrix.n_columns()));
    Queue changes = changes_of(matrix);
    bool moved = true;
    while (moved)
    {
        moved = false;
        for (std::size_t k = 0; k < slots.size(); ++k)
        {
            if (idle(pending[k]))
            {
                continue;
            }
            take(pending[k], batch);
            run(slots[k], batch, reduction, changes, tallies, timing);
            if (reduction.conflict)
            {
                return;
            }
            spread(changes, pending, k);
            moved = true;
        }
    }
}

void Engine::sweep(Reduction &reduction, std::span<Tally> tallies, Timing timing)
{
    const Matrix &matrix = reduction.matrix;
    Queue changes = changes_of(matrix);
    for (const std::size_t slot : slots_of(Pass::Final))
    {
        const Queue batch{.rows = kept_rows(matrix), .columns = {}};
        run(slot, batch, reduction, changes, tallies, timing);
        if (reduction.conflict)
        {
            return;
        }
    }
}

void Engine::run(std::size_t slot,
                 const Queue &batch,
                 Reduction &reduction,
                 Queue &changes,
                 std::span<Tally> tallies,
                 Timing timing)
{
    const std::size_t first = reduction.steps.size();
    const Matrix &matrix = reduction.matrix;
    const Index removed = matrix.n_removed();
    const Index tightened = matrix.n_tightened();
    const Index pinned = matrix.n_pinned();
    const Index booked = matrix.n_booked();
    {
        const Timer timer(timing.stream, timing.tree, kModule, list_[slot].name);
        list_[slot].brick->reduce(batch, reduction, changes);
    }
    Tally &tally = tallies[slot];
    tally.removed += matrix.n_removed() - removed;
    tally.tightened += matrix.n_tightened() - tightened;
    tally.pinned += matrix.n_pinned() - pinned;
    tally.booked += matrix.n_booked() - booked;
    ++tally.batches;
    for (std::size_t k = first; k < reduction.steps.size(); ++k)
    {
        reduction.steps[k].slot = slot;
    }
}

}
