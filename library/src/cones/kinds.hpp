#pragma once

#include "biyos/biyos.h"

#include <array>
#include <cstddef>
#include <string>

namespace biyos
{

enum class ConeKind
{
    Nonnegative = BIYOS_CONEKND_NONNEG,
    SecondOrder = BIYOS_CONEKND_SOC,
    Rotated = BIYOS_CONEKND_RSOC,
    Exponential = BIYOS_CONEKND_EXP,
    DualExponential = BIYOS_CONEKND_DEXP,
    Power = BIYOS_CONEKND_POW,
    DualPower = BIYOS_CONEKND_DPOW,
    Semidefinite = BIYOS_CONEKND_PSD,
};

inline constexpr std::array kConeKinds{
    ConeKind::Nonnegative,
    ConeKind::SecondOrder,
    ConeKind::Rotated,
    ConeKind::Exponential,
    ConeKind::DualExponential,
    ConeKind::Power,
    ConeKind::DualPower,
    ConeKind::Semidefinite,
};

bool parametric(ConeKind kind) noexcept;
bool orthant(ConeKind kind, std::size_t dimension, std::size_t parameters) noexcept;
std::string dimension_fault(ConeKind kind, std::size_t dimension, std::size_t parameters);

}
