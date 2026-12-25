#include "linalg/lu/factors.hpp"

#include <cmath>

namespace biyos::linalg::lu
{

void reset(Triangle &triangle, Index size, Offset capacity)
{
    triangle.starts.assign(to_size(size) + 1, 0);
    triangle.indices.resize(to_size(capacity));
    triangle.values.resize(to_size(capacity));
}

void open(Triangle &triangle, Index step) noexcept
{
    triangle.starts[to_size(step) + 1] = triangle.starts[to_size(step)];
}

bool fits(const Triangle &triangle, Index step, Index count) noexcept
{
    return triangle.starts[to_size(step)] + count <= to_offset(triangle.indices.size());
}

void push(Triangle &triangle, Index step, Index index, Real value) noexcept
{
    Offset &end = triangle.starts[to_size(step) + 1];
    triangle.indices[to_size(end)] = index;
    triangle.values[to_size(end)] = value;
    ++end;
}

void close(Triangle &triangle, Index steps)
{
    triangle.starts.resize(to_size(steps) + 1);
    const std::size_t end = to_size(triangle.starts.back());
    triangle.indices.resize(end);
    triangle.values.resize(end);
}

std::span<const Index> indices_of(const Triangle &triangle, Index step) noexcept
{
    const Offset first = triangle.starts[to_size(step)];
    const Offset end = triangle.starts[to_size(step) + 1];
    return std::span(triangle.indices).subspan(to_size(first), to_size(end - first));
}

std::span<const Real> values_of(const Triangle &triangle, Index step) noexcept
{
    const Offset first = triangle.starts[to_size(step)];
    const Offset end = triangle.starts[to_size(step) + 1];
    return std::span(triangle.values).subspan(to_size(first), to_size(end - first));
}

void reset(Factors &factors, Index size, Offset lower, Offset upper)
{
    factors.rows.clear();
    factors.positions.clear();
    factors.pivots.clear();
    factors.rows.reserve(to_size(size));
    factors.positions.reserve(to_size(size));
    factors.pivots.reserve(to_size(size));
    factors.norms.assign(to_size(size), 1.0);
    reset(factors.lower, size, lower);
    reset(factors.upper, size, upper);
}

void close(Factors &factors)
{
    const Index steps = to_index(factors.pivots.size());
    close(factors.lower, steps);
    close(factors.upper, steps);
}

void append(Factors &factors, Index row, Index position, Real pivot)
{
    factors.rows.push_back(row);
    factors.positions.push_back(position);
    factors.pivots.push_back(pivot);
    factors.norms[to_size(position)] = std::abs(pivot);
    factors.lower.starts.push_back(factors.lower.starts.back());
    factors.upper.starts.push_back(factors.upper.starts.back());
}

void reset(Etas &etas, Index capacity)
{
    etas.steps.clear();
    etas.steps.reserve(to_size(capacity));
    reset(etas.file, capacity, capacity);
}

void push(Etas &etas, Index step, std::span<const Index> indices, std::span<const Real> values)
{
    const Index eta = to_index(etas.steps.size());
    open(etas.file, eta);
    for (std::size_t k = 0; k < indices.size(); ++k)
    {
        push(etas.file, eta, indices[k], values[k]);
    }
    etas.steps.push_back(step);
}

Offset entries_of(const Etas &etas) noexcept
{
    return etas.file.starts[etas.steps.size()];
}

}
