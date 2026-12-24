#pragma once

#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/text/name.hpp"
#include "propagate/sweep.hpp"

namespace biyos::propagate
{

inline constexpr StaticName kModule = "propagate";

void announce(Stream stream, Index pass, const Step &step) noexcept;
void report(Stream stream, const Proof &proof) noexcept;

}
