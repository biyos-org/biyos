#pragma once

#include "core/numbers.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace biyos::linalg
{

struct Image
{
    struct Row
    {
        Real value = 0.0;
        Real magnitude = 0.0;

        void add(Real term) noexcept
        {
            value += term;
            magnitude += std::abs(term);
        }
    };

    std::span<Real> values;
    std::span<Real> magnitudes;

    void clear() const noexcept
    {
        std::ranges::fill(values, 0.0);
        std::ranges::fill(magnitudes, 0.0);
    }

    Image from(std::size_t first) const noexcept
    {
        return {.values = values.subspan(first), .magnitudes = magnitudes.subspan(first)};
    }

    void add(std::size_t row, Real term) const noexcept
    {
        values[row] += term;
        magnitudes[row] += std::abs(term);
    }

    Row row(std::size_t at) const noexcept
    {
        return {.value = values[at], .magnitude = magnitudes[at]};
    }

    void set(std::size_t at, const Row &row) const noexcept
    {
        values[at] = row.value;
        magnitudes[at] = row.magnitude;
    }
};

}
