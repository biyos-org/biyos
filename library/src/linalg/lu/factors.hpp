#pragma once

#include "core/numbers.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

struct Deficiency
{
    std::vector<Index> rejected;
    std::vector<Index> unpivoted;
};

}

namespace biyos::linalg::lu
{

struct Triangle
{
    std::vector<Offset> starts;
    std::vector<Index> indices;
    std::vector<Real> values;
};

struct Factors
{
    std::vector<Index> rows;
    std::vector<Index> positions;
    std::vector<Real> pivots;
    Triangle lower;
    Triangle upper;
};

void reset(Triangle &triangle, Index size, Offset capacity);
void open(Triangle &triangle, Index step) noexcept;
bool fits(const Triangle &triangle, Index step, Index count) noexcept;
void push(Triangle &triangle, Index step, Index index, Real value) noexcept;
void close(Triangle &triangle, Index steps);
std::span<const Index> indices_of(const Triangle &triangle, Index step) noexcept;
std::span<const Real> values_of(const Triangle &triangle, Index step) noexcept;
void reset(Factors &factors, Index size, Offset lower, Offset upper);
void close(Factors &factors);
void append(Factors &factors, Index row, Index position, Real pivot);

}
