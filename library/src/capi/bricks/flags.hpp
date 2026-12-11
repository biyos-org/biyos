#pragma once

#include "biyos/biyos.h"
#include "linalg/factor/factor.hpp"

#include <array>

namespace biyos::capi
{

struct Flag
{
    BIYOS_mask bit;
    bool linalg::LinearSolver::Capabilities::*claim;
};

using Capabilities = linalg::LinearSolver::Capabilities;

inline constexpr std::array kFlags{
    Flag{.bit = BIYOS_LDLFLG_INRT, .claim = &Capabilities::inertia},
    Flag{.bit = BIYOS_LDLFLG_REENT, .claim = &Capabilities::reentrant},
    Flag{.bit = BIYOS_LDLFLG_DET, .claim = &Capabilities::repeatable},
    Flag{.bit = BIYOS_LDLFLG_INVAR, .claim = &Capabilities::invariant},
    Flag{.bit = BIYOS_LDLFLG_QDEF, .claim = &Capabilities::quasidefinite},
};

Capabilities capabilities_of(BIYOS_mask flags) noexcept;
BIYOS_mask flags_of(const Capabilities &capabilities) noexcept;

}
