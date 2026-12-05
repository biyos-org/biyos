#include "io/cbf/coordinates.hpp"

#include "core/numbers.hpp"
#include "core/triangle/triangle.hpp"

namespace biyos::cbf
{

Real doubled(triangle::Cell cell, Real value) noexcept
{
    return triangle::diagonal(cell) ? value : 2.0 * value;
}

Real halved(triangle::Cell cell, Real value) noexcept
{
    return triangle::diagonal(cell) ? value : value / 2.0;
}

}
