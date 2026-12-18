#include "presolve/notices.hpp"

#include "core/events/event.hpp"
#include "core/events/stream.hpp"
#include "core/text/name.hpp"
#include "core/text/text.hpp"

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

}
