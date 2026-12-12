#pragma once

#include "linalg/matrix.hpp"

#include <biyos/biyos.h>

#include <optional>

namespace bench
{

struct Inertia
{
    BIYOS_index positive;
    BIYOS_index negative;
    BIYOS_index zero;

    bool operator==(const Inertia &) const = default;
};

struct System
{
    Matrix matrix;
    std::optional<Inertia> inertia;
};

System kkt(BIYOS_index dimensions, BIYOS_index side, BIYOS_index rows);

}
