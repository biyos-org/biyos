#include "expr/evaluation/hessian/work.hpp"

#include "core/numbers.hpp"
#include "core/triangle/triangle.hpp"

#include <cstddef>

namespace biyos
{

Offset sweeps_of(std::size_t directions) noexcept
{
    return to_offset((directions + kLanes - 1) / kLanes);
}

Offset dense_work(std::size_t size, Offset length) noexcept
{
    return triangle::n_cells(to_index(size)) + sweeps_of(size) * length;
}

}
