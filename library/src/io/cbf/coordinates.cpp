#include "io/cbf/coordinates.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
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

bool halvable(Real value) noexcept
{
    return identical(2.0 * (value / 2.0), value);
}

}
