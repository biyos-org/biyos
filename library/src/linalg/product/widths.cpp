#include "linalg/product/widths.hpp"

#include "linalg/product/cells.hpp"

#include <span>

#if defined(BIYOS_AVX2) && defined(_MSC_VER)
#include <intrin.h>
#endif

namespace biyos::linalg
{

namespace
{

#if !defined(BIYOS_AVX2)

constexpr const Cells *kWidths[] = {&kBaseCells};

bool wide() noexcept
{
    return false;
}

#elif defined(_MSC_VER)

constexpr const Cells *kWidths[] = {&kBaseCells, &kAvx2Cells};
constexpr int kExtended = 7;
constexpr int kAvx = 3 << 27;
constexpr int kAvx2 = 1 << 5;
constexpr unsigned long long kSaved = 6;

bool wide() noexcept
{
    int words[4] = {};
    __cpuid(words, 0);
    if (words[0] < kExtended)
    {
        return false;
    }
    __cpuid(words, 1);
    if ((words[2] & kAvx) != kAvx || (_xgetbv(0) & kSaved) != kSaved)
    {
        return false;
    }
    __cpuidex(words, kExtended, 0);
    return (words[1] & kAvx2) != 0;
}

#else

constexpr const Cells *kWidths[] = {&kBaseCells, &kAvx2Cells};

bool wide() noexcept
{
    return __builtin_cpu_supports("avx2");
}

#endif

}

std::span<const Cells *const> usable() noexcept
{
    const std::span<const Cells *const> widths = kWidths;
    return wide() ? widths : widths.first(1);
}

const Cells &widest() noexcept
{
    return *usable().back();
}

}
