#include "solver/mpcc/measure.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/larger.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/convergence/complements.hpp"
#include "core/stopping/stopping.hpp"
#include "linalg/sparse/columns.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "model/parts/attributes/records.hpp"
#include "solver/mpcc/claim.hpp"
#include "solver/mpcc/lift.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace biyos::solver::mpcc
{

namespace
{

std::vector<Banded> banded_of(const Model &model)
{
    std::vector<Banded> records;
    for (Index k = 0; k < model.n_complements(); ++k)
    {
        records.push_back({.record = model.complement(k),
                           .own = band_of(model.tolerance_of(Family::Complement, k))});
    }
    return records;
}

std::size_t functions_of(const Model &model)
{
    return model.n_complements() == 0 ? 0 : to_size(model.n_functions());
}

std::size_t slots_of(const Lift &lift)
{
    const std::size_t columns = lift.links.empty() ? 0 : to_size(lift.prefix.variables);
    return lift.rows.size() + columns;
}

std::vector<Index> unfixed_of(const Model &model)
{
    std::vector<Index> columns;
    if (model.n_complements() == 0)
    {
        return columns;
    }
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        const Variable &variable = model.variable(j);
        if (!pinned(variable.lower, variable.upper))
        {
            columns.push_back(j);
        }
    }
    return columns;
}

stopping::Couple couple_of(const Banded &banded, std::span<const Real> values)
{
    const Complement &record = banded.record;
    return {.a = values[to_size(record.function)],
            .b = values[to_size(record.multiplier)],
            .lower = record.lower,
            .upper = record.upper,
            .own = banded.own};
}

std::optional<Index> variable_of(const Holder &holder) noexcept
{
    switch (holder.carrier)
    {
    case Carrier::Row:
        return std::nullopt;
    case Carrier::Variable:
        return holder.index;
    }
    return std::nullopt;
}

Real rest_of(const Holder &holder, std::span<Real> residual) noexcept
{
    const std::optional<Index> j = variable_of(holder);
    return j ? std::exchange(residual[to_size(*j)], 0.0) : 0.0;
}

Real dual_of(const Holder &holder, std::span<const Real> rows, std::span<Real> residual) noexcept
{
    switch (holder.carrier)
    {
    case Carrier::Row:
        return rows[to_size(holder.index)];
    case Carrier::Variable:
        return rest_of(holder, residual);
    }
    return 0.0;
}

}

Measure::Measure(const Model &model, Evaluation &evaluation, const Lookup &lookup, const Lift &lift)
    : evaluation_(evaluation), lookup_(lookup), tolerances_(lookup), prefix_(lift.prefix),
      records_(banded_of(model)), links_(lift.links), unfixed_(unfixed_of(model)),
      weights_(lift.rows.size()), moves_(slots_of(lift)), values_(functions_of(model)),
      cases_(records_.size()), entries_(2 * records_.size()), sides_(2 * links_.size()),
      multipliers_(2 * links_.size()), corners_(links_.size())
{
}

void Measure::place(std::span<const Real> x)
{
    if (records_.empty())
    {
        return;
    }
    std::ranges::fill(moves_, 0.0);
    released_ = false;
    const std::span<const Real> inputs = x.first(to_size(prefix_.variables));
    evaluation_.values(lookup_, inputs, values_, evaluation::Outputs::Unchecked);
    for (std::size_t k = 0; k < records_.size(); ++k)
    {
        const stopping::Couple couple = couple_of(records_[k], values_);
        cases_[k] = stopping::case_of(couple, tolerances_);
        const stopping::Sides sides = stopping::sides_of(couple, cases_[k]);
        entries_[2 * k] = sides.a;
        entries_[2 * k + 1] = sides.b;
    }
}

void Measure::take_from(std::span<Real> residual,
                        std::span<const Real> rows,
                        const Jacobian &jacobian) noexcept
{
    weigh(jacobian);
    for (std::size_t side = 0; side < sides_.size(); ++side)
    {
        const Holder holder = holder_of(side);
        multipliers_[side] = dual_of(holder, rows, residual) - moves_[slot_of(holder)];
    }
    shift(residual, jacobian);
    for (std::size_t i = 0; i < links_.size(); ++i)
    {
        const Link &link = links_[i];
        const std::size_t record = to_size(link.record);
        sides_[2 * i] = entries_[2 * record];
        sides_[2 * i + 1] = entries_[2 * record + 1];
        if (pinned(sides_[2 * i].lower, sides_[2 * i].upper))
        {
            multipliers_[2 * i] += rest_of(link.a, residual);
        }
        const stopping::Duals duals{.a = multipliers_[2 * i], .b = multipliers_[2 * i + 1]};
        corners_[i] = corners_of(records_[record].record, cases_[record], weighed(link, duals));
    }
}

