#include "tree/events.hpp"

#include "core/events/event.hpp"
#include "core/text/text.hpp"

#include <string>
#include <string_view>

namespace biyos::tree
{

namespace
{

std::string_view name_of(Outcome outcome) noexcept
{
    switch (outcome)
    {
    case Outcome::Bounded:
        return "bounded";
    case Outcome::Infeasible:
        return "infeasible";
    case Outcome::Unresolved:
        return "unresolved";
    }
    return {};
}

bool proved(const Visit &visit) noexcept
{
    if (visit.evaluation.outcome == Outcome::Infeasible)
    {
        return visit.evaluation.proved;
    }
    return !(visit.bounds.proven < visit.bounds.pruning);
}

void describe(Event &event, const Visit &visit)
{
    event.module = "tree";
    event.fields = {{"id", text_of(visit.node.id)},
                    {"depth", text_of(visit.node.depth)},
                    {"bound", text_of(visit.bounds.pruning)},
                    {"proved", proved(visit) ? "1" : "0"},
                    {"outcome", std::string(name_of(visit.evaluation.outcome))},
                    {"split", text_of(visit.split)},
                    {"open", text_of(visit.tree.open)},
                    {"global", text_of(visit.tree.proven)}};
    if (visit.parent)
    {
        event.fields.push_back({"parent", text_of(*visit.parent)});
    }
    if (visit.tree.incumbent)
    {
        event.fields.push_back({"incumbent", text_of(visit.tree.incumbent->objective)});
    }
}

}

void announce(Stream stream, const Visit &visit) noexcept
{
    const auto fill = [&](Event &event) { describe(event, visit); };
    stream.emit(EventKind::Node, EventLevel::Info, fill);
}

}
