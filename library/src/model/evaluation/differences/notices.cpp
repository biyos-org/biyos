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
};

void describe(Event &event, const Notice &notice, const Grouping &grouping)
{
    const std::string groups = text_of(grouping.groups.size());
    event.module = std::string(kModule.text());
    event.text = "callback " + text_of(notice.index) + ": " + std::string(notice.part) +
                 " by differences in " + groups + " groups";
    event.fields.push_back(Field{.name = "callback", .value = text_of(notice.index)});
    event.fields.push_back(Field{.name = "part", .value = std::string(notice.part)});
    event.fields.push_back(Field{.name = "groups", .value = groups});
    event.fields.push_back(Field{.name = "longest", .value = text_of(grouping.longest)});
}

void caution(Event &event, const Notice &notice)
{
    event.module = std::string(kModule.text());
    event.text = "callback " + text_of(notice.index) + ": dense " + std::string(notice.part) +
                 " by differences over every variable; listing the variables it reads narrows it";
    event.fields.push_back(Field{.name = "callback", .value = text_of(notice.index)});
    event.fields.push_back(Field{.name = "part", .value = std::string(notice.part)});
}

void report(Stream stream, const Callback &callback, const Notice &notice, const Grouping &grouping)
{
    const auto fill = [&](Event &event) { describe(event, notice, grouping); };
    stream.emit(EventKind::Message, EventLevel::Info, fill);
    if (callback.dense)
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
        const Notice notice{.index = index, .part = "Jacobian"};
        report(stream, callback, notice, *plan.jacobian);
    }
    if (plan.hessian)
    {
        const Notice notice{.index = index, .part = "Hessian"};
        report(stream, callback, notice, *plan.hessian);
    }
}

}