void Measure::weigh(const Jacobian &jacobian) noexcept
{
    std::ranges::fill(weights_, 0.0);
    const std::span<const Offset> starts = jacobian.pattern.starts();
    const std::span<const Index> rows = jacobian.pattern.rows();
    for (const Index j : unfixed_)
    {
        for (Offset p = starts[to_size(j)]; p < starts[to_size(j) + 1]; ++p)
        {
            const Index lifted = rows[to_size(p)] - prefix_.rows;
            if (lifted >= 0)
            {
                Real &weight = weights_[to_size(lifted)];
                weight = larger(weight, std::abs(jacobian.values[to_size(p)]));
            }
        }
    }
}

bool Measure::release(Real threshold) noexcept
{
    bool released = false;
    for (std::size_t side = 0; side < sides_.size(); ++side)
    {
        const stopping::Entry &entry = sides_[side];
        const Real multiplier = multipliers_[side];
        if (!stopping::binds(entry, multiplier) &&
            stopping::product_of(entry, multiplier) > threshold)
        {
            moves_[slot_of(holder_of(side))] = multiplier;
            released = true;
        }
    }
    released_ = released_ || released;
    return released;
}

void Measure::shift(std::span<Real> residual, const Jacobian &jacobian) const noexcept
{
    if (!released_)
    {
        return;
    }
    const std::span<const Offset> starts = jacobian.pattern.starts();
    const std::span<const Index> rows = jacobian.pattern.rows();
    for (const Index j : unfixed_)
    {
        residual[to_size(j)] += moves_[slot_of(Holder{.carrier = Carrier::Variable, .index = j})];
        for (Offset p = starts[to_size(j)]; p < starts[to_size(j) + 1]; ++p)
        {
            const Index lifted = rows[to_size(p)] - prefix_.rows;
            if (lifted >= 0)
            {
                residual[to_size(j)] += moves_[to_size(lifted)] * jacobian.values[to_size(p)];
            }
        }
    }
}

void Measure::hand_over(std::span<const stopping::Entry> bounds,
                        std::span<Real> multipliers) const noexcept
{
    for (const Link &link : links_)
    {
        if (const std::optional<Index> j = variable_of(link.a))
        {
            const Complement &record = records_[to_size(link.record)].record;
            const stopping::Entry &bound = bounds[to_size(*j)];
            Real &multiplier = multipliers[to_size(*j)];
            const bool lower = multiplier > 0.0 && identical(bound.lower, record.lower);
            const bool upper = multiplier < 0.0 && identical(bound.upper, record.upper);
            if (lower || upper)
            {
                multiplier = 0.0;
            }
        }
    }
}

Real Measure::weight_of(const Holder &holder) const noexcept
{
    switch (holder.carrier)
    {
    case Carrier::Row:
        return row_weight(holder.index);
    case Carrier::Variable:
        return 1.0;
    }
    return 0.0;
}

Real Measure::row_weight(Index row) const noexcept
{
    return weights_[slot_of(row)];
}

std::size_t Measure::slot_of(Index row) const noexcept
{
    return to_size(row - prefix_.rows);
}

std::size_t Measure::slot_of(const Holder &holder) const noexcept
{
    switch (holder.carrier)
    {
    case Carrier::Row:
        return slot_of(holder.index);
    case Carrier::Variable:
        return weights_.size() + to_size(holder.index);
    }
    return 0;
}

Holder Measure::holder_of(std::size_t side) const noexcept
{
    const Link &link = links_[side / 2];
    return side % 2 == 0 ? link.a : Holder{.carrier = Carrier::Row, .index = link.b};
}

stopping::Duals Measure::weighed(const Link &link, stopping::Duals duals) const noexcept
{
    return {.a = duals.a * weight_of(link.a), .b = duals.b * row_weight(link.b)};
}

Prefix Measure::prefix() const noexcept
{
    return prefix_;
}

std::span<const stopping::Entry> Measure::entries() const noexcept
{
    return entries_;
}

std::span<const stopping::Entry> Measure::sides() const noexcept
{
    return sides_;
}

std::span<const Real> Measure::multipliers() const noexcept
{
    return multipliers_;
}

std::span<const stopping::Corners> Measure::corners() const noexcept
{
    return corners_;
}

}
