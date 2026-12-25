#pragma once

#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "presolve/matrix.hpp"
#include "presolve/statuses.hpp"

#include <vector>

namespace biyos::test
{

struct Corner
{
    std::vector<Real> lambda;
    std::vector<Real> z;
    std::vector<basis::Status> rows;
    std::vector<basis::Status> columns;

    presolve::Statuses statuses() noexcept;
    presolve::Vertex vertex() noexcept;
};

Corner slack_corner(const presolve::Matrix &matrix);

}
