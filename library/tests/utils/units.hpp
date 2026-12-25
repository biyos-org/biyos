#pragma once

#include "biyos/biyos.h"
#include "core/numbers.hpp"
#include "model/model.hpp"

#include <array>
#include <cstddef>

namespace biyos::test
{

inline constexpr std::size_t kUnitPowers = 3;

inline std::array<Offset, kUnitPowers> unit_powers(Model &model, Offset node)
{
    constexpr std::array kOne{1.0};
    const Offset exponent = model.add_node(BIYOS_OP_CONST, {}, kOne);
    return {
        model.add_node(BIYOS_OP_CPOW, std::array{node}, kOne),
        model.add_node(BIYOS_OP_SPOW, std::array{node}, kOne),
        model.add_node(BIYOS_OP_POW, std::array{node, exponent}, {}),
    };
}

}
