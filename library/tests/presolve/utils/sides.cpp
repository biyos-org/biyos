#include "sides.hpp"

#include "core/numbers.hpp"
#include "presolve/duals.hpp"
#include "presolve/matrix.hpp"

namespace biyos::test
{

presolve::Box Sides::box() const noexcept
{
    return {.lower = lower, .upper = upper};
}

Sides sides_of(const presolve::Matrix &matrix)
{
    Sides sides;
    for (Index j = 0; j < matrix.n_columns(); ++j)
    {
        sides.lower.push_back(matrix.column(j).bounds.lower);
        sides.upper.push_back(matrix.column(j).bounds.upper);
    }
    return sides;
}

}
