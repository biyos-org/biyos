#include "linalg/matrix.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace bench
{

namespace
{

bool same_place(const Entry &a, const Entry &b) noexcept
{
    return place_of(a) == place_of(b);
}

double absolute(double value)
{
    return std::abs(value);
}

double identity(double value)
{
    return value;
}

template <double (*Part)(double)>
std::vector<double> applied(const Matrix &matrix, std::span<const double> x)
{
    std::vector<double> y(x.size(), 0.0);
    std::size_t k = 0;
    for (std::size_t j = 0; j < matrix.counts.size(); ++j)
    {
        const std::size_t end = k + static_cast<std::size_t>(matrix.counts[j]);
        for (; k < end; ++k)
        {
            const auto i = static_cast<std::size_t>(matrix.rows[k]);
            const double value = Part(matrix.values[k]);
            y[i] += value * Part(x[j]);
            if (i != j)
            {
                y[j] += value * Part(x[i]);
            }
        }
    }
    return y;
}

}

std::pair<BIYOS_index, BIYOS_index> place_of(const Entry &entry) noexcept
{
    return {entry.column, entry.row};
}

Matrix assembled(BIYOS_index size, std::vector<Entry> entries)
{
    for (Entry &entry : entries)
    {
        if (entry.row < entry.column)
        {
            std::swap(entry.row, entry.column);
        }
    }
    for (BIYOS_index j = 0; j < size; ++j)
    {
        entries.push_back({.row = j, .column = j, .value = 0.0});
    }
    std::ranges::stable_sort(entries, {}, place_of);
    Matrix matrix{.size = size,
                  .counts = std::vector<BIYOS_offset>(static_cast<std::size_t>(size), 0),
                  .rows = {},
                  .values = {}};
    for (std::size_t k = 0; k < entries.size(); ++k)
    {
        if (k > 0 && same_place(entries[k], entries[k - 1]))
        {
            matrix.values.back() += entries[k].value;
            continue;
        }
        matrix.rows.push_back(entries[k].row);
        matrix.values.push_back(entries[k].value);
        ++matrix.counts[static_cast<std::size_t>(entries[k].column)];
    }
    return matrix;
}

std::vector<double> product(const Matrix &matrix, std::span<const double> x)
{
    return applied<identity>(matrix, x);
}

std::vector<double> magnitude(const Matrix &matrix, std::span<const double> x)
{
    return applied<absolute>(matrix, x);
}

std::vector<BIYOS_int> saddle_signs(const Matrix &matrix)
{
    std::vector<BIYOS_int> signs(matrix.counts.size(), 1);
    std::size_t k = 0;
    for (std::size_t j = 0; j < matrix.counts.size(); ++j)
    {
        const std::size_t end = k + static_cast<std::size_t>(matrix.counts[j]);
        for (; k < end; ++k)
        {
            const auto i = static_cast<std::size_t>(matrix.rows[k]);
            if (i == j && std::fpclassify(matrix.values[k]) == FP_ZERO)
            {
                signs[j] = -1;
            }
        }
    }
    return signs;
}

}
