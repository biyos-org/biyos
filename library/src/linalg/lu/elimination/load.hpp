#pragma once

#include "core/numbers.hpp"
#include "linalg/lu/elimination/elimination.hpp"
#include "linalg/lu/source.hpp"

#include <span>

namespace biyos::linalg::lu
{

Offset entries_of(const Source &source, std::span<const Index> chosen) noexcept;
void load(Elimination &elimination,
          const Source &source,
          std::span<const Index> chosen,
          Real small);
void logicals(Elimination &elimination, const Source &source, std::span<const Index> chosen);

}
