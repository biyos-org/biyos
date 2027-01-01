#include "linalg/numeric/notices.hpp"

#include "core/events/event.hpp"
#include "core/text/text.hpp"
#include "linalg/numeric/budget.hpp"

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

}
