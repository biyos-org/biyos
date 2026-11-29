#pragma once

#include "core/numbers.hpp"

namespace biyos::linalg
{

struct Inertia
{
    Index positive;
    Index negative;
    Index zero;

    bool operator==(const Inertia &) const = default;
};

}
