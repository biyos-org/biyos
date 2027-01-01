#pragma once

#include "core/numbers.hpp"
#include "expr/evaluation/hessian/trace.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace biyos
{

struct Motion
{
    Motion(const Trace &trace, TraceSize longest, std::size_t count);

    std::size_t lanes;
    std::size_t stride;
    std::vector<Real> tangents;
    std::vector<Real> adjoints;
    std::vector<Real> curves;
    std::vector<std::uint8_t> moved;
    std::vector<std::uint8_t> reached;
    std::vector<std::uint8_t> bent;
};

void seed_tangent(std::size_t row, std::size_t lane, Real value, Motion &motion) noexcept;
void move_tangents(const Trace &trace, std::size_t first, Motion &motion) noexcept;

}
