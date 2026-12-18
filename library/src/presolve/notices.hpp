#pragma once

#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/text/name.hpp"

#include <span>

namespace biyos::presolve
{

inline constexpr StaticName kModule = "presolve";

struct Tally
{
    StaticName brick;
    Index removed;
    Index booked;
    Index batches;
};

void summarize(Stream stream, std::span<const Tally> tallies) noexcept;

}
