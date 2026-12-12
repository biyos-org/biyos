#pragma once

#include "linalg/matrix.hpp"
#include "tool.hpp"

#include <biyos/biyos.h>

#include <optional>

namespace bench
{

struct Factored
{
    Times times;
    BIYOS_ldlrep report;
    std::optional<double> backward;
};

Factored factored(BIYOS_env *env, const Matrix &matrix);

}
