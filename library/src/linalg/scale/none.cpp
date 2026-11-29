#include "linalg/scale/none.hpp"

#include "core/numbers.hpp"
#include "linalg/scale/scale.hpp"
#include "linalg/sparse/pattern.hpp"

#include <span>

namespace biyos::linalg
{

Scaling::Capabilities Unscaled::capabilities() const noexcept
{
    return {.matching = false, .rank = false};
}

void Unscaled::prepare(Index, Offset) {}

void Unscaled::fill(const Pattern &, std::span<const Real>, Scale &) {}

}
