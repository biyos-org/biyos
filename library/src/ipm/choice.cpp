#include "ipm/choice.hpp"

#include "core/bricks/registry.hpp"
#include "core/events/event.hpp"
#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/newton/border.hpp"
#include "ipm/newton/entries.hpp"
#include "ipm/newton/scaling.hpp"
#include "ipm/newton/systems.hpp"
#include "linalg/order/order.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/statistics.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace biyos::ipm
{

namespace
{

using linalg::symbolic::Work;
using newton::all_diagonal;
using newton::Entries;

constexpr std::string_view kAuto = "auto";
constexpr std::string_view kAugmented = "augmented";
constexpr std::string_view kNormal = "normal";
constexpr std::string_view kWork = "work";
constexpr Real kSolves = 4.0;
constexpr Real kPerEntry = 4.0;
constexpr Real kPerProduct = 2.0;

struct Choice
{
    std::string_view kkt;
    std::string_view rule;
    Real normal = 0.0;
    Real augmented = 0.0;
};

bool all_scaled(Index primal, const Entries &scaling)
{
    std::vector<bool> covered(to_size(primal), false);
    for (const newton::Entry &entry : scaling)
    {
        covered[to_size(entry.column)] = true;
    }
    return std::ranges::all_of(covered, std::identity());
}

Real operations_of(Real factoring, Real entries) noexcept
{
    return factoring + kSolves * kPerEntry * entries;
}

Real operations_of(const linalg::Pattern &pattern,
                   std::span<const std::int8_t> signs,
                   linalg::Ordering &ordering,
                   Timing timing)
{
    ordering.prepare(pattern.size(), pattern.entries());
    const linalg::Permutation order = ordering.order(pattern, {.signs = signs}, timing);
    const Work work = linalg::symbolic::work_of(pattern, order, {});
    return operations_of(static_cast<Real>(work.flops), static_cast<Real>(work.stored));
}

Choice compared(const Registry &registry,
                const Lookup &lookup,
                const Form &form,
                Entries scaling,
                Timing timing)
{
    const std::unique_ptr<linalg::Ordering> ordering = registry.select<linalg::Ordering>(lookup);
    const newton::AugmentedSystem augmented = newton::augmented_system(form, std::move(scaling));
    newton::Border border;
    const newton::NormalSystem normal = newton::normal_system(form.jacobian_pattern(),
                                                              form.layout().rows.members,
                                                              border,
                                                              newton::threshold_of(lookup));
    const Counts counts = form.counts();
    const std::size_t coupling = augmented.jacobian.size() + augmented.members.size();
    const std::size_t scaled = to_size(counts.variables + counts.slacks) + coupling;
    const Real elimination = operations_of(kPerProduct * static_cast<Real>(normal.products.size()),
                                           static_cast<Real>(scaled));
    const Real reduced =
        operations_of(normal.pattern, normal.signs, *ordering, timing) + elimination;
    const Real whole = operations_of(augmented.pattern, augmented.signs, *ordering, timing);
    return {.kkt = reduced <= whole ? kNormal : kAugmented,
            .rule = kWork,
            .normal = reduced,
            .augmented = whole};
}

Choice choice_of(const Registry &registry, const Lookup &lookup, const Form &form, Timing timing)
{
    const Blocks blocks(form);
    newton::Scaling scaling;
    Entries scaled = scaling.prepare(blocks);
    const Entries hessian = newton::hessian_entries(form.hessian_pattern());
    if (!all_diagonal(hessian) || !all_diagonal(scaled))
    {
        return {.kkt = kAugmented, .rule = "coupled"};
    }
    const Counts counts = form.counts();
    if (!all_scaled(counts.variables + counts.slacks, scaled))
    {
        return {.kkt = kAugmented, .rule = "free"};
    }
    return compared(registry, lookup, form, std::move(scaled), timing);
}

void describe(Event &event, const Choice &choice)
{
    event.module = "ipm";
    event.text = std::string(name_of(Option::IpmKkt)) + " auto picks " + std::string(choice.kkt);
    event.fields = {{"kkt", std::string(choice.kkt)}, {"rule", std::string(choice.rule)}};
    if (choice.rule == kWork)
    {
        event.fields.push_back({"normal", text_of(choice.normal)});
        event.fields.push_back({"augmented", text_of(choice.augmented)});
    }
}

}

std::string_view kkt_of(const Registry &registry,
                        const Lookup &lookup,
                        const Form &form,
                        Timing timing)
{
    const std::string_view given = lookup.get_string(Option::IpmKkt);
    if (given != kAuto)
    {
        return given;
    }
    const Timer timer(timing.stream, timing.tree, "ipm", "choice");
    const Choice choice = choice_of(registry, lookup, form, timing);
    const auto fill = [&choice](Event &event) { describe(event, choice); };
    timing.stream.emit(EventKind::Message, EventLevel::Debug, fill);
    return choice.kkt;
}

}
