#include "solver/mpcc/measure.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/convergence/complements.hpp"
#include "core/stopping/stopping.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "model/parts/attributes/records.hpp"
#include "solver/mpcc/claim.hpp"
#include "solver/mpcc/lift.hpp"

#include <cstddef>
#include <span>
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

stopping::Couple couple_of(const Banded &banded, std::span<const Real> values)
{
    const Complement &record = banded.record;
    return {.a = values[to_size(record.function)],
            .b = values[to_size(record.multiplier)],
            .lower = record.lower,
            .upper = record.upper,
            .own = banded.own};
}

}

Measure::Measure(const Model &model, Evaluation &evaluation, const Lookup &lookup, const Lift &lift)
    : evaluation_(evaluation), lookup_(lookup), tolerances_(lookup), prefix_(lift.prefix),
      records_(banded_of(model)), links_(lift.links), values_(functions_of(model)),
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

void Measure::take(std::span<const Real> rows) noexcept
{
    for (std::size_t i = 0; i < links_.size(); ++i)
    {
        const Link &link = links_[i];
        const std::size_t record = to_size(link.record);
        const stopping::Duals duals{.a = rows[to_size(link.a)], .b = rows[to_size(link.b)]};
        sides_[2 * i] = entries_[2 * record];
        sides_[2 * i + 1] = entries_[2 * record + 1];
        multipliers_[2 * i] = duals.a;
        multipliers_[2 * i + 1] = duals.b;
        corners_[i] = corners_of(records_[record].record, cases_[record], duals);
    }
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
