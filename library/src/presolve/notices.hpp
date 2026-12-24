#pragma once

#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/text/name.hpp"
#include "model/model.hpp"
#include "presolve/reduction.hpp"

#include <span>

namespace biyos::presolve
{

inline constexpr StaticName kModule = "presolve";

struct Tally
{
    StaticName brick;
    Index removed;
    Index tightened;
    Index pinned;
    Index booked;
    Index batches;
};

void summarize(Stream stream, std::span<const Tally> tallies) noexcept;
void warn(Stream stream, const Model &model, const Conflict &conflict) noexcept;
void inform(Stream stream, const Model &model, const Conflict &conflict) noexcept;

}
