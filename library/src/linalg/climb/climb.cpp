#include "linalg/climb/climb.hpp"

#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/climb/check.hpp"
#include "linalg/climb/ladder.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/numeric/notices.hpp"
#include "linalg/numeric/solve/substitution.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/merge.hpp"
#include "linalg/symbolic/utils/saturated.hpp"
#include "linalg/vector/axpy.hpp"

#include <optional>

namespace biyos::linalg
{

using symbolic::saturated_product;
using symbolic::saturated_sum;

void Climb::prepare(const Pattern &pattern, const symbolic::Tree &tree, int seed)
{
    planned_ = symbolic::load_of(tree.nodes, tree.costs);
    memory_.ladder.prepare(planned_);
    check_.prepare(pattern.size(), seed);
    residue_.prepare(pattern.size(), pattern.entries());
}

void Climb::run(const Attempt &attempt)
{
    settle();
    const bool closed = !Ladder::first(attempt.job.input.settings.u);
    const numeric::Quota quota = closed ? numeric::Quota{} : memory_.ladder.quota();
    const bool kept = (closed || !memory_.ladder.dear()) && strict(attempt, quota);
    if (!kept && !rise(attempt))
    {
        strict(attempt, {});
    }
    const bool made = attempt.shelves.tally().claim != Report::Claim::None;
    memory_.load = made ? std::optional(load_of(attempt.shelves)) : std::nullopt;
}

void Climb::settle()
{
    if (memory_.load)
    {
        memory_.ladder.serve(memory_.sides, saturated_product(memory_.load->side, memory_.passes));
    }
    memory_.sides = 0;
    memory_.passes = 0;
    corrections_ = 0;
}

bool Climb::strict(const Attempt &attempt, const numeric::Quota &quota)
{
    const Shelves &shelves = attempt.shelves;
    attempt.job.quota = quota;
    attempt.job.input.settings.weak.reset();
    attempt.shelves.eliminate(attempt.job, attempt.timing);
    if (shelves.interrupted())
    {
        return true;
    }
    memory_.ladder.weigh(load_of(shelves));
    if (!shelves.spent())
    {
        return true;
    }
    announce(attempt.timing.stream,
             numeric::Overrun{.quota = quota.growth, .growth = shelves.growth().total(quota.sides)},
             EventLevel::Debug);
    return false;
}

bool Climb::rise(const Attempt &attempt)
{
    const Shelves &shelves = attempt.shelves;
    const Real u = attempt.job.input.settings.u;
    std::optional<Real> &weak = attempt.job.input.settings.weak;
    attempt.job.quota = {};
    weak = Ladder::first(u);
    Offset work = 0;
    while (weak)
    {
        attempt.shelves.eliminate(attempt.job, attempt.timing);
        if (shelves.interrupted())
        {
            return true;
        }
        const Index pivots = shelves.tally().counts.weak;
        const Verdict verdict = check_.of(attempt);
        work = saturated_sum(work, load_of(shelves).total(verdict.solves));
        if (verdict.drift && *verdict.drift <= Ladder::kLimit)
        {
            corrections_ = Ladder::corrections(*verdict.drift);
            if (corrections_ > 0)
            {
                residue_.hold(attempt.job.input.values);
            }
            memory_.ladder.climbed(work, true);
            return true;
        }
        announce(attempt.timing.stream,
                 numeric::Refusal{.weak = *weak, .pivots = pivots, .drift = verdict.drift},
                 EventLevel::Debug);
        weak = memory_.ladder.advance(*weak, verdict.drift, u);
    }
    memory_.ladder.climbed(work, false);
    return false;
}

void Climb::solve(const Pattern &pattern,
                  Tile<Real> block,
                  Target target,
                  numeric::Substitution &substitution,
                  const Timing &timing)
{
    const Index corrections = target == Target::Other ? corrections_ : 0;
    memory_.sides += block.columns();
    memory_.passes += block.columns() * (1 + corrections);
    if (corrections > 0)
    {
        residue_.widen(block.columns());
        residue_.keep(block);
    }
    substitution.run(Part::All, block, timing);
    for (Index pass = 0; pass < corrections; ++pass)
    {
        const Tile<Real> rest = residue_.of(pattern, block);
        substitution.run(Part::All, rest, timing);
        for (Index j = 0; j < block.columns(); ++j)
        {
            axpy(1.0, rest.column(j), block.column(j));
        }
    }
}

void Climb::remember() noexcept
{
    former_ = memory_;
    check_.remember();
}

void Climb::recall() noexcept
{
    memory_ = former_;
    check_.recall();
}

symbolic::Load Climb::load_of(const Shelves &shelves) const noexcept
{
    symbolic::Load load = planned_;
    load.add(shelves.growth());
    return load;
}

}
