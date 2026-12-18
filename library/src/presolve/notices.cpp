#include "presolve/notices.hpp"

#include "core/events/event.hpp"
#include "core/events/stream.hpp"
#include "core/text/name.hpp"
#include "core/text/text.hpp"
#include "model/model.hpp"
#include "model/utils/checks.hpp"
#include "presolve/reduction.hpp"

#include <span>
#include <string>
#include <string_view>

namespace biyos::presolve
{

namespace
{

constexpr std::string_view kRemoved = "removed";
constexpr std::string_view kBooked = "booked";
constexpr std::string_view kBatches = "batches";
constexpr std::string_view kConflict =
    " conflicts with its bounds, so the solve runs without presolve";

void add_field(Event &event, const Tally &tally, std::string_view count, Index value)
{
    const std::string name = std::string(tally.brick.text()) + "." + std::string(count);
    event.fields.push_back(Field{.name = name, .value = text_of(value)});
}

std::string count_of(std::string_view count, Index value)
{
    return std::string(count) + " " + text_of(value);
}

std::string line_of(const Tally &tally)
{
    const std::string brick(tally.brick.text());
    const std::string removed = count_of(kRemoved, tally.removed);
    const std::string booked = count_of(kBooked, tally.booked);
    const std::string batches = count_of(kBatches, tally.batches);
    return brick + ": " + removed + ", " + booked + ", " + batches;
}

void describe(Event &event, std::span<const Tally> tallies)
{
    event.module = kModule.text();
    for (const Tally &tally : tallies)
    {
        event.text += event.text.empty() ? line_of(tally) : "; " + line_of(tally);
        add_field(event, tally, kRemoved, tally.removed);
        add_field(event, tally, kBooked, tally.booked);
        add_field(event, tally, kBatches, tally.batches);
    }
}

std::string record_of(const Model &model, const Conflict &conflict)
{
    const std::string_view noun = noun_of(conflict.family);
    const std::string *name = model.name_of(conflict.family, conflict.index);
    if (name == nullptr)
    {
        return item(noun, conflict.index);
    }
    return std::string(noun) + " '" + *name + "'";
}

void describe(Event &event, const Model &model, const Conflict &conflict)
{
    event.module = kModule.text();
    event.text = record_of(model, conflict) + std::string(kConflict);
    event.fields.push_back(Field{.name = "family", .value = std::string(noun_of(conflict.family))});
    event.fields.push_back(Field{.name = "index", .value = text_of(conflict.index)});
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
