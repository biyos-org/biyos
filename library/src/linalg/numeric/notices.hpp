#pragma once

#include "core/events/event.hpp"
#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/numeric/solve/work.hpp"

#include <optional>

namespace biyos::linalg::numeric
{

struct Regrowth
{
    Extent extent;
    Index columns;
};

struct Overrun
{
    Offset quota;
    Offset growth;
};

struct Refusal
{
    Real weak;
    Index pivots;
    std::optional<Real> drift;
};

void describe(Event &event, const Room &room);
void describe(Event &event, const Regrowth &regrowth);
void describe(Event &event, const Overrun &overrun);
void describe(Event &event, const Refusal &refusal);

template <typename Notice>
void announce(Stream stream, const Notice &notice, EventLevel level = EventLevel::Info) noexcept
{
    const auto fill = [&](Event &event) { describe(event, notice); };
    stream.emit(EventKind::Message, level, fill);
}

}
