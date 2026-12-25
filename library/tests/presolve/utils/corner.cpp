#include "corner.hpp"

#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "presolve/matrix.hpp"
#include "presolve/statuses.hpp"

#include <cstddef>
#include <vector>

namespace biyos::test
{

using basis::Status;

presolve::Statuses Corner::statuses() noexcept
{
    return {.rows = rows, .columns = columns};
}

presolve::Vertex Corner::vertex() noexcept
{
    return {.multipliers = {.rows = lambda, .bounds = z}, .statuses = statuses()};
}

Corner slack_corner(const presolve::Matrix &matrix)
{
    const std::size_t rows = to_size(matrix.n_rows());
    const std::size_t columns = to_size(matrix.n_columns());
    return {.lambda = std::vector<Real>(rows, 0.0),
            .z = std::vector<Real>(columns, 0.0),
            .rows = std::vector<Status>(rows, Status::Basic),
            .columns = std::vector<Status>(columns, Status::Lower)};
}

}
