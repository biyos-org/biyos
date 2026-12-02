#include "model/evaluation/differences/notices.hpp"

#include "core/events/event.hpp"
#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "model/evaluation/differences/groups.hpp"
#include "model/evaluation/differences/patterns.hpp"
#include "model/expressions/callbacks.hpp"
#include "model/model.hpp"

#include <string>
#include <string_view>

namespace biyos::differences
{

namespace
{

struct Notice
{
    Index index;
    std::string_view part;
    bool dense;
};

std::string stamp(Event &event, const Notice &notice)
{
    event.module = std::string(kModule.text());
    event.fields.push_back(Field{.name = "callback", .value = text_of(notice.index)});
    event.fields.push_back(Field{.name = "part", .value = std::string(notice.part)});
    return "callback " + text_of(notice.index) + ": ";
}

void describe(Event &event, const Notice &notice, const Grouping &grouping)
{
    const std::string groups = text_of(grouping.groups.size());
    event.text = stamp(event, notice) + std::string(notice.part) + " by differences in " + groups +
                 " groups";
    event.fields.push_back(Field{.name = "groups", .value = groups});
    event.fields.push_back(Field{.name = "longest", .value = text_of(grouping.longest)});
}

void caution(Event &event, const Notice &notice)
{
    event.text = stamp(event, notice) + "dense " + std::string(notice.part) +
                 " by differences over every variable; listing the variables it reads narrows it";
}

void report(Stream stream, const Notice &notice, const Grouping &grouping)
{
    const auto fill = [&](Event &event) { describe(event, notice, grouping); };
    stream.emit(EventKind::Message, EventLevel::Info, fill);
    if (notice.dense)
    {
        const auto warn = [&](Event &event) { caution(event, notice); };
        stream.emit(EventKind::Message, EventLevel::Warning, warn);
    }
}

}

void announce(Stream stream, const Callback &callback, Index index, const Plan &plan) noexcept
{
    if (plan.jacobian)
    {
        const bool dense = callback.dense && !callback.jacobian_pairs;
        const Notice notice{.index = index, .part = "Jacobian", .dense = dense};
        report(stream, notice, *plan.jacobian);
    }
    if (plan.hessian)
    {
        const bool dense = callback.dense && !callback.hessian_pairs;
        const Notice notice{.index = index, .part = "Hessian", .dense = dense};
        report(stream, notice, *plan.hessian);
    }
}

}
