#pragma once

#include <biyos/biyos.h>

#include <limits>
#include <span>
#include <utility>
#include <vector>

namespace bench
{

constexpr BIYOS_index kLargest = (std::numeric_limits<BIYOS_index>::max)();

struct Entry
{
    BIYOS_index row;
    BIYOS_index column;
    double value;
};

struct Matrix
{
    BIYOS_index size;
    std::vector<BIYOS_offset> counts;
    std::vector<BIYOS_index> rows;
    std::vector<double> values;
};

std::pair<BIYOS_index, BIYOS_index> place_of(const Entry &entry) noexcept;
Matrix assembled(BIYOS_index size, std::vector<Entry> entries);
std::vector<double> product(const Matrix &matrix, std::span<const double> x);
std::vector<double> magnitude(const Matrix &matrix, std::span<const double> x);
std::vector<BIYOS_int> saddle_signs(const Matrix &matrix);

}
