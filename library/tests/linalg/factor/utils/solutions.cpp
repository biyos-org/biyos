#include "solutions.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"

#include <gtest/gtest.h>

#include <bit>
#include <cstdint>
#include <span>
#include <vector>

namespace biyos::test
{

using linalg::Block;

Block sides(Index n, Index count)
{
    Block b(n, count);
    for (Index j = 0; j < count; ++j)
    {
        for (Index i = 0; i < n; ++i)
        {
            b.at(i, j) = 1.0 + static_cast<Real>((i * 5 + j * 3) % 7) / 2.0;
        }
    }
    return b;
}

Block applied(const linalg::Matrix &a, const Block &x)
{
    const std::span<const Offset> starts = a.pattern().starts();
    const std::span<const Index> rows = a.pattern().rows();
    Block y(x.rows(), x.columns());
    for (Index c = 0; c < x.columns(); ++c)
    {
        for (Index j = 0; j < a.pattern().size(); ++j)
        {
            for (Offset p = starts[to_size(j)]; p < starts[to_size(j) + 1]; ++p)
            {
                const Index i = rows[to_size(p)];
                const Real value = a.values()[to_size(p)];
                y.at(i, c) += value * x.at(j, c);
                y.at(j, c) += i == j ? 0.0 : value * x.at(i, c);
            }
        }
    }
    return y;
}

Block column_of(const Block &b, Index j)
{
    Block column(b.rows(), 1);
    for (Index i = 0; i < b.rows(); ++i)
    {
        column.at(i, 0) = b.at(i, j);
    }
    return column;
}

std::vector<std::uint64_t> bits_of(const Block &block)
{
    std::vector<std::uint64_t> bits;
    for (const Real value : block.values())
    {
        bits.push_back(std::bit_cast<std::uint64_t>(value));
    }
    return bits;
}

void expect_close(const Tolerances &tolerances, const Block &a, const Block &b)
{
    ASSERT_EQ(a.rows(), b.rows());
    ASSERT_EQ(a.columns(), b.columns());
    for (Index j = 0; j < a.columns(); ++j)
    {
        for (Index i = 0; i < a.rows(); ++i)
        {
            EXPECT_TRUE(tolerances.approx_equal(a.at(i, j), b.at(i, j)))
                << i << " " << j << " " << a.at(i, j) << " " << b.at(i, j);
        }
    }
}

}
