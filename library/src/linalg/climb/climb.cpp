#include "linalg/climb/climb.hpp"

#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/timing/timer.hpp"
#include "linalg/climb/check.hpp"
#include "linalg/climb/ladder.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/numeric/notices.hpp"
#include "linalg/numeric/solve/substitution.hpp"
#include "linalg/numeric/store.hpp"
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
    costs_ = tree.costs;
    ladder_.prepare(symbolic::cost_of(tree.nodes, costs_));
    planned_ = symbolic::solving_of(tree.nodes, costs_);
    check_.prepare(pattern.size(), seed);
    residue_.prepare(pattern.size(), pattern.entries());
}

void Climb::run(const Attempt &attempt)
{
    settle();
    const bool closed = !Ladder::first(attempt.job.input.settings.u);
    const Offset quota = closed ? kLargestOffset : ladder_.price();
    const bool kept = (closed || !ladder_.dear()) && strict(attempt, quota);
    if (!kept && !rise(attempt))
    {
        strict(attempt, kLargestOffset);
    }
    if (attempt.shelves.tally().claim != Report::Claim::None)
    {
        solving_ = solving_of(attempt.shelves.store());
    }
}

void Climb::settle()
{
    const Offset solves = saturated_product(solving_, passes_);
    ladder_.serve(solves, saturated_product(planned_, sides_));
    solving_ = 0;
    sides_ = 0;
    passes_ = 0;
    corrections_ = 0;
}

bool Climb::strict(const Attempt &attempt, Offset quota)
{
    const Shelves &shelves = attempt.shelves;
    attempt.job.quota = quota;
    attempt.job.input.settings.weak.reset();
    attempt.shelves.eliminate(attempt.job, attempt.timing);
    if (shelves.interrupted())
    {
        return true;
    }
    ladder_.weigh(shelves.opened());
    if (!shelves.spent())
    {
        return true;
    }
    announce(attempt.timing.stream,
             numeric::Overrun{.quota = quota, .opened = shelves.opened()},
             EventLevel::Debug);
    return false;
}

bool Climb::rise(const Attempt &attempt)
{
    const Shelves &shelves = attempt.shelves;
    const Real u = attempt.job.input.settings.u;
    std::optional<Real> &weak = attempt.job.input.settings.weak;
    attempt.job.quota = kLargestOffset;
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
        const Offset checked = saturated_product(solving_of(shelves.store()), verdict.solves);
        work = saturated_sum(work, saturated_sum(shelves.opened(), checked));
        if (verdict.drift && *verdict.drift <= Ladder::kLimit)
        {
            corrections_ = Ladder::corrections(*verdict.drift);
            if (corrections_ > 0)
            {
                residue_.hold(attempt.job.input.values);
            }
            ladder_.climbed(work, true);
            return true;
        }
        announce(attempt.timing.stream,
                 numeric::Refusal{.weak = *weak, .pivots = pivots, .drift = verdict.drift},
                 EventLevel::Debug);
        weak = ladder_.next(*weak, verdict.drift, u);
    }
    ladder_.climbed(work, false);
    return false;
}

void Climb::solve(const Pattern &pattern,
                  Tile<Real> block,
                  Target target,
                  numeric::Substitution &substitution,
                  const Timing &timing)
{
    const Index corrections = target == Target::Other ? corrections_ : 0;
    sides_ += block.columns();
    passes_ += block.columns() * (1 + corrections);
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

Offset Climb::solving_of(const numeric::Store &store) const noexcept
{
    Offset work = 0;
    for (Index node = 0; node < store.nodes(); ++node)
    {
        const numeric::Panel &panel = store.panel(node);
        work = saturated_sum(work, symbolic::solving_of(panel.front, panel.count, costs_));
    }
    return work;
}

}
