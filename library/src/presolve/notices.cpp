#include "presolve/notices.hpp"

#include "core/events/event.hpp"
#include "core/events/stream.hpp"
#include "core/text/name.hpp"
#include "core/text/text.hpp"
#include "model/model.hpp"
#include "model/utils/checks.hpp"
#include "presolve/bounds/side.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduction.hpp"

#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace biyos::presolve
{

namespace
{

constexpr std::string_view kAlone = " cannot be met";
constexpr std::string_view kBoth = " cannot both be met";
constexpr std::string_view kWithout = " after presolve, so the solve runs without presolve";
constexpr std::string_view kInfeasible = ", so the model is infeasible";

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

void add_field(Event &event, std::string_view name, std::string value)
{
    event.fields.push_back(Field{.name = std::string(name), .value = std::move(value)});
}

void add_fields(Event &event, const Tally &tally)
{
    for (const Count &count : counts_of(tally))
    {
        const std::string name = std::string(tally.brick.text()) + "." + std::string(count.name);
        add_field(event, name, text_of(count.value));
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

std::string_view name_of(Side side) noexcept
{
    switch (side)
    {
    case Side::Lower:
        return "lower";
    case Side::Upper:
        return "upper";
    }
    return "";
}

std::optional<Side> given_side(const Conflict &conflict) noexcept
{
    if (conflict.column == kNone)
    {
        return std::nullopt;
    }
    for (const Side side : kSides)
    {
        if (origin_at(conflict.origins, side).row == kNone)
        {
            return side;
        }
    }
    return std::nullopt;
}

std::string rival_of(const Model &model, const Conflict &conflict)
{
    if (conflict.other != kNone)
    {
        return record_of(model, conflict.family, conflict.other);
    }
    if (const std::optional<Side> side = given_side(conflict))
    {
        const std::string variable = record_of(model, Family::Variable, conflict.column);
        return "the " + std::string(name_of(*side)) + " bound of " + variable;
    }
    return {};
}

std::string claim_of(const Model &model, const Conflict &conflict)
{
    const std::string record = record_of(model, conflict.family, conflict.index);
    const std::string rival = rival_of(model, conflict);
    if (rival.empty())
    {
        return record + std::string(kAlone);
    }
    return record + " and " + rival + std::string(kBoth);
}

void add_records(Event &event, const Conflict &conflict)
{
    add_field(event, "family", std::string(noun_of(conflict.family)));
    add_field(event, "index", text_of(conflict.index));
    if (conflict.other != kNone)
    {
        add_field(event, "other", text_of(conflict.other));
    }
    if (conflict.column != kNone)
    {
        add_field(event, "variable", text_of(conflict.column));
    }
    if (const std::optional<Side> side = given_side(conflict))
    {
        add_field(event, "bound", std::string(name_of(*side)));
    }
}

void describe(Event &event, const Model &model, const Conflict &conflict, std::string_view outcome)
{
    event.module = kModule.text();
    event.text = claim_of(model, conflict) + std::string(outcome);
    add_records(event, conflict);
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
    const auto fill = [&](Event &event) { describe(event, model, conflict, kWithout); };
    stream.emit(EventKind::Message, EventLevel::Warning, fill);
}

void inform(Stream stream, const Model &model, const Conflict &conflict) noexcept
{
    const auto fill = [&](Event &event) { describe(event, model, conflict, kInfeasible); };
    stream.emit(EventKind::Message, EventLevel::Info, fill);
}

}
