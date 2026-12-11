#include "linalg/systems.hpp"

#include "linalg/matrix.hpp"

#include <biyos/biyos.h>

#include <algorithm>
#include <cstdint>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace bench
{

namespace
{

constexpr std::uint64_t kSeed = 1;
constexpr std::uint64_t kSteps = 8;
constexpr double kStep = 1.0 / kSteps;
constexpr double kPivot = 4.0;
constexpr BIYOS_index kLinks = 2;

BIYOS_index order_of(BIYOS_index dimensions, BIYOS_index side, BIYOS_index rows)
{
    BIYOS_offset order = 1;
    for (BIYOS_index d = 0; d < dimensions && order <= kLargest; ++d)
    {
        order *= side;
    }
    if (order + rows > kLargest)
    {
        throw std::runtime_error("spec: has more than " + std::to_string(kLargest) + " rows");
    }
    if (rows > order - kLinks)
    {
        const BIYOS_offset most = (std::max)(order - kLinks, BIYOS_offset{0});
        throw std::runtime_error("spec: needs at most " + std::to_string(most) + " constraints");
    }
    return static_cast<BIYOS_index>(order);
}

std::vector<Entry> laplacian(BIYOS_index dimensions, BIYOS_index side, BIYOS_index order)
{
    std::vector<Entry> entries;
    for (BIYOS_index j = 0; j < order; ++j)
    {
        entries.push_back({.row = j, .column = j, .value = 2.0 * dimensions});
        BIYOS_index stride = 1;
        for (BIYOS_index d = 0; d < dimensions; ++d)
        {
            if ((j / stride) % side + 1 < side)
            {
                entries.push_back({.row = j + stride, .column = j, .value = -1.0});
            }
            stride *= side;
        }
    }
    return entries;
}

class Draws
{
  public:
    BIYOS_index column(BIYOS_index lower, BIYOS_index upper)
    {
        const auto range = static_cast<std::uint64_t>(upper - lower);
        return lower + static_cast<BIYOS_index>(engine_() % range);
    }

    double value()
    {
        const double size = static_cast<double>(1 + engine_() % kSteps) * kStep;
        return (engine_() & 1U) != 0 ? size : -size;
    }

  private:
    std::mt19937_64 engine_{kSeed};
};

void add_constraints(std::vector<Entry> &entries, BIYOS_index order, BIYOS_index rows)
{
    Draws draws;
    for (BIYOS_index i = 0; i < rows; ++i)
    {
        const BIYOS_index row = order + i;
        const BIYOS_index first = draws.column(rows, order);
        BIYOS_index second = draws.column(rows, order);
        while (second == first)
        {
            second = draws.column(rows, order);
        }
        entries.push_back({.row = row, .column = i, .value = kPivot});
        entries.push_back({.row = row, .column = first, .value = draws.value()});
        entries.push_back({.row = row, .column = second, .value = draws.value()});
    }
}

}

System kkt(BIYOS_index dimensions, BIYOS_index side, BIYOS_index rows)
{
    const BIYOS_index order = order_of(dimensions, side, rows);
    std::vector<Entry> entries = laplacian(dimensions, side, order);
    add_constraints(entries, order, rows);
    return {.matrix = assembled(order + rows, std::move(entries)),
            .inertia = Inertia{.positive = order, .negative = rows, .zero = 0}};
}

}
