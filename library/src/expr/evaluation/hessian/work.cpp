#include "expr/evaluation/hessian/work.hpp"

#include "core/numbers.hpp"

#include <cstddef>

namespace biyos
{

Offset sweeps_of(std::size_t directions) noexcept
{
    return to_offset((directions + kLanes - 1) / kLanes);
}

}
