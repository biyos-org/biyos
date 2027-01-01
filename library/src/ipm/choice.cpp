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
#include "ipm/newton/products.hpp"
#include "ipm/newton/scaling.hpp"
#include "ipm/newton/systems.hpp"
#include "linalg/order/order.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/statistics.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>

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
    const linalg::Columns &jacobian = form.jacobian_pattern();
    newton::Border border;
    Entries bordered = border.prepare(jacobian, newton::threshold_of(lookup));
    newton::Products products;
    products.prepare(jacobian, border.sparse());
    const newton::NormalSystem normal = newton::normal_system(jacobian,
                                                              form.layout().rows.members,
                                                              std::move(bordered),
                                                              border.width(),
                                                              products);
    const Counts counts = form.counts();
    const std::size_t coupling = augmented.jacobian.size() + augmented.members.size();
    const std::size_t scaled = to_size(counts.variables + counts.slacks) + coupling;
    const Real forming = kPerProduct * newton::products_of(jacobian, border.sparse());
    const Real elimination = operations_of(forming, static_cast<Real>(scaled));
    const Real reduced =
        operations_of(normal.pattern, normal.signs, *ordering, timing) + elimination;
    const Real whole = operations_of(augmented.pattern, augmented.signs, *ordering, timing);
    return {.kkt = reduced <= whole ? kNormal : kAugmented,
            .rule = kWork,
            .normal = reduced,
            .augmented = whole};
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

Choice choice_of(const Registry &registry,
                 const Lookup &lookup,
                 const Form &form,
                 const Blocks &blocks,
                 Timing timing)
{
    if (!form.linear())
    {
        return {.kkt = kAugmented, .rule = "nonlinear"};
    }
    newton::Scaling scaling;
    Entries scaled = scaling.prepare(blocks);
    if (!all_diagonal(scaled))
    {
        return {.kkt = kAugmented, .rule = "coupled"};
    }
    return compared(registry, lookup, form, std::move(scaled), timing);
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
    const Choice choice = choice_of(registry, lookup, form, Blocks(form), timing);
    const auto fill = [&choice](Event &event) { describe(event, choice); };
    timing.stream.emit(EventKind::Message, EventLevel::Debug, fill);
    return choice.kkt;
}

}
