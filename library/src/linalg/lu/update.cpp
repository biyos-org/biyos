#include "linalg/lu/update.hpp"

#include "core/numeric/finite.hpp"
#include "core/numeric/larger.hpp"
#include "core/numeric/zero.hpp"
#include "core/options/options.hpp"
#include "core/text/text.hpp"
#include "linalg/sparse/partner.hpp"
#include "linalg/vector/norm.hpp"

#include <cmath>
#include <limits>
#include <string>

namespace biyos::linalg::lu
{

namespace
{

constexpr Real kLargestStore = static_cast<Real>((std::numeric_limits<Index>::max)());

struct Fill
{
    Offset entries = 0;
    Real growth = 0.0;
};

void check_rows(std::span<const Index> rows, Index size, Marks &marks)
{
    next(marks);
    for (const Index i : rows)
    {
        if (i < 0 || i >= size)
        {
            refuse("column", "row " + text_of(i) + " is out of range");
        }
        if (repeated(marks, i))
        {
            refuse("column", repeat_text(i));
        }
    }
}

void scatter_row(const Upper &upper, Index step, std::span<Real> work) noexcept
{
    const std::span<const Link> links = upper.rows.at<Link>(step);
    const std::span<const Real> values = upper.rows.at<Real>(step);
    for (std::size_t k = 0; k < links.size(); ++k)
    {
        work[to_size(links[k].index)] = values[k];
    }
}

Real eliminate_row(Product product,
                   std::span<const Real> norms,
                   Index step,
                   Scratch &scratch,
                   Spare &spare) noexcept
{
    Real growth = 0.0;
    const Upper &upper = product.upper;
    const std::span<Real> work = spare.work;
    scatter_row(upper, step, work);
    absolute(work, scratch);
    spare.steps.clear();
    spare.multipliers.clear();
    for (std::size_t r = to_size(upper.ranks[to_size(step)]) + 1; r < upper.order.size(); ++r)
    {
        const Index k = upper.order[r];
        const Index position = product.factors.positions[to_size(k)];
        const std::size_t at = to_size(position);
        const Real value = cleaned(work, scratch, position);
        growth = larger(growth, scratch.magnitudes[at] / norms[at]);
        work[at] = 0.0;
        if (is_zero(value))
        {
            continue;
        }
        const Real multiplier = value / upper.diagonal[to_size(k)];
        spare.steps.push_back(k);
        spare.multipliers.push_back(multiplier);
        spread(upper, k, multiplier, work, scratch);
    }
    return growth;
}

bool kept(std::span<const Real> spike, std::size_t k, Index step) noexcept
{
    return k != to_size(step) && !is_zero(spike[k]);
}

Fill fill_of(std::span<const Real> spike,
             std::span<const Real> gains,
             Real norm,
             Index step) noexcept
{
    Fill fill;
    for (std::size_t k = 0; k < spike.size(); ++k)
    {
        fill.entries += kept(spike, k, step) ? 1 : 0;
        fill.growth = larger(fill.growth, gains[k] * (std::abs(spike[k]) / norm));
    }
    return fill;
}

void load_gains(std::vector<Real> &gains, const Factors &factors, Index size)
{
    gains.assign(to_size(size), 1.0);
    for (Index k = 0; k < to_index(factors.pivots.size()); ++k)
    {
        gains[to_size(k)] = larger(1.0, infinity_norm(values_of(factors.lower, k)));
    }
}

void raise_gains(std::span<Real> gains, Index step, const Spare &spare) noexcept
{
    const Real gain = gains[to_size(step)];
    for (std::size_t k = 0; k < spare.steps.size(); ++k)
    {
        gains[to_size(spare.steps[k])] += gain * std::abs(spare.multipliers[k]);
    }
}

void insert_spike(Updates &updates, Index step, Index position, std::span<const Real> spike)
{
    Upper &upper = updates.upper;
    for (std::size_t k = 0; k < spike.size(); ++k)
    {
        if (kept(spike, k, step))
        {
            insert(upper, to_index(k), position, spike[k]);
        }
    }
}

}

Offset store_of(const Factors &factors, Real store)
{
    const Offset entries = to_offset(factors.lower.indices.size() + factors.upper.indices.size() +
                                     factors.pivots.size());
    const Real wanted = std::ceil(store * static_cast<Real>(entries));
    if (!(wanted <= kLargestStore))
    {
        refuse("store", text_of(wanted) + " entries exceed the largest index");
    }
    return static_cast<Offset>(wanted);
}

void load(Updates &updates, Spare &spare, const Factors &factors, Index size, Offset store)
{
    load(updates.upper, factors, size, store);
    load_gains(updates.gains, factors, size);
    updates.norms = factors.norms;
    reset(updates.etas, to_index(to_size(store)));
    updates.room = store;
    spare.work.assign(to_size(size), 0.0);
    spare.steps.clear();
    spare.steps.reserve(to_size(size));
    spare.multipliers.clear();
    spare.multipliers.reserve(to_size(size));
    reset(spare.marks, size);
}

void check_change(const Change &change, Index size, Spare &spare)
{
    if (change.position < 0 || change.position >= size)
    {
        refuse("position", text_of(change.position) + " is out of range");
    }
    const Column &column = change.column;
    if (column.rows.size() != column.values.size())
    {
        const std::string values = text_of(column.values.size()) + " values";
        refuse("column", values + " for " + text_of(column.rows.size()) + " rows");
    }
    if (!all_finite(column.values))
    {
        refuse("column", "entry " + text_of(first_nonfinite(column.values)) + " is not finite");
    }
    if (!std::isfinite(change.pivot))
    {
        refuse("pivot", text_of(change.pivot) + " is not finite");
    }
    check_rows(column.rows, size, spare.marks);
}

Candidate candidate_of(Product product,
                       const Updates &updates,
                       Scratch &scratch,
                       Spare &spare,
                       const Change &change)
{
    const Column &column = change.column;
    for (std::size_t k = 0; k < column.rows.size(); ++k)
    {
        spare.work[to_size(column.rows[k])] = column.values[k];
    }
    forward(product, scratch, spare.work);
    const Index step = product.upper.steps[to_size(change.position)];
    const Real reduced = eliminate_row(product, updates.norms, step, scratch, spare);
    const Offset multipliers = to_offset(spare.steps.size());
    const std::span<const Real> spike = scratch.values;
    const Real norm = infinity_norm(column.values);
    const Fill fill = fill_of(spike, updates.gains, norm, step);
    const Sum diagonal = sum_of(spare.steps, spare.multipliers, spike[to_size(step)], spike);
    const Real eliminated = larger(reduced, diagonal.magnitude / norm);
    return Candidate{.step = step,
                     .diagonal = diagonal.value,
                     .norm = norm,
                     .growth = larger(fill.growth, updates.gains[to_size(step)] * eliminated),
                     .entries = 1 + multipliers + fill.entries};
}

Update judge(const Tolerances &tolerances,
             const Updates &updates,
             const Candidate &candidate,
             const Change &change) noexcept
{
    const Real small = tolerances.threshold<Option::PivotThresholdSmall>();
    const Real floor = Tolerances::pivot_floor(small, candidate.norm);
    const Real pivot = candidate.diagonal / updates.upper.diagonal[to_size(candidate.step)];
    const bool pivotal = std::abs(candidate.diagonal) > floor;
    const bool stable =
        Tolerances::agree(pivot, change.pivot) && Tolerances::refinable(candidate.growth);
    if (!pivotal || !stable)
    {
        return Update::Unstable;
    }
    return candidate.entries > updates.room ? Update::Stale : Update::Done;
}

void apply(Updates &updates,
           const Candidate &candidate,
           Index position,
           std::span<const Real> spike,
           const Spare &spare)
{
    Upper &upper = updates.upper;
    const Index step = candidate.step;
    detach_column(upper, position);
    detach_row(upper, step);
    const Offset added = candidate.entries - 1 - to_offset(spare.steps.size());
    reserve_column(upper, position, to_index(to_size(added)));
    insert_spike(updates, step, position, spike);
    upper.diagonal[to_size(step)] = candidate.diagonal;
    move_last(upper, step);
    push(updates.etas, step, spare.steps, spare.multipliers);
    raise_gains(updates.gains, step, spare);
    updates.norms[to_size(position)] = candidate.norm;
    updates.room -= candidate.entries;
}

Counts counts_of(Product product, Offset touched) noexcept
{
    return Counts{.lower = to_offset(product.factors.lower.indices.size()),
                  .etas = entries_of(product.etas),
                  .upper = product.upper.entries + to_offset(product.upper.diagonal.size()),
                  .touched = touched};
}

}
