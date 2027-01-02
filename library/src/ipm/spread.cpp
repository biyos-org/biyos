#include "ipm/spread.hpp"

#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "ipm/block/block.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/layout.hpp"
#include "ipm/outcome.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

namespace biyos::ipm
{

namespace
{

struct Pair
{
    Index lower = kNone;
    Index upper = kNone;
};

std::vector<Index> slacks_of(const Subset &outer, const Subset &wide)
{
    std::vector<Index> slacks;
    slacks.reserve(outer.members.size());
    for (const Index i : outer.members)
    {
        slacks.push_back(wide.slots[to_size(i)]);
    }
    return slacks;
}

std::vector<Pair> pairs_of(const Selection &selection, std::size_t columns)
{
    std::vector<Pair> pairs(columns);
    for (std::size_t k = 0; k < selection.columns.size(); ++k)
    {
        Pair &pair = pairs[to_size(selection.columns[k])];
        (selection.signs[k] > 0.0 ? pair.lower : pair.upper) = to_index(k);
    }
    return pairs;
}

std::vector<Index> duals_of(const Selection &outer,
                            const std::vector<Pair> &wide,
                            std::span<const Index> slacks,
                            Index variables)
{
    std::vector<Index> duals;
    duals.reserve(outer.columns.size());
    for (std::size_t k = 0; k < outer.columns.size(); ++k)
    {
        const Index column = outer.columns[k];
        const Index moved =
            column < variables ? column : variables + slacks[to_size(column - variables)];
        const Pair &pair = wide[to_size(moved)];
        duals.push_back(outer.signs[k] > 0.0 ? pair.lower : pair.upper);
    }
    return duals;
}

}

Spread::Spread(const Form &outer, const Form &wide, Exit *referee)
    : slacks_(slacks_of(outer.layout().rows, wide.layout().rows)),
      narrow_(outer.counts(), Blocks(outer).size()), referee_(referee)
{
    const Counts counts = wide.counts();
    const Blocks narrow_blocks(outer);
    const Blocks wide_blocks(wide);
    const std::vector<Pair> pairs =
        pairs_of(wide_blocks.block(0).selection(), to_size(counts.variables + counts.slacks));
    duals_ = duals_of(narrow_blocks.block(0).selection(), pairs, slacks_, counts.variables);
}

Ruling Spread::judge(const Iterate &iterate)
{
    return referee_->judge(narrowed(iterate));
}

Claim Spread::appraise(const Outcome &outcome)
{
    return referee_->appraise({.iterate = narrowed(outcome.iterate),
                               .report = outcome.report,
                               .iterations = outcome.iterations,
                               .misses = outcome.misses,
                               .share = outcome.share});
}

bool Spread::refutes(const Iterate &point)
{
    return referee_->refutes(narrowed(point));
}

std::optional<Real> Spread::share(const Iterate &point)
{
    return referee_->share(narrowed(point));
}

const Iterate &Spread::narrowed(const Iterate &iterate) noexcept
{
    std::ranges::copy(iterate.x, narrow_.x.begin());
    std::ranges::copy(iterate.lambda, narrow_.lambda.begin());
    gather<Index>(slacks_, iterate.s, narrow_.s);
    gather<Index>(duals_, iterate.w, narrow_.w);
    return narrow_;
}

}
