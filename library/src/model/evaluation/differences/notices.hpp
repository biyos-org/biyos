#pragma once

#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "model/evaluation/differences/patterns.hpp"
#include "model/expressions/callbacks.hpp"

namespace biyos::differences
{

void announce(Stream stream, const Callback &callback, Index index, const Plan &plan) noexcept;

}
