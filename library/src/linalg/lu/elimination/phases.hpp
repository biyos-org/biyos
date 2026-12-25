#pragma once

#include "core/numbers.hpp"
#include "linalg/lu/elimination/elimination.hpp"
#include "linalg/lu/factors.hpp"
#include "linalg/lu/source.hpp"

#include <span>

namespace biyos::linalg::lu
{

struct Rule
{
    Real u;
    Real small;
};

Room eliminate(Elimination &elimination,
               const Source &source,
               std::span<const Index> chosen,
               Rule rule,
               Capacities &capacities);
void deficiency_of(const Elimination &elimination, Deficiency &deficiency);
Offset visits_of(const Elimination &elimination) noexcept;

}
