#include "quadratics.hpp"

#include "builders.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "random.hpp"

#include <cstddef>
#include <cstdint>
#include <random>

namespace biyos::test
{

namespace
{

constexpr int kFactorLimit = 9;
constexpr Real kNear = 200 * kEpsilon;

Integers factor_of(Engine &engine, int rank, int size)
{
    std::uniform_int_distribution<std::int64_t> entries(-kFactorLimit, kFactorLimit);
    Integers factor(static_cast<std::size_t>(rank * size));
    for (std::int64_t &entry : factor)
    {
        entry = entries(engine);
    }
    return factor;
}

}

Integers singular_gram(Engine &engine, int size)
{
    const int rank = size - 1;
    const Integers factor = factor_of(engine, rank, size);
    Integers gram(static_cast<std::size_t>(size * size), 0);
    for (int i = 0; i < size; ++i)
    {
        for (int j = 0; j < size; ++j)
        {
            for (int k = 0; k < rank; ++k)
            {
                const auto left = factor[static_cast<std::size_t>(k * size + i)];
                const auto right = factor[static_cast<std::size_t>(k * size + j)];
                gram[static_cast<std::size_t>(i * size + j)] += left * right;
            }
        }
    }
    return gram;
}

Quadratic quadratic_of(const Integers &gram, int size, Real shift)
{
    Quadratic terms;
    for (int i = 0; i < size; ++i)
    {
        const auto diagonal = static_cast<Real>(gram[static_cast<std::size_t>(i * size + i)]);
        terms.push_back({.row = i, .column = i, .coefficient = (diagonal + shift) / 2.0});
        for (int j = i + 1; j < size; ++j)
        {
            const std::int64_t value = gram[static_cast<std::size_t>(i * size + j)];
            if (value != 0)
            {
                terms.push_back({.row = i, .column = j, .coefficient = static_cast<Real>(value)});
            }
        }
    }
    return terms;
}

Quadratic near_singular(Index pairs)
{
    Quadratic terms;
    for (Index j = 0; j < 2 * pairs; j += 2)
    {
        terms.push_back({.row = j, .column = j, .coefficient = 1.0});
        terms.push_back({.row = j, .column = j + 1, .coefficient = 2.0 - kNear});
        terms.push_back({.row = j + 1, .column = j + 1, .coefficient = 1.0});
    }
    return terms;
}

}
