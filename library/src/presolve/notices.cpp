#include "presolve/notices.hpp"

#include "core/events/event.hpp"
#include "core/events/stream.hpp"
#include "core/text/name.hpp"
#include "core/text/text.hpp"
#include "model/model.hpp"
#include "model/utils/checks.hpp"
#include "presolve/reduction.hpp"

#include <array>
#include <span>
#include <string>
#include <string_view>

namespace biyos::presolve
{

namespace
{

constexpr std::string_view kAlone = " cannot be met";
constexpr std::string_view kBoth = " cannot both be met";
constexpr std::string_view kWithout = " after presolve, so the solve runs without presolve";

struct Count
{
    std::string_view name;
    Index value;
};

std::array<Count, 5> counts_of(const Tally &tally) noexcept
{
    return {Count{.name = "removed", .value = tally.removed},
            Count{.name = "tightened", .value = tally.tightened},
            Count{.name = "pinned", .value = tally.pinned},
            Count{.name = "booked", .value = tally.booked},
            Count{.name = "batches", .value = tally.batches}};
}

std::string count_of(std::string_view count, Index value)
{
    return std::string(count) + " " + text_of(value);
}

std::string line_of(const Tally &tally)
{
    std::string line = std::string(tally.brick.text()) + ":";
    std::string_view separator = " ";
    for (const Count &count : counts_of(tally))
    {
        line += std::string(separator) + count_of(count.name, count.value);
        separator = ", ";
    }
    return line;
}

void add_fields(Event &event, const Tally &tally)
{
    for (const Count &count : counts_of(tally))
    {
        const std::string name = std::string(tally.brick.text()) + "." + std::string(count.name);
        event.fields.push_back(Field{.name = name, .value = text_of(count.value)});
    }
}

void describe(Event &event, std::span<const Tally> tallies)
{
    event.module = kModule.text();
    for (const Tally &tally : tallies)
    {
        event.text += event.text.empty() ? line_of(tally) : "; " + line_of(tally);
        add_fields(event, tally);
    }
}

std::string record_of(const Model &model, Family family, Index index)
{
    const std::string_view noun = noun_of(family);
    const std::string *name = model.name_of(family, index);
    if (name == nullptr)
    {
        return item(noun, index);
    }
    return std::string(noun) + " '" + *name + "'";
}

std::string claim_of(const Model &model, const Conflict &conflict)
{
    const std::string record = record_of(model, conflict.family, conflict.index);
    if (conflict.other == kNone)
    {
        return record + std::string(kAlone);
    }
    const std::string other = record_of(model, conflict.family, conflict.other);
    return record + " and " + other + std::string(kBoth);
}

void describe(Event &event, const Model &model, const Conflict &conflict)
{
    event.module = kModule.text();
    event.text = claim_of(model, conflict) + std::string(kWithout);
    event.fields.push_back(Field{.name = "family", .value = std::string(noun_of(conflict.family))});
    event.fields.push_back(Field{.name = "index", .value = text_of(conflict.index)});
    if (conflict.other != kNone)
    {
        event.fields.push_back(Field{.name = "other", .value = text_of(conflict.other)});
    }
}

}

void summarize(Stream stream, std::span<const Tally> tallies) noexcept
{
    if (tallies.empty())
    {
        return;
    }
    const auto fill = [&](Event &event) { describe(event, tallies); };
    stream.emit(EventKind::Message, EventLevel::Info, fill);
}

void warn(Stream stream, const Model &model, const Conflict &conflict) noexcept
{
    const auto fill = [&](Event &event) { describe(event, model, conflict); };
    stream.emit(EventKind::Message, EventLevel::Warning, fill);
}

}
