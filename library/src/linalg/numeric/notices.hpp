#pragma once

#include "core/events/event.hpp"
#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/numeric/solve/work.hpp"

namespace biyos::linalg::numeric
{

struct Regrowth
{
    Extent extent;
    Index columns;
};

void describe(Event &event, const Room &room);
void describe(Event &event, const Regrowth &regrowth);

template <typename Notice> void announce(Stream stream, const Notice &notice) noexcept
{
    const auto fill = [&](Event &event) { describe(event, notice); };
    stream.emit(EventKind::Message, EventLevel::Info, fill);
}

}
