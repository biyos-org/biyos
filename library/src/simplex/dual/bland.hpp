#pragma once

#include "core/numbers.hpp"
#include "simplex/ratio/ratio.hpp"

#include <optional>
#include <span>

namespace biyos::simplex::dual::bland
{

std::optional<Index> leaving(std::span<const Real> excesses,
                             std::span<const Index> header) noexcept;
Step entering(std::span<const Real> values,
              std::span<const Real> direction,
              const Limits &limits,
              Real small,
              Real slope) noexcept;

}
