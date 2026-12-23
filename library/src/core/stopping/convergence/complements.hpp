#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

struct Couple
{
    Real a = 0.0;
    Real b = 0.0;
    Real lower = 0.0;
    Real upper = 0.0;
    Band own;
};

enum class Case
{
    Left,
    Middle,
    Right,
    Lower,
    Upper,
    Both,
};

struct Sides
{
    Entry a;
    Entry b;
};

Case case_of(const Couple &couple, const Tolerances &tolerances) noexcept;
Sides sides_of(const Couple &couple, Case at) noexcept;

}
