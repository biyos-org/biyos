#include "cones/kinds.hpp"

#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "core/triangle/triangle.hpp"

#include <cstddef>
#include <string>

namespace biyos
{

namespace
{

bool triangular(std::size_t dimension) noexcept
{
    const Offset cells = to_offset(dimension);
    return triangle::n_cells(triangle::order_of(cells)) == cells;
}

std::string dimension_of(std::size_t dimension)
{
    return "dimension " + text_of(dimension);
}

std::string below(std::size_t dimension, const std::string &least)
{
    return dimension_of(dimension) + " is below " + least;
}

}

bool parametric(ConeKind kind) noexcept
{
    switch (kind)
    {
    case ConeKind::Nonnegative:
    case ConeKind::SecondOrder:
    case ConeKind::Rotated:
    case ConeKind::Exponential:
    case ConeKind::DualExponential:
    case ConeKind::Semidefinite:
        return false;
    case ConeKind::Power:
    case ConeKind::DualPower:
        return true;
    }
    return false;
}

bool orthant(ConeKind kind, std::size_t dimension, std::size_t parameters) noexcept
{
    switch (kind)
    {
    case ConeKind::Nonnegative:
        return true;
    case ConeKind::SecondOrder:
    case ConeKind::Semidefinite:
        return dimension == 1;
    case ConeKind::Rotated:
        return dimension == 2;
    case ConeKind::Exponential:
    case ConeKind::DualExponential:
        return false;
    case ConeKind::Power:
    case ConeKind::DualPower:
        return dimension == parameters;
    }
    return false;
}

std::string dimension_fault(ConeKind kind, std::size_t dimension, std::size_t parameters)
{
    switch (kind)
    {
    case ConeKind::Nonnegative:
    case ConeKind::SecondOrder:
        return "";
    case ConeKind::Rotated:
        return dimension >= 2 ? "" : below(dimension, "2");
    case ConeKind::Exponential:
    case ConeKind::DualExponential:
        return dimension == 3 ? "" : dimension_of(dimension) + " is not 3";
    case ConeKind::Power:
    case ConeKind::DualPower:
        return dimension >= parameters
                   ? ""
                   : below(dimension, "its " + text_of(parameters) + " parameters");
    case ConeKind::Semidefinite:
        return triangular(dimension) ? "" : dimension_of(dimension) + " is not n(n+1)/2";
    }
    return "";
}

}
