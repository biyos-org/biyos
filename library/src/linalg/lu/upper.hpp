#pragma once

#include "core/numbers.hpp"
#include "linalg/lu/elimination/active.hpp"
#include "linalg/lu/elimination/segments.hpp"
#include "linalg/lu/factors.hpp"

#include <vector>

namespace biyos::linalg::lu
{

struct Upper
{
    Segments<Link, Real> rows;
    Segments<Link> columns;
    std::vector<Real> diagonal;
    std::vector<Index> steps;
    std::vector<Index> order;
    std::vector<Index> ranks;
    Offset entries = 0;
};

void load(Upper &upper, const Factors &factors, Index size, Offset store);
void detach_column(Upper &upper, Index position) noexcept;
void detach_row(Upper &upper, Index step) noexcept;
bool reserve_column(Upper &upper, Index position, Index count) noexcept;
bool insert(Upper &upper, Index step, Index position, Real value) noexcept;
void move_last(Upper &upper, Index step) noexcept;

}
