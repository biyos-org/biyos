#include "linalg/numeric/notices.hpp"

#include "core/events/event.hpp"
#include "core/text/text.hpp"
#include "linalg/numeric/budget.hpp"

#include <string>

namespace biyos::linalg::numeric
{

void describe(Event &event, const Room &room)
{
    event.module = "linalg";
    event.text = "factor storage regrown";
    event.fields = {Field{.name = "values", .value = text_of(room.values)},
                    Field{.name = "rows", .value = text_of(room.rows)},
                    Field{.name = "stack", .value = text_of(room.stack)},
                    Field{.name = "held", .value = text_of(room.held)},
                    Field{.name = "front", .value = text_of(room.front)}};
}

void describe(Event &event, const Regrowth &regrowth)
{
    event.module = "linalg";
    event.text = "solve workspace regrown";
    event.fields = {Field{.name = "front", .value = text_of(regrowth.extent.front)},
                    Field{.name = "held", .value = text_of(regrowth.extent.held)},
                    Field{.name = "columns", .value = text_of(regrowth.columns)}};
}

void describe(Event &event, const Overrun &overrun)
{
    event.module = "linalg";
    event.text = "factor over its quota";
    event.fields = {Field{.name = "quota", .value = text_of(overrun.quota)},
                    Field{.name = "opened", .value = text_of(overrun.opened)}};
}

void describe(Event &event, const Refusal &refusal)
{
    event.module = "linalg";
    event.text = "weak pivots refused";
    const std::string drift = refusal.drift ? text_of(*refusal.drift) : "none";
    event.fields = {Field{.name = "weak", .value = text_of(refusal.weak)},
                    Field{.name = "pivots", .value = text_of(refusal.pivots)},
                    Field{.name = "drift", .value = drift}};
}

}
