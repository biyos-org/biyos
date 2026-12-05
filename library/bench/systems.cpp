#include "systems.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "linalg/dense/inertia.hpp"
#include "utils/draws.hpp"
#include "utils/entries.hpp"

#include <algorithm>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

namespace biyos::bench
{

namespace
{

constexpr Real kPivot = 4.0;
constexpr Index kLinks = 2;

Index order_of(Index dimensions, Index side, Index rows)
{
    Offset order = 1;
    for (Index d = 0; d < dimensions && order <= kLargest; ++d)
    {
        order *= side;
    }
    if (order + rows > kLargest)
    {
        throw Error(ErrorKind::InvalidArgument,
                    "spec",
                    "has more than " + text_of(kLargest) + " rows");
    }
    if (rows > order - kLinks)
    {
        throw Error(ErrorKind::InvalidArgument,
                    "spec",
                    "needs at most " + text_of((std::max)(order - kLinks, Offset{0})) +
                        " constraints");
    }
    return static_cast<Index>(order);
}

std::vector<Entry> laplacian(Index dimensions, Index side, Index order)
{
    std::vector<Entry> entries;
    for (Index j = 0; j < order; ++j)
    {
        entries.push_back({.row = j, .column = j, .value = 2.0 * dimensions});
        Index stride = 1;
        for (Index d = 0; d < dimensions; ++d)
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
    Index column(Index lower, Index upper)
    {
        const std::uint64_t range = static_cast<std::uint64_t>(upper - lower);
        return lower + static_cast<Index>(engine_() % range);
    }

    Real value()
    {
        const Real size = static_cast<Real>(1 + engine_() % kSteps) * kStep;
        return (engine_() & 1U) != 0 ? size : -size;
    }

  private:
    std::mt19937_64 engine_{kSeed};
};

void add_constraints(std::vector<Entry> &entries, Index order, Index rows)
{
    Draws draws;
    for (Index i = 0; i < rows; ++i)
    {
        const Index row = order + i;
        const Index first = draws.column(rows, order);
        Index second = draws.column(rows, order);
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

System kkt(Index dimensions, Index side, Index rows)
{
    const Index order = order_of(dimensions, side, rows);
    std::vector<Entry> entries = laplacian(dimensions, side, order);
    add_constraints(entries, order, rows);
    return {.matrix = assembled(order + rows, std::move(entries)),
            .inertia = linalg::Inertia{.positive = order, .negative = rows, .zero = 0}};
}

}
