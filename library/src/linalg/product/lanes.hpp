#pragma once

#include "core/numbers.hpp"
#include "linalg/product/cells.hpp"

#include <cstddef>

#if defined(_MSC_VER) && !defined(__clang__)
#pragma fp_contract(off)
#endif

namespace biyos::linalg
{

template <std::size_t Width, std::size_t Size> struct Lane
{
    Real values[Size];
};

template <std::size_t Width, std::size_t Size> Lane<Width, Size> loaded(const Real *from) noexcept
{
    Lane<Width, Size> lane;
    for (std::size_t i = 0; i < Size; ++i)
    {
        lane.values[i] = from[i];
    }
    return lane;
}

template <std::size_t Width, std::size_t Size>
void store(const Lane<Width, Size> &lane, Real *to) noexcept
{
    for (std::size_t i = 0; i < Size; ++i)
    {
        to[i] = lane.values[i];
    }
}

template <std::size_t Width, std::size_t Size>
Lane<Width, Size> reduced(Lane<Width, Size> sum, const Lane<Width, Size> &l, Real w) noexcept
{
    for (std::size_t i = 0; i < Size; ++i)
    {
        sum.values[i] -= l.values[i] * w;
    }
    return sum;
}

template <std::size_t Width, std::size_t Rows, std::size_t Columns>
void cell(const Operands &operands) noexcept
{
    constexpr std::size_t kSize = Rows < Width ? Rows : Width;
    constexpr std::size_t kLanes = Rows / kSize;
    const Strided<Real> target = operands.target;
    const Strided<const Real> l = operands.l;
    const Strided<const Real> w = operands.w;
    const std::size_t size = operands.terms;
    Lane<Width, kSize> sums[Columns][kLanes];
    for (std::size_t j = 0; j < Columns; ++j)
    {
        for (std::size_t i = 0; i < kLanes; ++i)
        {
            sums[j][i] = loaded<Width, kSize>(target.data + j * target.stride + i * kSize);
        }
    }
    for (std::size_t k = 0; k < size; ++k)
    {
        Lane<Width, kSize> column[kLanes];
        for (std::size_t i = 0; i < kLanes; ++i)
        {
            column[i] = loaded<Width, kSize>(l.data + k * l.stride + i * kSize);
        }
        for (std::size_t j = 0; j < Columns; ++j)
        {
            for (std::size_t i = 0; i < kLanes; ++i)
            {
                sums[j][i] = reduced(sums[j][i], column[i], w.data[k * w.stride + j]);
            }
        }
    }
    for (std::size_t j = 0; j < Columns; ++j)
    {
        for (std::size_t i = 0; i < kLanes; ++i)
        {
            store(sums[j][i], target.data + j * target.stride + i * kSize);
        }
    }
}

template <std::size_t Width, std::size_t Size>
void pass(const Operands &operands, std::size_t rows) noexcept
{
    Real *const target = operands.target.data;
    const Real *l[Size];
    Real w[Size];
    for (std::size_t k = 0; k < Size; ++k)
    {
        l[k] = operands.l.data + k * operands.l.stride;
        w[k] = operands.w.data[k * operands.w.stride];
    }
    for (std::size_t i = 0; i < rows; ++i)
    {
        Real sum = target[i];
        for (std::size_t k = 0; k < Size; ++k)
        {
            sum -= l[k][i] * w[k];
        }
        target[i] = sum;
    }
}

template <std::size_t Width, std::size_t Rows>
void pack(const Operands &operands, Real *to) noexcept
{
    const Strided<const Real> l = operands.l;
    const std::size_t size = operands.terms;
    for (std::size_t k = 0; k < size; ++k)
    {
        for (std::size_t i = 0; i < Rows; i += Width)
        {
            store(loaded<Width, Width>(l.data + k * l.stride + i), to + k * Rows + i);
        }
    }
}

}
